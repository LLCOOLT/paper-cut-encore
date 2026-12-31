// The sound device: WASAPI in shared mode. The sound thread writes blocks into a ring; a thread of its own hands them to
// the device whenever it asks. That thread never waits for the game.
#if defined(_WIN32)
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>

#include <audioclient.h>
#include <mmdeviceapi.h>

#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include <atomic>
#include <new>

#include "headphones.h"
#include "music_file.h"
#include "pce/audio.h"

// audioclient.h and mmdeviceapi.h only declare these.
static const GUID CLSID_Enumerator = {0xbcde0395, 0xe52f, 0x467c, {0x8e, 0x3d, 0xc4, 0x57, 0x92, 0x91, 0x69, 0x2e}};
static const GUID IID_Enumerator = {0xa95664d2, 0x9614, 0x4f35, {0xa7, 0x46, 0xde, 0x8d, 0xb6, 0x36, 0x17, 0xe6}};
static const GUID IID_NotificationClient = {0x7991eec9, 0x7e89, 0x4d85, {0x83, 0x90, 0x6c, 0x70, 0x3c, 0xec, 0x60, 0xc0}};
static const GUID IID_Client = {0x1cb9ad4c, 0xdbfa, 0x4c32, {0xb1, 0x78, 0xc2, 0xf5, 0x68, 0xa7, 0x03, 0xb2}};
static const GUID IID_RenderClient = {0xf294acfc, 0x3146, 0x4483, {0xa7, 0xbf, 0xad, 0xdc, 0xa7, 0xc2, 0x60, 0xe2}};
static const GUID IID_UnknownInterface = {0, 0, 0, {0xc0, 0, 0, 0, 0, 0, 0, 0x46}};
static const GUID FORMAT_FLOAT = {3, 0, 0x10, {0x80, 0, 0, 0xaa, 0, 0x38, 0x9b, 0x71}};

namespace pce {
namespace audio {
namespace {

const uint32_t RING_FRAMES = BLOCK_FRAMES * 32;
const uint32_t FILL_MIN = BLOCK_FRAMES * 4;   // 20 ms wait in the ring
const uint32_t FILL_MAX = BLOCK_FRAMES * 12;  // after repeated gaps
const int DEVICE_CHANNELS_MAX = 8;
const float SHARED_BY_TWO = 0.70710678f;  // each of two speakers with the same, so that both together are as loud as one

class DeviceOutput : public Output, public IMMNotificationClient {
public:
    DeviceOutput() {
        m_Room = CreateEventW(nullptr, FALSE, TRUE, nullptr);
        m_Wake = CreateEventW(nullptr, FALSE, FALSE, nullptr);
        m_Asked = CreateEventW(nullptr, FALSE, FALSE, nullptr);
        HANDLE thread = CreateThread(nullptr, 0x20000, Run, this, STACK_SIZE_PARAM_IS_A_RESERVATION, nullptr);
        if (thread != nullptr) {
            SetThreadPriority(thread, THREAD_PRIORITY_TIME_CRITICAL);
            CloseHandle(thread);
        }
    }

    bool WaitForRoom(int milliseconds) override {
        while (m_Written - m_Read + BLOCK_FRAMES > m_Fill) {
            if (WaitForSingleObject(m_Room, milliseconds) != WAIT_OBJECT_0) {
                return m_Written - m_Read + BLOCK_FRAMES <= m_Fill;
            }
        }
        return true;
    }

    void Write(const float* samples) override {
        uint64_t written = m_Written.load(std::memory_order_relaxed);
        memcpy(m_Ring[written % RING_FRAMES], samples, BLOCK_FRAMES * sizeof(m_Ring[0]));
        m_Written.store(written + BLOCK_FRAMES, std::memory_order_release);
    }

    // IMMNotificationClient: runs on a thread of the system.
    HRESULT STDMETHODCALLTYPE OnDefaultDeviceChanged(EDataFlow flow, ERole role, LPCWSTR) override {
        if (flow == eRender && role == eConsole) {
            m_Changed = true;
            SetEvent(m_Wake);
        }
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE OnDeviceAdded(LPCWSTR) override { return S_OK; }
    HRESULT STDMETHODCALLTYPE OnDeviceRemoved(LPCWSTR) override { return S_OK; }
    HRESULT STDMETHODCALLTYPE OnDeviceStateChanged(LPCWSTR, DWORD) override { return S_OK; }
    HRESULT STDMETHODCALLTYPE OnPropertyValueChanged(LPCWSTR, const PROPERTYKEY) override { return S_OK; }
    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID id, void** object) override {
        if (IsEqualGUID(id, IID_NotificationClient) || IsEqualGUID(id, IID_UnknownInterface)) {
            *object = static_cast<IMMNotificationClient*>(this);
            return S_OK;
        }
        *object = nullptr;
        return E_NOINTERFACE;
    }
    // It lives as long as the program.
    ULONG STDMETHODCALLTYPE AddRef() override { return 2; }
    ULONG STDMETHODCALLTYPE Release() override { return 1; }

private:
    static DWORD WINAPI Run(void* argument) {
        static_cast<DeviceOutput*>(argument)->Loop();
        return 0;
    }

    void Loop() {
        CoInitializeEx(nullptr, COINIT_MULTITHREADED);
        // Asks for the priority Windows keeps for sound. Not every system has it.
        if (HMODULE avrt = LoadLibraryW(L"avrt.dll")) {
            typedef HANDLE(WINAPI * SetCharacteristics)(LPCWSTR, LPDWORD);
            SetCharacteristics set = reinterpret_cast<SetCharacteristics>(
                reinterpret_cast<void*>(GetProcAddress(avrt, "AvSetMmThreadCharacteristicsW")));
            DWORD task = 0;
            if (set != nullptr) {
                set(L"Pro Audio", &task);
            }
        }
        bool wasOpen = true;
        while (true) {
            m_Changed = false;
            bool open = Open();
            if (open) {
                Play();
            }
            Close();
            if (!open) {
                if (wasOpen) {
                    fprintf(stderr, "[sound] no sound device: the game runs in silence\n");
                }
                // Looks again after a second, or when Windows tells of a new device.
                PlaySilence(1000);
            }
            wasOpen = open;
        }
    }

    // Says once what went wrong; the search goes on every second.
    bool Failed(const char* step, HRESULT result) {
        if (SUCCEEDED(result)) {
            return false;
        }
        if (result != m_Error) {
            fprintf(stderr, "[sound] %s failed: %08lx\n", step, static_cast<unsigned long>(result));
            m_Error = result;
        }
        return true;
    }

    bool Open() {
        if (m_Enumerator == nullptr) {
            if (FAILED(CoCreateInstance(CLSID_Enumerator, nullptr, CLSCTX_ALL, IID_Enumerator,
                                        reinterpret_cast<void**>(&m_Enumerator)))) {
                m_Enumerator = nullptr;
                return false;
            }
            m_Enumerator->RegisterEndpointNotificationCallback(this);
        }
        WAVEFORMATEX* mix = nullptr;
        if (Failed("default device", m_Enumerator->GetDefaultAudioEndpoint(eRender, eConsole, &m_Device)) ||
            Failed("activation", m_Device->Activate(IID_Client, CLSCTX_ALL, nullptr, reinterpret_cast<void**>(&m_Client))) ||
            Failed("mix format", m_Client->GetMixFormat(&mix))) {
            return false;
        }
        // Our rate with the device's channels; Windows converts to the device's rate.
        WAVEFORMATEXTENSIBLE format = {};
        m_Channels = mix->nChannels;
        DWORD mask = 0;
        if (mix->wFormatTag == WAVE_FORMAT_EXTENSIBLE && mix->cbSize >= 22) {
            mask = reinterpret_cast<WAVEFORMATEXTENSIBLE*>(mix)->dwChannelMask;
        }
        CoTaskMemFree(mix);
        if (m_Channels < 1 || m_Channels > DEVICE_CHANNELS_MAX || (m_Channels > 2 && mask == 0)) {
            m_Channels = 2;
            mask = 0;
        }
        if (mask == 0) {
            mask = m_Channels == 1 ? SPEAKER_FRONT_CENTER : SPEAKER_FRONT_LEFT | SPEAKER_FRONT_RIGHT;
        }
        format.Format.wFormatTag = WAVE_FORMAT_EXTENSIBLE;
        format.Format.nChannels = static_cast<WORD>(m_Channels);
        format.Format.nSamplesPerSec = SAMPLE_RATE;
        format.Format.wBitsPerSample = 32;
        format.Format.nBlockAlign = static_cast<WORD>(m_Channels * 4);
        format.Format.nAvgBytesPerSec = SAMPLE_RATE * m_Channels * 4;
        format.Format.cbSize = 22;
        format.Samples.wValidBitsPerSample = 32;
        format.dwChannelMask = mask;
        format.SubFormat = FORMAT_FLOAT;
        m_Mask = mask;
        MakeMatrix();
        const DWORD flags = AUDCLNT_STREAMFLAGS_EVENTCALLBACK | 0x80000000 /* AUTOCONVERTPCM */ |
                            0x08000000 /* SRC_DEFAULT_QUALITY */;
        // 0: the shortest buffer the device allows.
        if (Failed("opening", m_Client->Initialize(AUDCLNT_SHAREMODE_SHARED, flags, 0, 0, &format.Format, nullptr)) ||
            Failed("buffer", m_Client->GetBufferSize(&m_BufferFrames)) ||
            Failed("event", m_Client->SetEventHandle(m_Asked)) ||
            Failed("renderer", m_Client->GetService(IID_RenderClient, reinterpret_cast<void**>(&m_Render)))) {
            return false;
        }
        REFERENCE_TIME period = 0;
        m_Client->GetDevicePeriod(&period, nullptr);
        BYTE* data;
        // Silence first, so that the first blocks have time to come.
        if (FAILED(m_Render->GetBuffer(m_BufferFrames, &data)) ||
            FAILED(m_Render->ReleaseBuffer(m_BufferFrames, AUDCLNT_BUFFERFLAGS_SILENT)) || FAILED(m_Client->Start())) {
            return false;
        }
        fprintf(stderr, "[sound] device open: %d channels, buffer %.1f ms, period %.1f ms, %.1f ms in the ring\n",
                m_Channels, m_BufferFrames / 48.0, period / 10000.0, m_Fill / 48.0);
        return true;
    }

    void Play() {
        while (!m_Changed) {
            // The device asks every 10 ms or so. When it has been silent for this long, it is gone.
            if (WaitForSingleObject(m_Asked, 500) != WAIT_OBJECT_0) {
                break;
            }
            UINT32 waiting = 0;
            if (FAILED(m_Client->GetCurrentPadding(&waiting))) {
                break;
            }
            UINT32 count = m_BufferFrames - waiting;
            BYTE* data = nullptr;
            if (count == 0) {
                continue;
            }
            if (FAILED(m_Render->GetBuffer(count, &data))) {
                break;
            }
            Take(reinterpret_cast<float*>(data), count);
            if (FAILED(m_Render->ReleaseBuffer(count, 0))) {
                break;
            }
        }
    }

    // Lets the game's sounds run on at their speed while nothing plays them.
    void PlaySilence(int milliseconds) {
        LARGE_INTEGER frequency, start, now;
        QueryPerformanceFrequency(&frequency);
        QueryPerformanceCounter(&start);
        int64_t taken = 0, passed = 0;
        while (passed < milliseconds * (SAMPLE_RATE / 1000) && !m_Changed) {
            WaitForSingleObject(m_Wake, 5);
            QueryPerformanceCounter(&now);
            passed = (now.QuadPart - start.QuadPart) * SAMPLE_RATE / frequency.QuadPart;
            uint64_t filled = m_Written - m_Read;
            uint64_t due = static_cast<uint64_t>(passed - taken);
            m_Read += filled < due ? filled : due;
            taken = passed;
            SetEvent(m_Room);
        }
    }

    void Close() {
        if (m_Client != nullptr) {
            m_Client->Stop();
        }
        Drop(m_Render);
        Drop(m_Client);
        Drop(m_Device);
    }

    template <class T>
    static void Drop(T*& object) {
        if (object != nullptr) {
            object->Release();
            object = nullptr;
        }
    }

    // What each of our channels adds to each of the device's. Channels the device lacks go to the front pair the way
    // the game's own mix-down does it (snd::target::InterleaveChannels): the rear ones in full, the centre halved, the low
    // frequencies left out.
    void MakeMatrix() {
        const DWORD mask = m_Mask;
        m_Speakers = GetSpeakers();
        memset(m_Matrix, 0, sizeof(m_Matrix));
        int place[32];
        int count = 0;
        for (int bit = 0; bit < 32; bit++) {
            place[bit] = (mask >> bit & 1) != 0 && count < m_Channels ? count++ : -1;
        }
        for (int bit = 2; bit < 32 && m_Speakers != Speakers_Device && m_Speakers != Speakers_Sides; bit++) {
            place[bit] = -1;  // as if the device had two
        }
        int left = place[0], right = place[1];
        int rearLeft = place[4] >= 0 ? place[4] : place[9];
        int rearRight = place[5] >= 0 ? place[5] : place[10];
        if (left < 0 || right < 0) {
            left = right = 0;  // one speaker
        }
        m_Left = left;
        m_Right = right;
        float whole = left == right ? 0.5f : 1.0f;
        m_Matrix[left][0] += whole;
        m_Matrix[right][1] += whole;
        m_Matrix[rearLeft >= 0 ? rearLeft : left][2] += rearLeft >= 0 ? 1.0f : whole;
        m_Matrix[rearRight >= 0 ? rearRight : right][3] += rearRight >= 0 ? 1.0f : whole;
        if (m_Speakers == Speakers_Sides && place[4] >= 0 && place[5] >= 0 && place[9] >= 0 && place[10] >= 0) {
            m_Matrix[place[4]][2] = m_Matrix[place[9]][2] = m_Matrix[place[5]][3] = m_Matrix[place[10]][3] = SHARED_BY_TWO;
        }
        if (place[2] >= 0 && left != right) {
            m_Matrix[place[2]][4] = 1.0f;
        } else {
            m_Matrix[left][4] += 0.5f;
            m_Matrix[right][4] += 0.5f;
        }
        if (place[3] >= 0) {
            m_Matrix[place[3]][5] = 1.0f;
        }
        for (int c = 0; c < CHANNEL_COUNT && m_Speakers == Speakers_Mono && left != right; c++) {
            m_Matrix[left][c] = m_Matrix[right][c] = (m_Matrix[left][c] + m_Matrix[right][c]) * 0.5f;
        }
    }

    /** One frame for headphones, before the limit: `out` has a sample for each of the device's channels. */
    void MixHeadphones(float (*out)[DEVICE_CHANNELS_MAX]) {
        const float centre = m_Last[4] * 0.5f;  // as in the mix-down
        const float speakers[4] = {m_Last[0] + centre, m_Last[1] + centre, m_Last[2], m_Last[3]};
        float ears[2];
        m_Headphones.Mix(speakers, &ears);
        memset(*out, 0, sizeof(*out));
        (*out)[m_Left] = ears[0];
        (*out)[m_Right] = ears[1];
    }

    static bool IsInFront() {
        DWORD process = 0;
        GetWindowThreadProcessId(GetForegroundWindow(), &process);
        return process == GetCurrentProcessId();
    }

    // Straight up to three quarters of full scale, then bent so that it never goes over.
    static float Limit(float x) {
        float a = fabsf(x);
        if (a <= 0.75f) {
            return x;
        }
        float over = (a - 0.75f) * 4.0f;
        a = 0.75f + 0.25f * (over / (1.0f + over));
        return x < 0 ? -a : a;
    }

    void Take(float* out, uint32_t count) {
        if (GetSpeakers() != m_Speakers) {
            MakeMatrix();
        }
        const float loudness = IsMuted() || (IsMutedInBackground() && !IsInFront()) ? 0.0f : GetLoudness();
        // One speaker gets the plain mix: there are no two ears to play for.
        const bool isHeadphones = m_Speakers == Speakers_Headphones && m_Left != m_Right;
        uint64_t read = m_Read.load(std::memory_order_relaxed);
        uint32_t filled = static_cast<uint32_t>(m_Written.load(std::memory_order_acquire) - read);
        uint32_t got = filled < count ? filled : count;
        for (uint32_t i = 0; i < count; i++) {
            if (i < got) {
                memcpy(m_Last, m_Ring[(read + i) % RING_FRAMES], sizeof(m_Last));
                // Back from a gap: in over a few milliseconds.
                m_Level = m_Level < 1.0f ? fminf(m_Level + 1.0f / 128, 1.0f) : 1.0f;
            } else {
                // Nothing there: out from the last sample instead of a jump to nothing.
                m_Level = fmaxf(m_Level - 1.0f / 128, 0.0f);
            }
            // On and off over a few milliseconds too, so that it doesn't click.
            m_Loudness += fmaxf(fminf(loudness - m_Loudness, 1.0f / 256), -1.0f / 256);
            float mixed[DEVICE_CHANNELS_MAX] = {};
            if (isHeadphones) {
                MixHeadphones(&mixed);
            } else {
                for (int d = 0; d < m_Channels; d++) {
                    for (int c = 0; c < CHANNEL_COUNT; c++) {
                        mixed[d] += m_Matrix[d][c] * m_Last[c];
                    }
                }
            }
            for (int d = 0; d < m_Channels; d++) {
                *out++ = Limit(mixed[d] * m_Level) * m_Loudness;
            }
        }
        m_Read.store(read + got, std::memory_order_release);
        SetEvent(m_Room);
        if (got < count && m_Started) {
            m_Gaps++;
            // A little more in store from now on.
            if (m_Fill < FILL_MAX) {
                m_Fill += BLOCK_FRAMES;
            }
            if ((m_Gaps & (m_Gaps - 1)) == 0) {
                fprintf(stderr, "[sound] %u gaps so far; %.0f ms in the ring now\n", m_Gaps, m_Fill / 48.0);
            }
        }
        m_Started = got == count;
    }

    float m_Ring[RING_FRAMES][CHANNEL_COUNT] = {};
    std::atomic<uint64_t> m_Written{0}, m_Read{0};  // frames
    std::atomic<uint32_t> m_Fill{FILL_MIN};
    std::atomic<bool> m_Changed{false};
    HANDLE m_Room, m_Wake, m_Asked;
    IMMDeviceEnumerator* m_Enumerator = nullptr;
    IMMDevice* m_Device = nullptr;
    IAudioClient* m_Client = nullptr;
    IAudioRenderClient* m_Render = nullptr;
    UINT32 m_BufferFrames = 0;
    HRESULT m_Error = S_OK;
    int m_Channels = 2;
    DWORD m_Mask = 0;  // which speakers they are
    Speakers m_Speakers = Speakers_Device;
    int m_Left = 0, m_Right = 0;  // the places of the front pair
    Headphones m_Headphones;
    float m_Loudness = 1.0f;  // 0 when muted
    float m_Matrix[DEVICE_CHANNELS_MAX][CHANNEL_COUNT] = {};
    float m_Last[CHANNEL_COUNT] = {};
    float m_Level = 0.0f;
    bool m_Started = false;
    uint32_t m_Gaps = 0;
};

}  // namespace

Output* OpenDeviceOutput() {
    // Not from the heap: that is the game's, and it does not exist yet.
    alignas(DeviceOutput) static unsigned char memory[sizeof(DeviceOutput)];
    static DeviceOutput* output = new (memory) DeviceOutput();
    return output;
}

}  // namespace audio
}  // namespace pce

#else

#include <errno.h>
#include <fcntl.h>
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>
#if !defined(__APPLE__) && !defined(__ANDROID__)
#include <signal.h>
#include <spawn.h>
#include <sys/wait.h>
extern char** environ;
#endif

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <condition_variable>
#include <limits>
#include <memory>
#include <mutex>
#include <new>
#include <string>
#include <vector>

#include "headphones.h"
#include "pcc/audio.h"
#include "pce/audio.h"
#include "pce/gfx.h"
#include "pce/music.h"
#include "pce/window.h"
#if defined(PCE_USE_SDL3)
#include <SDL3/SDL_audio.h>
#include <SDL3/SDL_timer.h>
#endif

namespace pce {
namespace audio {
namespace {

const uint32_t RING_FRAMES = BLOCK_FRAMES * 32;
const uint32_t FILL_FRAMES = BLOCK_FRAMES * 6;
const float SHARED_BY_TWO = 0.70710678f;  // each of two speakers with the same, so that both together are as loud as one

class SdlAudioOutput : public Output {
public:
    SdlAudioOutput() {
#if defined(PCE_USE_SDL3)
        Open(2);
#endif
    }

    ~SdlAudioOutput() override {
#if defined(PCE_USE_SDL3)
        if (m_Stream != nullptr) {
            SDL_DestroyAudioStream(m_Stream);
            m_Stream = nullptr;
        }
#endif
    }

    bool WaitForRoom(int milliseconds) override {
#if defined(PCE_USE_SDL3)
        if (m_Stream == nullptr) {
            // There was no device to play on (headphones plugged in later): asked for again now and then.
            const Uint64 now = SDL_GetTicks();
            if (now - m_AskedAt < 2000) {
                return true;
            }
            m_AskedAt = now;
            int count = 0;
            SDL_free(SDL_GetAudioPlaybackDevices(&count));
            if (count == 0) {
                return true;
            }
            Open(2);
            if (m_Stream == nullptr) {
                return true;
            }
        }
        const Speakers speakers = GetSpeakers();
        const int channels = speakers == Speakers_Device ? 6 : speakers == Speakers_Sides ? 8 : 2;
        if (channels != m_Channels) {
            SDL_DestroyAudioStream(m_Stream);  // (it waits for the last call of Callback)
            Open(channels);
            if (m_Stream == nullptr && channels != 2) {
                Open(2);
                m_Channels = channels;  // this device has no such sound: not asked again until the player chooses another
            }
        }
        std::unique_lock<std::mutex> lock(m_Mutex);
        if (m_Written - m_Read + BLOCK_FRAMES <= FILL_FRAMES) {
            return true;
        }
        m_Room.wait_for(lock, std::chrono::milliseconds(milliseconds),
                        [this] { return m_Written - m_Read + BLOCK_FRAMES <= FILL_FRAMES; });
        return m_Written - m_Read + BLOCK_FRAMES <= FILL_FRAMES;
#else
        (void)milliseconds;
        return true;
#endif
    }

    void Write(const float* samples) override {
        std::lock_guard<std::mutex> lock(m_Mutex);
        if (m_Written - m_Read + BLOCK_FRAMES > RING_FRAMES) {
            m_Read = m_Written - (RING_FRAMES - BLOCK_FRAMES);
        }
        for (int i = 0; i < BLOCK_FRAMES; i++) {
            const uint64_t slot = (m_Written + i) % RING_FRAMES;
            memcpy(m_Ring[slot], samples + i * CHANNEL_COUNT, sizeof(m_Ring[0]));
        }
        m_Written += BLOCK_FRAMES;
    }

private:
#if defined(PCE_USE_SDL3)
    /** SDL mixes down what the device has no speakers for. */
    void Open(int channels) {
        SDL_AudioSpec spec = {};
        spec.format = SDL_AUDIO_F32;
        spec.channels = channels;
        spec.freq = SAMPLE_RATE;
        m_Channels = m_Sent = channels;
        m_Stream = SDL_OpenAudioDeviceStream(SDL_AUDIO_DEVICE_DEFAULT_PLAYBACK, &spec, Callback, this);
        if (m_Stream != nullptr) {
            SDL_ResumeAudioStreamDevice(m_Stream);
        } else {
            fprintf(stderr, "[sound] SDL audio open failed (%d channels): %s\n", channels, SDL_GetError());
        }
    }

    static void SDLCALL Callback(void* userdata, SDL_AudioStream* stream, int additionalAmount, int /*totalAmount*/) {
        auto* self = static_cast<SdlAudioOutput*>(userdata);
        const int channels = self->m_Sent;
        const int frames = additionalAmount / static_cast<int>(sizeof(float) * channels);
        if (frames <= 0) {
            return;
        }
        float out[1024 * 8];
        int remaining = frames;
        while (remaining > 0) {
            const int chunk = std::min(remaining, 1024);
            channels > 2 ? self->DrainSurround(out, chunk, channels) : self->Drain(out, chunk);
            SDL_PutAudioStreamData(stream, out, chunk * static_cast<int>(sizeof(float) * channels));
            remaining -= chunk;
        }
    }
#endif

    /** Six or eight channels in SDL's order: front pair, centre, low, rear pair, sides. */
    void DrainSurround(float* out, int frames, int channels) {
        const float gain = IsMuted() || (IsMutedInBackground() && !gfx::IsWindowInFront()) ? 0.0f : GetLoudness();
        const float rear = channels > 6 ? SHARED_BY_TWO : 1.0f;
        std::lock_guard<std::mutex> lock(m_Mutex);
        for (int i = 0; i < frames; i++) {
            static const float SILENCE[CHANNEL_COUNT] = {};
            const float* const s = m_Read < m_Written ? m_Ring[m_Read++ % RING_FRAMES] : SILENCE;
            const float all[8] = {s[0], s[1], s[4], s[5], s[2] * rear, s[3] * rear, s[2] * rear, s[3] * rear};
            for (int c = 0; c < channels; c++) {
                out[i * channels + c] = std::clamp(all[c] * gain, -1.0f, 1.0f);
            }
        }
        m_Room.notify_all();
    }

    void Drain(float* out, int frames) {
        const bool silent = IsMuted() || (IsMutedInBackground() && !gfx::IsWindowInFront());
        const float gain = silent ? 0.0f : GetLoudness();
        const Speakers speakers = GetSpeakers();
        std::lock_guard<std::mutex> lock(m_Mutex);
        for (int i = 0; i < frames; i++) {
            float l = 0.0f, r = 0.0f;
            if (m_Read < m_Written) {
                const float* s = m_Ring[m_Read % RING_FRAMES];
                // 5.1 (FL, FR, RL, RR, C, LFE) -> stereo downmix
                if (speakers == Speakers_Headphones) {
                    const float four[4] = {s[0] + 0.707f * s[4] + 0.5f * s[5], s[1] + 0.707f * s[4] + 0.5f * s[5], s[2], s[3]};
                    float ears[2] = {};
                    m_Headphones.Mix(four, &ears);
                    l = ears[0];
                    r = ears[1];
                } else {
                    l = s[0] + 0.707f * s[2] + 0.707f * s[4] + 0.5f * s[5];
                    r = s[1] + 0.707f * s[3] + 0.707f * s[4] + 0.5f * s[5];
                }
                if (speakers == Speakers_Mono) {
                    const float mono = 0.5f * (l + r);
                    l = mono;
                    r = mono;
                }
                m_Read++;
            }
            out[i * 2] = std::clamp(l * gain, -1.0f, 1.0f);
            out[i * 2 + 1] = std::clamp(r * gain, -1.0f, 1.0f);
        }
        m_Room.notify_all();
    }

    float m_Ring[RING_FRAMES][CHANNEL_COUNT] = {};
    uint64_t m_Written = 0;
    uint64_t m_Read = 0;
    std::mutex m_Mutex;
    std::condition_variable m_Room;
    Headphones m_Headphones;
#if defined(PCE_USE_SDL3)
    SDL_AudioStream* m_Stream = nullptr;
    Uint64 m_AskedAt = 0;  // when a device was last asked for while there is none
    int m_Channels = 2;  // as the player's choice asked for
    int m_Sent = 2;      // as the open stream has them; it changes only while none is open
#endif
};

}  // namespace

Output* OpenDeviceOutput() {
    alignas(SdlAudioOutput) static unsigned char memory[sizeof(SdlAudioOutput)];
    static SdlAudioOutput* output = new (memory) SdlAudioOutput();
    return output;
}

#if defined(__APPLE__)
std::unique_ptr<MusicFile> OpenAppleMusicFile(const std::string& path);
#endif

namespace {

struct SharedFd {
    int fd = -1;
    explicit SharedFd(int handle) : fd(handle) {}
    ~SharedFd() {
        if (fd >= 0) {
            ::close(fd);
        }
    }
    SharedFd(const SharedFd&) = delete;
    SharedFd& operator=(const SharedFd&) = delete;
};

size_t PreadSome(int fd, uint64_t offset, void* out, size_t size) {
    if (fd < 0 || offset > static_cast<uint64_t>(std::numeric_limits<off_t>::max())) {
        return 0;
    }
    uint8_t* dst = static_cast<uint8_t*>(out);
    size_t total = 0;
    while (total < size) {
        if (offset + total > static_cast<uint64_t>(std::numeric_limits<off_t>::max())) {
            break;
        }
        const ssize_t n = ::pread(fd, dst + total, size - total, static_cast<off_t>(offset + total));
        if (n < 0) {
            if (errno == EINTR) {
                continue;
            }
            break;
        }
        if (n == 0) {
            break;
        }
        total += static_cast<size_t>(n);
    }
    return total;
}

uint16_t GetLE16(const uint8_t* p) { return static_cast<uint16_t>(p[0] | (uint16_t(p[1]) << 8)); }

uint32_t GetLE32(const uint8_t* p) {
    return uint32_t(p[0]) | (uint32_t(p[1]) << 8) | (uint32_t(p[2]) << 16) | (uint32_t(p[3]) << 24);
}

/** Shared linear resampler from a stereo float source at `m_Rate` to SAMPLE_RATE. */
class ResampledMusicFile : public MusicFile {
public:
    int Read(float (*out)[2], int count) override {
        if (out == nullptr || count <= 0 || m_Rate <= 0) {
            return 0;
        }
        if (m_Rate == SAMPLE_RATE) {
            int got = 0;
            while (got < count) {
                const int n = ReadSource(out + got, count - got);
                if (n <= 0) {
                    break;
                }
                got += n;
            }
            return got;
        }
        int got = 0;
        const double step = static_cast<double>(m_Rate) / static_cast<double>(SAMPLE_RATE);
        while (got < count) {
            const size_t at = static_cast<size_t>(m_At);
            const size_t have = m_Buf.size() / 2;
            if (at + 1 >= have) {
                if (!m_Eof) {
                    Refill(at < have ? at : have);
                    continue;
                }
                if (at >= have) {
                    break;
                }
                out[got][0] = m_Buf[at * 2];
                out[got][1] = m_Buf[at * 2 + 1];
                m_At += step;
                got++;
                continue;
            }
            const float part = static_cast<float>(m_At - static_cast<double>(at));
            const float l0 = m_Buf[at * 2];
            const float r0 = m_Buf[at * 2 + 1];
            out[got][0] = l0 + (m_Buf[(at + 1) * 2] - l0) * part;
            out[got][1] = r0 + (m_Buf[(at + 1) * 2 + 1] - r0) * part;
            m_At += step;
            got++;
        }
        return got;
    }

    bool Seek(int64_t frame) override {
        if (m_Rate <= 0 || frame < 0 || (m_Length > 0 && frame >= m_Length)) {
            return false;
        }
        const double srcPos = m_Rate == SAMPLE_RATE
                                  ? static_cast<double>(frame)
                                  : static_cast<double>(frame) * static_cast<double>(m_Rate) / static_cast<double>(SAMPLE_RATE);
        if (!std::isfinite(srcPos) || srcPos < 0.0) {
            return false;
        }
        if (m_SourceLength > 0 && srcPos >= static_cast<double>(m_SourceLength)) {
            return false;
        }
        const uint64_t srcFrame = static_cast<uint64_t>(srcPos);
        if (!SeekSource(srcFrame)) {
            return false;
        }
        m_Buf.clear();
        m_At = m_Rate == SAMPLE_RATE ? 0.0 : srcPos - static_cast<double>(srcFrame);
        m_Eof = false;
        return true;
    }

    int64_t GetLength() const override { return m_Length; }

protected:
    static constexpr int CHUNK_FRAMES = 2048;

    void InitRates(int rate, uint64_t sourceLength) {
        m_Rate = rate;
        m_SourceLength = sourceLength;
        if (sourceLength > 0 && rate > 0) {
            m_Length = rate == SAMPLE_RATE
                           ? static_cast<int64_t>(std::min<uint64_t>(sourceLength, static_cast<uint64_t>(std::numeric_limits<int64_t>::max())))
                           : static_cast<int64_t>(static_cast<double>(sourceLength) * static_cast<double>(SAMPLE_RATE) / static_cast<double>(rate));
        } else {
            m_Length = 0;
        }
    }

    virtual int ReadSource(float (*out)[2], int maxFrames) = 0;
    virtual bool SeekSource(uint64_t frame) = 0;

private:
    void Refill(size_t used) {
        if (used > 0) {
            m_Buf.erase(m_Buf.begin(), m_Buf.begin() + static_cast<ptrdiff_t>(used * 2));
            m_At -= static_cast<double>(used);
            if (m_At < 0.0) {
                m_At = 0.0;
            }
        }
        float chunk[CHUNK_FRAMES][2];
        const int got = ReadSource(chunk, CHUNK_FRAMES);
        if (got <= 0) {
            m_Eof = true;
            return;
        }
        const size_t before = m_Buf.size();
        m_Buf.resize(before + static_cast<size_t>(got) * 2);
        memcpy(m_Buf.data() + before, chunk, static_cast<size_t>(got) * sizeof(chunk[0]));
    }

    int m_Rate = 0;
    uint64_t m_SourceLength = 0;
    int64_t m_Length = 0;
    std::vector<float> m_Buf;
    double m_At = 0.0;
    bool m_Eof = false;
};

class CoreStreamMusicFile : public ResampledMusicFile {
public:
    explicit CoreStreamMusicFile(std::unique_ptr<pcc::audio::Stream> stream) : m_Stream(std::move(stream)) {
        const pcc::audio::StreamInfo& info = m_Stream->GetInfo();
        InitRates(info.rate, info.length);
    }

protected:
    int ReadSource(float (*out)[2], int maxFrames) override {
        static constexpr float SCALE = 1.0f / 32768.0f;
        const int ask = std::min(maxFrames, CHUNK_FRAMES);
        const size_t got = m_Stream->Read(m_Pcm, static_cast<size_t>(ask));
        for (size_t i = 0; i < got; i++) {
            out[i][0] = static_cast<float>(m_Pcm[i * 2]) * SCALE;
            out[i][1] = static_cast<float>(m_Pcm[i * 2 + 1]) * SCALE;
        }
        return static_cast<int>(got);
    }

    bool SeekSource(uint64_t frame) override {
        if (frame > static_cast<uint64_t>(std::numeric_limits<uint32_t>::max())) {
            return false;
        }
        return m_Stream->Seek(static_cast<uint32_t>(frame));
    }

private:
    std::unique_ptr<pcc::audio::Stream> m_Stream;
    int16_t m_Pcm[CHUNK_FRAMES * 2] = {};
};

std::unique_ptr<MusicFile> TryOpenCoreStream(const std::shared_ptr<SharedFd>& file, uint64_t fileSize,
                                             const uint8_t* header, size_t headBytes) {
    pcc::audio::ReadFunction read = [file](uint64_t offset, void* out, size_t size) -> size_t {
        return PreadSome(file->fd, offset, out, size);
    };
    std::unique_ptr<pcc::audio::Stream> stream;
#ifndef PCC_AUDIO_NO_OPUS
    if (pcc::audio::IsOgg(header, headBytes) && fileSize <= pcc::audio::OPUS_FILE_MAX) {
        std::vector<uint8_t> bytes(static_cast<size_t>(fileSize));
        const size_t got = read(0, bytes.data(), bytes.size());
        bytes.resize(got);
        stream = pcc::audio::OpenOggOpus(std::move(bytes));
    } else if (fileSize <= pcc::audio::OPUS_FILE_MAX && pcc::audio::IsSwitchOpus(read)) {
        std::vector<uint8_t> bytes(static_cast<size_t>(fileSize));
        const size_t got = read(0, bytes.data(), bytes.size());
        bytes.resize(got);
        stream = pcc::audio::OpenSwitchOpus(std::move(bytes));
    }
#else
    (void)fileSize;
#endif
    if (stream == nullptr && headBytes >= 4 && memcmp(header, "RSTM", 4) == 0) {
        stream = pcc::audio::OpenBrstm(read);
    }
    if (stream == nullptr) {
        return nullptr;
    }
    const pcc::audio::StreamInfo& info = stream->GetInfo();
    if (info.rate < 1 || info.rate > 384000) {
        return nullptr;
    }
    return std::make_unique<CoreStreamMusicFile>(std::move(stream));
}

class WavMusicFile : public ResampledMusicFile {
public:
    bool Open(const std::shared_ptr<SharedFd>& file, uint64_t fileSize) {
        static const uint8_t EXTENSIBLE_TAIL[12] = {0x00, 0x00, 0x10, 0x00, 0x80, 0x00,
                                                    0x00, 0xAA, 0x00, 0x38, 0x9B, 0x71};
        if (fileSize < 12) {
            return false;
        }
        uint8_t riff[12];
        if (PreadSome(file->fd, 0, riff, sizeof(riff)) != sizeof(riff) || memcmp(riff, "RIFF", 4) != 0 ||
            memcmp(riff + 8, "WAVE", 4) != 0) {
            return false;
        }
        bool hasFmt = false;
        bool hasData = false;
        uint64_t offset = 12;
        while (offset + 8 <= fileSize) {
            uint8_t hdr[8];
            if (PreadSome(file->fd, offset, hdr, sizeof(hdr)) != sizeof(hdr)) {
                break;
            }
            const uint32_t chunkSize = GetLE32(hdr + 4);
            const uint64_t bodyOffset = offset + 8;
            if (memcmp(hdr, "fmt ", 4) == 0) {
                if (chunkSize < 16 || chunkSize > 4096 || chunkSize > fileSize - bodyOffset) {
                    return false;
                }
                std::vector<uint8_t> fmt(chunkSize);
                if (PreadSome(file->fd, bodyOffset, fmt.data(), fmt.size()) != fmt.size()) {
                    return false;
                }
                uint16_t formatTag = GetLE16(fmt.data());
                const uint16_t channels = GetLE16(fmt.data() + 2);
                const uint32_t sampleRate = GetLE32(fmt.data() + 4);
                const uint16_t blockAlign = GetLE16(fmt.data() + 12);
                const uint16_t bitsPerSample = GetLE16(fmt.data() + 14);
                if (formatTag == 0xFFFE) {
                    if (chunkSize < 40 || GetLE16(fmt.data() + 16) < 22 ||
                        memcmp(fmt.data() + 28, EXTENSIBLE_TAIL, sizeof(EXTENSIBLE_TAIL)) != 0) {
                        return false;
                    }
                    const uint32_t subFormat = GetLE32(fmt.data() + 24);
                    if (subFormat != 1 && subFormat != 3) {
                        return false;
                    }
                    formatTag = static_cast<uint16_t>(subFormat);
                }
                const bool validFormat = (formatTag == 1 && (bitsPerSample == 8 || bitsPerSample == 16 ||
                                                             bitsPerSample == 24 || bitsPerSample == 32)) ||
                                         (formatTag == 3 && bitsPerSample == 32);
                if (!validFormat || channels < 1 || channels > 8 || sampleRate < 1000 || sampleRate > 384000) {
                    return false;
                }
                const uint32_t bytesPerSample = bitsPerSample / 8;
                if (blockAlign < static_cast<uint32_t>(channels) * bytesPerSample) {
                    return false;
                }
                m_Format = formatTag;
                m_Channels = channels;
                m_BitsPerSample = bitsPerSample;
                m_BytesPerSample = bytesPerSample;
                m_BlockAlign = blockAlign;
                m_FileRate = static_cast<int>(sampleRate);
                hasFmt = true;
            } else if (memcmp(hdr, "data", 4) == 0) {
                m_DataOffset = bodyOffset;
                m_DataSize = std::min<uint64_t>(chunkSize, fileSize - bodyOffset);
                hasData = true;
            }
            if (hasFmt && hasData) {
                break;
            }
            if (chunkSize > fileSize - bodyOffset) {
                break;
            }
            const uint64_t step = static_cast<uint64_t>(chunkSize) + (chunkSize & 1u);
            if (step > fileSize - bodyOffset) {
                break;
            }
            offset = bodyOffset + step;
        }
        if (!hasFmt || !hasData || m_BlockAlign == 0) {
            return false;
        }
        m_SourceFrames = m_DataSize / m_BlockAlign;
        if (m_SourceFrames == 0) {
            return false;
        }
        m_File = file;
        m_Raw.resize(static_cast<size_t>(CHUNK_FRAMES) * m_BlockAlign);
        InitRates(m_FileRate, m_SourceFrames);
        return true;
    }

protected:
    int ReadSource(float (*out)[2], int maxFrames) override {
        if (m_ReadFrame >= m_SourceFrames) {
            return 0;
        }
        const uint64_t remaining = m_SourceFrames - m_ReadFrame;
        const size_t askFrames = static_cast<size_t>(std::min<uint64_t>(
            remaining, static_cast<uint64_t>(std::min(maxFrames, CHUNK_FRAMES))));
        const size_t askBytes = askFrames * m_BlockAlign;
        const uint64_t byteOffset = m_DataOffset + m_ReadFrame * m_BlockAlign;
        const size_t gotBytes = PreadSome(m_File->fd, byteOffset, m_Raw.data(), askBytes);
        const size_t gotFrames = gotBytes / m_BlockAlign;
        const size_t rightOffset = m_Channels > 1 ? m_BytesPerSample : 0;
        for (size_t i = 0; i < gotFrames; i++) {
            const uint8_t* frame = m_Raw.data() + i * m_BlockAlign;
            out[i][0] = DecodeSample(frame);
            out[i][1] = DecodeSample(frame + rightOffset);
        }
        m_ReadFrame += gotFrames;
        return static_cast<int>(gotFrames);
    }

    bool SeekSource(uint64_t frame) override {
        if (frame >= m_SourceFrames) {
            return false;
        }
        m_ReadFrame = frame;
        return true;
    }

private:
    float DecodeSample(const uint8_t* p) const {
        if (m_Format == 3) {
            const uint32_t bits = GetLE32(p);
            float value = 0.0f;
            memcpy(&value, &bits, sizeof(value));
            return std::isfinite(value) ? value : 0.0f;
        }
        switch (m_BitsPerSample) {
            case 8:
                return (static_cast<float>(p[0]) - 128.0f) * (1.0f / 128.0f);
            case 16:
                return static_cast<float>(static_cast<int16_t>(GetLE16(p))) * (1.0f / 32768.0f);
            case 24: {
                uint32_t u = uint32_t(p[0]) | (uint32_t(p[1]) << 8) | (uint32_t(p[2]) << 16);
                if ((u & 0x800000u) != 0) {
                    u |= 0xFF000000u;
                }
                return static_cast<float>(static_cast<int32_t>(u)) * (1.0f / 8388608.0f);
            }
            case 32:
                return static_cast<float>(static_cast<int32_t>(GetLE32(p))) * (1.0f / 2147483648.0f);
            default:
                return 0.0f;
        }
    }

    std::shared_ptr<SharedFd> m_File;
    std::vector<uint8_t> m_Raw;
    uint16_t m_Format = 0;
    uint16_t m_Channels = 0;
    uint16_t m_BitsPerSample = 0;
    uint32_t m_BytesPerSample = 0;
    uint32_t m_BlockAlign = 0;
    int m_FileRate = 0;
    uint64_t m_DataOffset = 0;
    uint64_t m_DataSize = 0;
    uint64_t m_SourceFrames = 0;
    uint64_t m_ReadFrame = 0;
};

#if !defined(__APPLE__) && !defined(__ANDROID__)
std::string FindFfmpeg() {
    const char* envPath = getenv("PATH");
    if (envPath == nullptr || envPath[0] == '\0') {
        return {};
    }
    const std::string paths(envPath);
    size_t start = 0;
    while (start <= paths.size()) {
        const size_t colon = paths.find(':', start);
        const size_t end = colon == std::string::npos ? paths.size() : colon;
        const std::string dir = paths.substr(start, end - start);
        const std::string candidate = (dir.empty() ? "." : dir) + "/ffmpeg";
        struct stat st = {};
        if (::access(candidate.c_str(), X_OK) == 0 && ::stat(candidate.c_str(), &st) == 0 && !S_ISDIR(st.st_mode)) {
            return candidate;
        }
        if (colon == std::string::npos) {
            break;
        }
        start = colon + 1;
    }
    return {};
}

class FfmpegMusicFile : public MusicFile {
public:
    ~FfmpegMusicFile() override { StopProcess(); }

    bool Open(const std::string& path) {
        m_Ffmpeg = FindFfmpeg();
        if (m_Ffmpeg.empty()) {
            return false;
        }
        m_Path = path;
        return StartAt(0);
    }

    int Read(float (*out)[2], int count) override {
        if (out == nullptr || count <= 0) {
            return 0;
        }
        int got = 0;
        if (m_HasFirstFrame) {
            out[0][0] = m_FirstFrame[0];
            out[0][1] = m_FirstFrame[1];
            m_HasFirstFrame = false;
            got = 1;
        }
        if (got >= count || m_Fd < 0) {
            return got;
        }
        const size_t wantBytes = static_cast<size_t>(count - got) * sizeof(float) * 2;
        const size_t readBytes = ReadPipeBytes(reinterpret_cast<uint8_t*>(out + got), wantBytes);
        const int readFrames = static_cast<int>(readBytes / (sizeof(float) * 2));
        if (readBytes < wantBytes) {
            StopProcess();
        }
        return got + readFrames;
    }

    bool Seek(int64_t frame) override {
        if (frame < 0) {
            return false;
        }
        StopProcess();
        return StartAt(frame);
    }

    int64_t GetLength() const override { return 0; }

private:
    bool StartAt(int64_t frame) {
        int pipeFds[2] = {-1, -1};
        if (::pipe(pipeFds) != 0) {
            return false;
        }
        ::fcntl(pipeFds[0], F_SETFD, FD_CLOEXEC);
        if (pipeFds[1] != STDOUT_FILENO) {
            ::fcntl(pipeFds[1], F_SETFD, FD_CLOEXEC);
        }

        posix_spawn_file_actions_t actions;
        posix_spawn_file_actions_init(&actions);
        posix_spawn_file_actions_addclose(&actions, pipeFds[0]);
        posix_spawn_file_actions_addopen(&actions, STDIN_FILENO, "/dev/null", O_RDONLY, 0);
        posix_spawn_file_actions_addopen(&actions, STDERR_FILENO, "/dev/null", O_WRONLY, 0);
        if (pipeFds[1] != STDOUT_FILENO) {
            posix_spawn_file_actions_adddup2(&actions, pipeFds[1], STDOUT_FILENO);
            posix_spawn_file_actions_addclose(&actions, pipeFds[1]);
        } else {
            ::fcntl(pipeFds[1], F_SETFD, 0);
        }

        std::vector<std::string> args = {m_Ffmpeg, "-nostdin", "-v", "error"};
        if (frame > 0) {
            char sec[64];
            const long long whole = static_cast<long long>(frame / SAMPLE_RATE);
            const long long frac = static_cast<long long>((frame % SAMPLE_RATE) * 1000000LL / SAMPLE_RATE);
            snprintf(sec, sizeof(sec), "%lld.%06lld", whole, frac);
            args.emplace_back("-ss");
            args.emplace_back(sec);
        }
        args.emplace_back("-i");
        args.emplace_back(m_Path);
        args.emplace_back("-f");
        args.emplace_back("f32le");
        args.emplace_back("-ac");
        args.emplace_back("2");
        args.emplace_back("-ar");
        args.emplace_back(std::to_string(SAMPLE_RATE));
        args.emplace_back("pipe:1");

        std::vector<char*> argv;
        argv.reserve(args.size() + 1);
        for (std::string& a : args) {
            argv.push_back(&a[0]);
        }
        argv.push_back(nullptr);

        pid_t pid = -1;
        const int rc = ::posix_spawn(&pid, m_Ffmpeg.c_str(), &actions, nullptr, argv.data(), environ);
        posix_spawn_file_actions_destroy(&actions);
        ::close(pipeFds[1]);
        if (rc != 0 || pid <= 0) {
            ::close(pipeFds[0]);
            return false;
        }
        m_Pid = pid;
        m_Fd = pipeFds[0];

        // Confirm ffmpeg actually decoded at least one stereo frame so invalid files or past-EOF seeks fail cleanly.
        const size_t got = ReadPipeBytes(reinterpret_cast<uint8_t*>(m_FirstFrame), sizeof(m_FirstFrame));
        if (got < sizeof(m_FirstFrame)) {
            StopProcess();
            return false;
        }
        m_HasFirstFrame = true;
        return true;
    }

    size_t ReadPipeBytes(uint8_t* dst, size_t size) {
        size_t total = 0;
        while (total < size && m_Fd >= 0) {
            const ssize_t n = ::read(m_Fd, dst + total, size - total);
            if (n < 0) {
                if (errno == EINTR) {
                    continue;
                }
                break;
            }
            if (n == 0) {
                break;
            }
            total += static_cast<size_t>(n);
        }
        return total;
    }

    void StopProcess() {
        m_HasFirstFrame = false;
        if (m_Fd >= 0) {
            ::close(m_Fd);
            m_Fd = -1;
        }
        if (m_Pid > 0) {
            ::kill(m_Pid, SIGTERM);
            int status = 0;
            while (::waitpid(m_Pid, &status, 0) < 0 && errno == EINTR) {
            }
            m_Pid = -1;
        }
    }

    std::string m_Ffmpeg;
    std::string m_Path;
    pid_t m_Pid = -1;
    int m_Fd = -1;
    float m_FirstFrame[2] = {};
    bool m_HasFirstFrame = false;
};
#endif

}  // namespace

std::unique_ptr<MusicFile> OpenHostMusicFile(const std::string& path) {
    if (path.empty()) {
        return nullptr;
    }
    int openFlags = O_RDONLY;
#ifdef O_CLOEXEC
    openFlags |= O_CLOEXEC;
#endif
    const int fd = ::open(path.c_str(), openFlags);
    if (fd < 0) {
        return nullptr;
    }
    struct stat st = {};
    if (::fstat(fd, &st) != 0 || !S_ISREG(st.st_mode) || st.st_size <= 0) {
        ::close(fd);
        return nullptr;
    }
    const auto file = std::make_shared<SharedFd>(fd);
    const uint64_t fileSize = static_cast<uint64_t>(st.st_size);
    uint8_t header[64] = {};
    const size_t headBytes = PreadSome(file->fd, 0, header, sizeof(header));

    if (auto core = TryOpenCoreStream(file, fileSize, header, headBytes)) {
        return core;
    }
    auto wav = std::make_unique<WavMusicFile>();
    if (wav->Open(file, fileSize)) {
        return wav;
    }
#if defined(__APPLE__)
    if (auto apple = OpenAppleMusicFile(path)) {
        return apple;
    }
#elif !defined(__ANDROID__)
    auto ffmpeg = std::make_unique<FfmpegMusicFile>();
    if (ffmpeg->Open(path)) {
        return ffmpeg;
    }
#endif
    return nullptr;
}

}  // namespace audio
}  // namespace pce

#endif
