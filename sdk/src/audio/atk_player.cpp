// Handles, the archive's player, 3D actors and the sound thread. A sound's samples come from the loading and streaming
// threads (stream.cpp); each 5 ms the sound thread mixes a block of every sound (mixer.cpp).

#include "atk_internal.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <atomic>
#include <chrono>
#include <new>
#include <string>
#include <vector>

#include "mixer.h"
#include "nn/atk/atk_Sound3DEngine.h"
#include "nn/os/os_Thread.h"
#include "os/internal.h"
#include "pce/audio.h"
#include "pce/music.h"
#include "snd/target/audio_system.h"

namespace {

using pce::snd::BUS_COUNT;
using pce::snd::CHANNELS;
using pce::snd::Fader;
using pce::snd::LoadedWave;
using pce::snd::SoundEntry;
using pce::snd::WaveInfo;

const int SOUND_COUNT = 256;
const int64_t FRAME_NANOSECONDS = 5000000;  // one audio frame of the console's renderer
const int HOLD_FRAMES = 20;  // a held sound ends when it is not held again for this long
const uint32_t RESULT_SUCCESS = 0;
const uint32_t RESULT_NOT_FOUND = 1;
const uint32_t RESULT_NO_SOUND_LEFT = 2;
// The fields of the game's start info, from the pointer the toolkit is given (snd::target::StartInfoNX).
const uint32_t START_FLAG_START_OFFSET = 1 << 0;
const uint32_t START_FLAG_PLAYER = 1 << 1;
const uint32_t START_FLAG_STREAM_INFO = 1 << 5;
const uint32_t START_FLAG_LISTENER = 1 << 16;

struct StartData {
    uint32_t flags;
    int32_t offsetType;
    int32_t offsetMilliseconds;
    int32_t playerId;
    uint8_t pad_10[0x38 - 0x10];
    const char* streamPath;
    const void* streamData;
    uint64_t streamSize;
    bool (*userCallback)(int32_t* param, void* argument);
    void* userArgument;
    uint8_t pad_60[0x158 - 0x60];
    const nn::atk::SubMix* listener;
};
static_assert(offsetof(StartData, streamPath) == 0x38 && offsetof(StartData, userCallback) == 0x50 &&
                  offsetof(StartData, listener) == 0x158,
              "StartData");

// The bits of a sound's 3D flags (the game sets them in snd::target::Sound3DActorNX::StartSound).
const uint32_t FLAG_3D_VOLUME = 1 << 0;
const uint32_t FLAG_3D_FILTER = 1 << 1;
const uint32_t FLAG_3D_PAN = 1 << 2;
const uint32_t FLAG_3D_SPAN = 1 << 3;

// What our calculator gets besides what the header declares.
struct ActorParam : nn::atk::Sound3DParam {
    float decayRatio;
    uint8_t decayCurve;
    uint8_t dopplerFactor;
};

enum State { STATE_FREE, STATE_PREPARED, STATE_PLAYING };

// What the game's OutputBusMixVolume holds.
struct BusMixVolume {
    int channelCount;
    float volume[24];
};
static_assert(sizeof(BusMixVolume) == sizeof(nn::atk::OutputBusMixVolume), "BusMixVolume");

struct Sound : nn::atk::detail::BasicSound {
    uint8_t pad_08[0x110 - 8];
    uint32_t id;  // 0x110: the game reads it here
    State state;
    uint32_t generation;  // counts the sounds that used this place
    nn::atk::SoundHandle* handle;
    const void* owner;  // the archive player
    const nn::atk::SoundArchive* archive;
    const nn::atk::SubMix* mix;
    SoundEntry entry;
    uint32_t playerId;
    int priority;
    uint64_t startOrder;

    // Where the samples come from.
    WaveInfo wave;
    bool known;   // `wave` is what the file says
    bool ready, failed;
    int channels;
    int stream;  // -1 for a wave
    LoadedWave* loaded;
    std::shared_ptr<const pce::audio::SoundReplacement> other;  // plays in the place of the game's wave
    pce::snd::WaveReader reader;
    int64_t startOffset;  // in frames
    int64_t position;     // in frames, loops not taken off

    // What the game has set.
    Fader volume, track, mute, pause, stop;
    float pitch, pan, span, lowPass;
    int filterType;
    float filterValue;
    int mixMode;
    nn::atk::MixParameter mixParameter[2];
    BusMixVolume busMix;
    bool busMixEnabled;
    float mainSend, send[BUS_COUNT];
    bool paused, frozen, stopping, hold;
    int holdLeft;

    // The place in the world.
    const nn::atk::Sound3DActor* actor;
    nn::atk::SoundAmbientParam ambient;
    nn::atk::SoundArchive::Sound3DInfo info3d;

    pce::snd::Voice voice;
};
static_assert(offsetof(Sound, id) == 0x110, "BasicSound id");

Sound s_Sounds[SOUND_COUNT];
uint64_t s_StartCount;

// Waves read from the archive, kept for the next time. Under the sound lock.
const int KEPT_WAVE_COUNT = 512;
const uint64_t KEPT_WAVE_BYTES = 64 << 20;
LoadedWave* s_Waves[KEPT_WAVE_COUNT];
uint32_t s_WaveUse;

void Free(Sound* sound) {
    if (sound->state == STATE_FREE) {
        return;
    }
    if (sound->handle != nullptr) {
        sound->handle->m_pSound = nullptr;
        sound->handle = nullptr;
    }
    if (sound->stream >= 0) {
        pce::snd::CloseStream(sound->stream);
        sound->stream = -1;
    }
    if (sound->loaded != nullptr) {
        sound->loaded->references--;
        sound->loaded = nullptr;
    }
    sound->other.reset();
    sound->actor = nullptr;
    sound->state = STATE_FREE;
    sound->generation++;
}

float Clamp(float v, float lo, float hi) { return v < lo ? lo : v > hi ? hi : v; }

// The volumes left and right for a pan from -1 to 1: the same power everywhere. Curve 1 has 1 in the middle, the
// others 1 at the sides.
void PanVolumes(float pan, uint8_t curve, float* left, float* right) {
    pan = Clamp(pan, -1.0f, 1.0f);
    float scale = curve == 1 ? 1.41421356f : 1.0f;
    *left = scale * sqrtf((1.0f - pan) * 0.5f);
    *right = scale * sqrtf((1.0f + pan) * 0.5f);
}

// The volumes of source channel `c` at the speakers (front left and right, rear left and right, centre, low).
void SpeakerVolumes(const Sound& s, int c, int speakers, float* out) {
    memset(out, 0, sizeof(float) * CHANNELS);
    if (s.mixMode == 1) {
        const nn::atk::MixParameter& p = s.mixParameter[c];
        out[0] = p.fL;
        out[1] = p.fR;
        out[2] = p.rL;
        out[3] = p.rR;
        out[4] = p.fC;
        out[5] = p.lfe;
    } else {
        float pan = s.pan + s.ambient.pan;
        float left, right;
        if (s.channels == 1) {
            PanVolumes(pan, s.entry.panCurve, &left, &right);
        } else if (s.entry.panBalance) {
            PanVolumes(pan, s.entry.panCurve, &left, &right);
            (c == 0 ? right : left) = 0.0f;
        } else {
            PanVolumes(pan + (c == 0 ? -1.0f : 1.0f), s.entry.panCurve, &left, &right);
        }
        // 0 is the front, 2 the rear.
        float span = Clamp(s.span + s.ambient.span, 0.0f, 2.0f);
        float front = sqrtf(1.0f - span * 0.5f), rear = sqrtf(span * 0.5f);
        out[0] = left * front;
        out[1] = right * front;
        out[2] = left * rear;
        out[3] = right * rear;
    }
    if (speakers < 6 && out[4] != 0.0f) {
        // No centre in the mix: from both sides at the same power.
        out[0] += out[4] * 0.70710678f;
        out[1] += out[4] * 0.70710678f;
        out[4] = 0.0f;
    }
    if (speakers < 4) {
        out[0] += out[2];
        out[1] += out[3];
    }
}

void MakeSettings(const Sound& s, float volume, pce::snd::VoiceSettings* out) {
    out->ratio = static_cast<double>(s.pitch) * s.ambient.pitch * s.wave.sampleRate / pce::audio::SAMPLE_RATE;
    out->lowPass = Clamp(1.0f + s.lowPass, 0.0f, 1.0f);
    out->filterType = s.filterType;
    out->filterValue = s.filterValue;
    // The filter for distance has a type too. The game sets it to "none".
    if (s.filterType <= 0 && s.ambient.biquadFilterType > 0 && s.ambient.biquadFilterValue > 0.0f) {
        out->filterType = s.ambient.biquadFilterType;
        out->filterValue = s.ambient.biquadFilterValue;
    }
    const pce::snd::SubMixState* mix = pce::snd::GetSubMixState(s.mix, false);
    if (mix == nullptr) {
        return;
    }
    for (int c = 0; c < s.channels; c++) {
        if (s.busMixEnabled) {
            for (int o = 0; o < mix->channelCount && o < s.busMix.channelCount; o++) {
                out->gain[c][0][o] = volume * s.busMix.volume[o];
            }
            continue;
        }
        float speaker[CHANNELS];
        SpeakerVolumes(s, c, mix->channelCount, speaker);
        for (int b = 0; b < mix->busCount; b++) {
            // The main send is an offset to the archive's, which is full for every sound: -1 is silence.
            float send = b == 0 ? Clamp(1.0f + s.mainSend, 0.0f, 1.0f) : Clamp(s.send[b], 0.0f, 1.0f);
            for (int o = 0; o < mix->channelCount; o++) {
                out->gain[c][b][o] = volume * send * speaker[o];
            }
        }
    }
}

int ReadSamples(void* context, float* const* out, int count, bool* ended) {
    Sound* s = static_cast<Sound*>(context);
    if (s->stream >= 0) {
        return pce::snd::ReadStream(s->stream, out, count, ended);
    }
    int got = s->reader.Read(out, count);
    *ended = got < count;
    return got;
}

// Sees whether the streaming thread is ready with a sound's first samples.
bool IsReady(Sound* s) {
    if (!s->ready && s->stream >= 0 && pce::snd::IsStreamReady(s->stream)) {
        s->failed = pce::snd::IsStreamBad(s->stream);
        s->channels = pce::snd::GetStreamChannels(s->stream);
        s->ready = true;
    }
    return s->ready;
}

// One 5 ms frame of a sound.
void Advance(Sound* s) {
    if (s->state == STATE_FREE) {
        return;
    }
    if (s->hold && --s->holdLeft <= 0 && !s->stopping) {
        s->stopping = true;
        s->stop.Set(0.0f, 1);
    }
    bool ready = IsReady(s);
    bool heard = s->state == STATE_PLAYING && ready && !s->failed && !s->frozen;
    // A sound that is not heard ends without a fade; so does one that could not be read, as if it were over.
    if (!heard && ((s->stopping && s->stop.frames <= 1) || (s->state == STATE_PLAYING && ready && s->failed))) {
        Free(s);
        return;
    }
    float volume = s->volume.Step() * s->track.Step() * s->mute.Step() * s->stop.Step();
    if (!heard) {
        return;
    }
    volume *= s->pause.Step() * s->ambient.volume * (s->entry.volume / 127.0f) * (s->entry.trackVolume / 127.0f);
    pce::snd::VoiceSettings settings;
    MakeSettings(*s, volume, &settings);
    int consumed = 0;
    bool more = pce::snd::MixVoice(&s->voice, settings, s->channels, ReadSamples, s, s->mix, &consumed);
    s->position += consumed;
    s->frozen = s->paused && s->pause.frames == 0;
    if (!more || (s->stopping && s->stop.frames == 0)) {
        Free(s);
    }
}

// The position within the file: a loop goes back to its start.
int64_t FilePosition(const Sound* sound) {
    int64_t position = sound->position;
    if (sound->wave.loop && position >= sound->wave.frames) {
        position = sound->wave.loopStart +
                   (position - sound->wave.loopStart) % (sound->wave.frames - sound->wave.loopStart);
    }
    return position;
}

// ---- the sound thread ----

struct Thread {
    nn::os::ThreadType thread;
    std::atomic<bool> exit;
    bool running;
    nn::atk::SoundSystem::SoundFrameUserCallback callback;
    uintptr_t argument;
    pce::audio::Output* output;
};
Thread s_Thread;
alignas(0x1000) uint8_t s_ThreadStack[0x10000];

// One frame of the renderer: mixes a block.
void Step(float* interleaved) {
    pce::snd::SoundLock lock;
    snd::target::AudioSystem* audio = snd::target::AudioSystem::GetInstance();
    pce::snd::BeginBlock();
    for (Sound& sound : s_Sounds) {
        Advance(&sound);
    }
    if (audio->m_MasterVolumeFadeFrame < audio->m_MasterVolumeFadeFrames) {
        audio->m_MasterVolumeFadeFrame++;
    }
    pce::snd::EndBlock(audio->GetMasterVolume(), audio->m_OutputMode == 0, interleaved);
    audio->m_FrameCount.fetch_add(1);
    if (s_Thread.callback != nullptr) {
        s_Thread.callback(s_Thread.argument);
    }
}

std::atomic<bool> s_IsPaused{false}, s_IsFilmed{false};
const int EXTRA_SOUNDS_MAX = 4;
std::atomic<void (*)(float*, int)> s_ExtraSounds[EXTRA_SOUNDS_MAX];  // the first is SetExtraSound's
std::atomic<void (*)(const float*)> s_Listener{nullptr};

// The output sets the pace: a block is mixed as soon as there is room for it.
void RunWithOutput(pce::audio::Output* output) {
    static float s_Block[pce::audio::BLOCK_FRAMES * CHANNELS];
    while (!s_Thread.exit) {
        if (output->WaitForRoom(100)) {
            if (s_IsPaused || s_IsFilmed) {
                memset(s_Block, 0, sizeof(s_Block));
                output->Write(s_Block);
                continue;
            }
            Step(s_Block);
            for (const auto& extra : s_ExtraSounds) {
                if (void (*add)(float*, int) = extra.load()) {
                    add(s_Block, pce::audio::BLOCK_FRAMES);
                }
            }
            output->Write(s_Block);
            if (void (*listener)(const float*) = s_Listener.load()) {
                listener(s_Block);
            }
        }
    }
}

// Without an output the game's clock sets the pace. In tests that clock runs faster than real time, frame by frame; a
// sound still has to end after its length by that clock. So no time is left out, files are waited for, and whoever
// asks about the sounds first brings them up to the clock.
int64_t s_ClockTime;  // up to where the blocks are mixed
// For a recorder (a test's): the extra sounds are added outside the lock, so its blocks wait here until this thread takes them.
std::atomic<void (*)(const float*)> s_Recorder{nullptr};
std::vector<float> s_ToRecord;

bool IsByClock() { return s_Thread.running && s_Thread.output == nullptr; }

// Loads what is asked for and waits until every stream has enough for a block.
void WaitForFiles() {
    pce::snd::LoadWaves();
    for (Sound& sound : s_Sounds) {
        if (sound.state != STATE_FREE && sound.stream >= 0) {
            pce::snd::WaitForStream(sound.stream);
        }
    }
}

void CatchUp() {
    static float s_Block[pce::audio::BLOCK_FRAMES * CHANNELS];
    pce::snd::SoundLock lock;
    if (!IsByClock()) {
        return;
    }
    while (pce::os::MonotonicNanoseconds() - s_ClockTime >= FRAME_NANOSECONDS) {
        s_ClockTime += FRAME_NANOSECONDS;
        WaitForFiles();
        Step(s_Block);
        if (void (*listener)(const float*) = s_Listener.load()) {
            listener(s_Block);
        }
        if (s_Recorder.load() != nullptr) {
            s_ToRecord.insert(s_ToRecord.end(), s_Block, s_Block + pce::audio::BLOCK_FRAMES * CHANNELS);
        }
    }
}

void Record() {
    void (*const recorder)(const float*) = s_Recorder.load();
    std::vector<float> samples;
    {
        pce::snd::SoundLock lock;
        samples.swap(s_ToRecord);
    }
    for (size_t at = 0; recorder != nullptr && at < samples.size(); at += pce::audio::BLOCK_FRAMES * CHANNELS) {
        for (const auto& extra : s_ExtraSounds) {
            if (void (*add)(float*, int) = extra.load()) {
                add(&samples[at], pce::audio::BLOCK_FRAMES);
            }
        }
        recorder(&samples[at]);
    }
}

void RunByClock() {
    while (!s_Thread.exit) {
        CatchUp();
        Record();
        nn::os::SleepThread(nn::TimeSpan::FromMilliSeconds(5));
    }
}

void RunSoundThread(void* /*argument*/) {
    if (s_Thread.output != nullptr) {
        RunWithOutput(s_Thread.output);
    } else {
        RunByClock();
    }
}

// ---- the players ----

struct Addon {
    std::string name;
    const nn::atk::SoundArchive* archive;
    const nn::atk::SoundDataManager* data;
};

struct Player {
    const nn::atk::SoundArchive* archive = nullptr;
    const nn::atk::SoundDataManager* data = nullptr;
    std::vector<Addon> addons;
};

Player*& State_(nn::atk::SoundArchivePlayer* player) { return *reinterpret_cast<Player**>(player->pad_08); }

struct Actor {
    nn::atk::SoundArchivePlayer* player;
    const nn::atk::Sound3DManager* manager;
    bool placed;
};
Actor* State_(nn::atk::Sound3DActor* actor) { return reinterpret_cast<Actor*>(actor->pad_08); }
const Actor* State_(const nn::atk::Sound3DActor* actor) { return reinterpret_cast<const Actor*>(actor->pad_08); }

// The game's engine, which the managers keep.
nn::atk::Sound3DEngine*& EngineOf(nn::atk::Sound3DManager* manager) {
    return *reinterpret_cast<nn::atk::Sound3DEngine**>(manager->pad_00);
}

void ClearAmbient(nn::atk::SoundAmbientParam* ambient) {
    memset(ambient, 0, sizeof(*ambient));
    ambient->volume = 1.0f;
    ambient->pitch = 1.0f;
}

// Asks the engine how a sound is heard from its actor's place.
void Update3d(Sound* s) {
    if (s->actor == nullptr) {
        return;
    }
    const nn::atk::Sound3DManager* manager = State_(s->actor)->manager;
    nn::atk::Sound3DEngine* engine = manager != nullptr ? EngineOf(const_cast<nn::atk::Sound3DManager*>(manager)) : nullptr;
    // Without a listener there is nothing to measure from.
    if (engine == nullptr || manager->m_ListenerList.empty()) {
        return;
    }
    ActorParam param = {};
    memcpy(param.position, &s->actor->m_Position, sizeof(param.position));
    memcpy(param.velocity, &s->actor->m_Velocity, sizeof(param.velocity));
    param.position[3] = param.velocity[3] = 0.0f;
    // The game puts its distance rate into the second byte of the sound's flags.
    param.soundUserParam = s->info3d.flags;
    param.decayRatio = s->info3d.decayRatio;
    param.decayCurve = s->info3d.decayCurve;
    param.dopplerFactor = s->info3d.dopplerFactor;
    uint32_t flags = s->info3d.flags;
    uint32_t wanted = (flags & FLAG_3D_VOLUME ? nn::atk::SOUND3D_UPDATE_VOLUME : 0) |
                      (flags & FLAG_3D_PAN ? nn::atk::SOUND3D_UPDATE_PAN : 0) |
                      (flags & FLAG_3D_SPAN ? nn::atk::SOUND3D_UPDATE_SPAN : 0) |
                      (flags & FLAG_3D_FILTER ? nn::atk::SOUND3D_UPDATE_FILTER : 0) |
                      (s->info3d.dopplerFactor != 0 ? nn::atk::SOUND3D_UPDATE_PITCH : 0);
    nn::atk::SoundAmbientParam ambient;
    ClearAmbient(&ambient);
    engine->UpdateAmbientParam(&ambient, manager, &param, s->id, wanted);
    s->ambient = ambient;
}

}  // namespace

namespace pce {
namespace snd {

SoundLock::SoundLock() { nn::os::LockMutex(&nn::atk::detail::driver::SoundThread::GetInstance()->m_Mutex); }
SoundLock::~SoundLock() { nn::os::UnlockMutex(&nn::atk::detail::driver::SoundThread::GetInstance()->m_Mutex); }

void RenderBlock(float* interleaved) { Step(interleaved); }

void StopSoundsIn(const void* data, size_t size) {
    SoundLock lock;
    const uint8_t* begin = static_cast<const uint8_t*>(data);
    for (Sound& s : s_Sounds) {
        if (s.state != STATE_FREE && s.stream < 0 && s.ready && !s.failed && s.loaded == nullptr) {
            const uint8_t* samples = s.reader.wave.channel[0].samples;
            if (samples >= begin && samples < begin + size) {
                Free(&s);
            }
        }
    }
}

namespace {

/** The samples that take the place of the game's wave. They repeat only if it does: a script may wait for the end of one that doesn't. */
WaveData GetWaveOf(const pce::audio::SoundReplacement& other, const WaveInfo& own) {
    WaveData wave;
    wave.codec = Codec_Pcm16;
    wave.channels = other.samples[1].empty() ? 1 : 2;
    wave.info.sampleRate = other.sampleRate;
    wave.info.loop = own.loop && other.loopEnd > other.loopStart;
    wave.info.loopStart = other.loopStart;
    wave.info.frames = wave.info.loop ? other.loopEnd : static_cast<int64_t>(other.samples[0].size());
    for (int c = 0; c < wave.channels; c++) {
        wave.channel[c].samples = reinterpret_cast<const uint8_t*>(other.samples[c].data());
    }
    return wave;
}

void BeginWave(Sound* s, const WaveData& own) {
    const WaveData wave = s->other != nullptr ? GetWaveOf(*s->other, own.info) : own;
    s->reader.Start(wave);
    s->wave = wave.info;
    s->channels = wave.channels;
    s->startOffset = s->startOffset * wave.info.sampleRate / 1000;
    s->reader.Skip(s->startOffset);
    s->position = s->startOffset;
    s->known = s->ready = true;
}

LoadedWave* FindKeptWave(uint64_t key) {
    SoundLock lock;
    for (LoadedWave* wave : s_Waves) {
        if (wave != nullptr && wave->key == key) {
            wave->references++;
            return wave;
        }
    }
    return nullptr;
}

// Keeps a new wave; the ones unused for the longest make room.
void KeepWave(LoadedWave* wave) {
    uint64_t total = wave->size;
    int place = -1;
    for (int i = 0; i < KEPT_WAVE_COUNT; i++) {
        if (s_Waves[i] == wave) {
            return;
        }
        if (s_Waves[i] == nullptr) {
            place = i;
        } else {
            total += s_Waves[i]->size;
        }
    }
    while (place < 0 || total > KEPT_WAVE_BYTES) {
        int oldest = -1;
        for (int i = 0; i < KEPT_WAVE_COUNT; i++) {
            if (s_Waves[i] != nullptr && s_Waves[i]->references == 0 &&
                (oldest < 0 || s_Waves[i]->lastUse < s_Waves[oldest]->lastUse)) {
                oldest = i;
            }
        }
        if (oldest < 0) {
            break;  // all in use; there are fewer sounds than places
        }
        total -= s_Waves[oldest]->size;
        free(s_Waves[oldest]->data);
        free(s_Waves[oldest]);
        s_Waves[oldest] = nullptr;
        place = oldest;
    }
    s_Waves[place] = wave;
}

}  // namespace

LoadedWave* LoadWaveOfSlot(int slot, uint32_t generation) {
    const nn::atk::SoundArchive* archive;
    SoundEntry entry;
    {
        SoundLock lock;
        const Sound& s = s_Sounds[slot];
        if (s.state == STATE_FREE || s.generation != generation) {
            return nullptr;
        }
        archive = s.archive;
        entry = s.entry;
    }
    return LoadWave(archive, entry, FindKeptWave);
}

void FinishWaveLoad(int slot, uint32_t generation, LoadedWave* wave) {
    SoundLock lock;
    if (wave != nullptr) {
        KeepWave(wave);
        wave->lastUse = ++s_WaveUse;
    }
    Sound* s = &s_Sounds[slot];
    if (s->state == STATE_FREE || s->generation != generation) {
        if (wave != nullptr) {
            wave->references--;
        }
        return;
    }
    if (wave == nullptr) {
        static int warnings = 0;
        if (warnings++ < 8) {
            fprintf(stderr, "[sound] cannot load the wave of sound %08x\n", s->id);
        }
        s->failed = s->ready = true;
        return;
    }
    s->loaded = wave;
    BeginWave(s, wave->wave);
}

}  // namespace snd
}  // namespace pce

namespace nn {
namespace atk {

using pce::snd::SoundLock;

namespace detail {

bool g_IsCaptureEnabled;

namespace driver {

const int32_t VoiceCountMax = 96;

SoundThread* SoundThread::GetInstance() {
    // Set up at first use: nothing here may run before main.
    static SoundThread* instance = [] {
        static SoundThread thread;
        nn::os::InitializeMutex(&thread.m_Mutex, true, 0);
        return &thread;
    }();
    return instance;
}

VoiceManager* VoiceManager::GetInstance() {
    static VoiceManager manager;
    return &manager;
}

int32_t VoiceManager::GetActiveCount() const {
    SoundLock lock;
    int32_t count = 0;
    for (const Sound& sound : s_Sounds) {
        count += sound.state != STATE_FREE;
    }
    return count < VoiceCountMax ? count : VoiceCountMax;
}

// The toolkit's opus decoders work in the caller's buffer; ours have memory of their own (stream.cpp).
struct OpusDecoderManager {
    static size_t GetRequiredMemSize(int32_t count);
    static void Initialize(void* buffer, size_t size, int32_t count);
    static void Finalize();
};
struct HardwareOpusDecoderManager {
    static size_t GetRequiredMemSize(int32_t count);
    static void Initialize(void* buffer, size_t size, int32_t count);
    static void Finalize();
};
size_t OpusDecoderManager::GetRequiredMemSize(int32_t count) { return 0x100u * (count > 0 ? count : 1); }
void OpusDecoderManager::Initialize(void*, size_t, int32_t) {}
void OpusDecoderManager::Finalize() {}
size_t HardwareOpusDecoderManager::GetRequiredMemSize(int32_t count) { return 0x100u * (count > 0 ? count : 1); }
void HardwareOpusDecoderManager::Initialize(void*, size_t, int32_t) {}
void HardwareOpusDecoderManager::Finalize() {}

}  // namespace driver

// ---- BasicSound ----

BasicSound::~BasicSound() {}
void BasicSound::vfunc2() {}
void BasicSound::vfunc3() {}
void BasicSound::vfunc4() {}
bool BasicSound::IsPrepared() const {
    pce::snd::SoundLock lock;
    if (IsByClock()) {
        WaitForFiles();
    }
    return IsReady(static_cast<Sound*>(const_cast<BasicSound*>(this)));
}

#define SOUND static_cast<Sound*>(this)

void BasicSound::StartPrepared() {
    SoundLock lock;
    if (SOUND->state == STATE_PREPARED) {
        SOUND->state = STATE_PLAYING;
    }
}

void BasicSound::Stop(int fadeFrames) {
    SoundLock lock;
    // At least one frame, so that it does not click.
    int frames = fadeFrames > 0 ? fadeFrames : 1;
    if (!SOUND->stopping || frames < SOUND->stop.frames) {
        SOUND->stopping = true;
        SOUND->stop.Set(0.0f, frames);
    }
}

void BasicSound::Mute(bool mute, int fadeFrames) {
    SoundLock lock;
    SOUND->mute.Set(mute ? 0.0f : 1.0f, fadeFrames);
}

// It plays on while it fades out, then stands still.
void BasicSound::Pause(bool pause, int fadeFrames) {
    SoundLock lock;
    SOUND->paused = pause;
    SOUND->pause.Set(pause ? 0.0f : 1.0f, fadeFrames);
    if (!pause) {
        SOUND->frozen = false;
    }
}

void BasicSound::SetVolume(float volume, int fadeFrames) {
    SoundLock lock;
    SOUND->volume.Set(volume, fadeFrames);
}

void BasicSound::SetPitch(float pitch) { SOUND->pitch = pitch > 0.0f && pitch < 128.0f ? pitch : 1.0f; }
void BasicSound::SetLpfFreq(float offset) { SOUND->lowPass = offset; }
void BasicSound::SetBiquadFilter(int type, float value) {
    SOUND->filterType = type;
    SOUND->filterValue = value;
}
void BasicSound::SetMixMode(int mode) { SOUND->mixMode = mode; }
void BasicSound::SetPan(float pan) { SOUND->pan = pan; }
void BasicSound::SetSurroundPan(float pan) { SOUND->span = pan; }
void BasicSound::SetMainSend(float send) { SOUND->mainSend = send; }
void BasicSound::SetFxSend(int bus, float send) { SetSend(bus + 1, send); }
void BasicSound::SetSend(int bus, float send) {
    if (bus > 0 && bus < BUS_COUNT) {
        SOUND->send[bus] = send;
    }
}
// The game sets the same volumes for both channels and only for the first bus.
void BasicSound::SetOutputBusMixVolume(int, int, int bus, OutputBusMixVolume volume) {
    if (bus == 0) {
        memcpy(&SOUND->busMix, &volume, sizeof(volume));
    }
}
void BasicSound::SetOutputMixParameter(int, int channel, MixParameter param) {
    if (channel >= 0 && channel < 2) {
        SOUND->mixParameter[channel] = param;
    }
}
void BasicSound::SetOutputBusMixVolumeEnabled(int, int bus, bool enabled) {
    if (bus == 0) {
        SOUND->busMixEnabled = enabled;
    }
}

#undef SOUND

// ---- the sounds by kind ----

static Sound* OfKind(void* handle, pce::snd::SoundKind kind) {
    Sound* sound = static_cast<Sound*>(static_cast<SoundHandle*>(handle)->m_pSound);
    return sound != nullptr && sound->entry.kind == kind ? sound : nullptr;
}
StreamSoundRef::StreamSoundRef(void* handle)
    : m_Sound(reinterpret_cast<StreamSound*>(OfKind(handle, pce::snd::Kind_Stream))) {}
StreamSoundRef::~StreamSoundRef() {}
WaveSoundRef::WaveSoundRef(void* handle)
    : m_Sound(reinterpret_cast<WaveSound*>(OfKind(handle, pce::snd::Kind_Wave))) {}
WaveSoundRef::~WaveSoundRef() {}
SequenceSoundRef::SequenceSoundRef(void* handle)
    : m_Sound(reinterpret_cast<SequenceSound*>(OfKind(handle, pce::snd::Kind_Sequence))) {}
SequenceSoundRef::~SequenceSoundRef() {}

static bool ReadInfo(const void* object, nn::atk::SoundInfo* info) {
    const Sound* sound = static_cast<const Sound*>(object);
    memset(info, 0, sizeof(*info));
    if (!sound->known) {
        return false;  // still loading
    }
    info->isLoop = sound->wave.loop;
    info->sampleRate = sound->wave.sampleRate;
    info->loopStart = sound->wave.loopStart;
    info->loopEnd = sound->wave.frames;
    return true;
}

void StreamSound::SetTrackVolume(float volume, uint32_t tracks, int fadeFrames) {
    SoundLock lock;
    // Every stream of the game has one track.
    if ((tracks & 1) != 0) {
        reinterpret_cast<Sound*>(this)->track.Set(volume, fadeFrames);
    }
}
bool StreamSound::ReadSoundInfo(SoundInfo* info) const { return ReadInfo(this, info); }
int64_t StreamSound::GetPlaySamplePosition(bool) const {
    SoundLock lock;
    return FilePosition(reinterpret_cast<const Sound*>(this));
}
bool WaveSound::ReadSoundInfo(SoundInfo* info) const { return ReadInfo(this, info); }
int64_t WaveSound::GetPlaySamplePosition(bool) const {
    SoundLock lock;
    return FilePosition(reinterpret_cast<const Sound*>(this));
}
void WaveSound::SetChannelPriority(int priority) { reinterpret_cast<Sound*>(this)->priority = priority; }
void SequenceSound::SetChannelPriority(int) {}

}  // namespace detail

// ---- SoundHandle ----

void SoundHandle::DetachSound() {
    SoundLock lock;
    if (m_pSound != nullptr) {
        Sound* sound = static_cast<Sound*>(m_pSound);
        if (sound->handle == this) {
            sound->handle = nullptr;
        }
        m_pSound = nullptr;
    }
}

void SoundHandle::CalculateSoundParamCalculationValues(SoundParamCalculationValues* values) const {
    SoundLock lock;
    const Sound* sound = static_cast<const Sound*>(m_pSound);
    values->volume = sound != nullptr ? sound->volume.value * sound->mute.value : 0.0f;
    values->output.volume = 1.0f;
}

// ---- starting sounds ----

SoundStartable::~SoundStartable() {}

static int32_t Start(SoundStartable* self, SoundHandle* handle, uint32_t id, bool hold, const char* addon,
                     const SoundStartable::StartInfo* startInfo, bool play) {
    SoundLock lock;
    int32_t result = self->detail_SetupSound(handle, id, hold, addon, startInfo);
    if (result == RESULT_SUCCESS && play && handle->m_pSound != nullptr) {
        handle->m_pSound->StartPrepared();
    }
    return result;
}

int32_t SoundStartable::StartSound(SoundHandle* handle, uint32_t id, const char* addon, const StartInfo* info) {
    return Start(this, handle, id, false, addon, info, true);
}
int32_t SoundStartable::HoldSound(SoundHandle* handle, uint32_t id, const char* addon, const StartInfo* info) {
    return Start(this, handle, id, true, addon, info, true);
}
int32_t SoundStartable::PrepareSound(SoundHandle* handle, uint32_t id, const char* addon, const StartInfo* info) {
    return Start(this, handle, id, false, addon, info, false);
}

SoundArchivePlayer::SoundArchivePlayer() { State_(this) = nullptr; }
SoundArchivePlayer::~SoundArchivePlayer() { Finalize(); }

bool SoundArchivePlayer::Initialize(const InitializeParam& param) {
    Finalize();
    Player* player = new Player();
    player->archive = param.soundArchive;
    player->data = static_cast<const SoundDataManager*>(param.soundDataManager);
    SoundLock lock;
    State_(this) = player;
    return player->archive != nullptr;
}

void SoundArchivePlayer::Finalize() {
    SoundLock lock;
    for (Sound& sound : s_Sounds) {
        if (sound.state != STATE_FREE && sound.owner == this) {
            Free(&sound);
        }
    }
    delete State_(this);
    State_(this) = nullptr;
}

// The sound thread does the rest of the work of each frame.
void SoundArchivePlayer::Update() {
    CatchUp();
    SoundLock lock;
    for (Sound& sound : s_Sounds) {
        if (sound.state != STATE_FREE && sound.owner == this) {
            Update3d(&sound);
        }
    }
}

// The buffers are never used, but the game allocates them, so the sizes are small and not zero.
int32_t SoundArchivePlayer::GetRequiredStreamBufferTimes(const SoundArchive*) const { return 2; }
size_t SoundArchivePlayer::GetRequiredStreamBufferSize(const SoundArchive*) { return 0x1000; }
size_t SoundArchivePlayer::GetRequiredStreamCacheSize(const SoundArchive*, size_t size) {
    return size != 0 ? size : 0x1000;
}
size_t SoundArchivePlayer::GetRequiredUserParamSize(const SoundArchive*) { return 0x100; }
size_t SoundArchivePlayer::GetRequiredWorkSize(const InitializeParam&) { return 0x1000; }

void SoundArchivePlayer::AddAddonSoundArchive(const char* name, const AddonSoundArchive* archive,
                                              const void* dataManager) {
    SoundLock lock;
    if (State_(this) != nullptr) {
        State_(this)->addons.push_back({name, archive, static_cast<const SoundDataManager*>(dataManager)});
    }
}

void SoundArchivePlayer::RemoveAddonSoundArchive(const AddonSoundArchive* archive) {
    SoundLock lock;
    if (State_(this) == nullptr) {
        return;
    }
    std::vector<Addon>& addons = State_(this)->addons;
    for (size_t i = 0; i < addons.size();) {
        if (addons[i].archive == archive) {
            addons.erase(addons.begin() + i);
        } else {
            i++;
        }
    }
}

// Keeps to the number of sounds an archive's player may have at once: the weakest and among those the oldest goes.
static bool MakeRoom(const SoundArchive* archive, uint32_t playerId, int kind) {
    int limit = pce::snd::GetPlayerLimit(archive, playerId);
    int count = 0;
    Sound* weakest = nullptr;
    for (Sound& s : s_Sounds) {
        if (s.state == STATE_FREE || s.archive != archive || s.playerId != playerId || s.stopping) {
            continue;
        }
        count++;
        if (weakest == nullptr || s.priority < weakest->priority ||
            (s.priority == weakest->priority && s.startOrder < weakest->startOrder)) {
            weakest = &s;
        }
    }
    if (count >= limit) {
        if (weakest == nullptr) {
            return false;
        }
        weakest->Stop(1);
    }
    return true;
}

int32_t SoundArchivePlayer::detail_SetupSound(SoundHandle* handle, uint32_t id, bool hold, const char* addon,
                                              const StartInfo* startInfo) {
    SoundLock lock;
    Player* player = State_(this);
    if (player == nullptr || handle == nullptr) {
        return RESULT_NOT_FOUND;
    }
    Sound* current = static_cast<Sound*>(handle->m_pSound);
    if (hold && current != nullptr && current->hold && current->id == id) {
        current->holdLeft = HOLD_FRAMES;
        return RESULT_SUCCESS;
    }
    const SoundArchive* archive = player->archive;
    const SoundDataManager* data = player->data;
    if (addon != nullptr) {
        for (const Addon& a : player->addons) {
            if (a.name == addon) {
                archive = a.archive;
                data = a.data;
            }
        }
    }
    const StartData* start = reinterpret_cast<const StartData*>(startInfo);
    bool stream = start != nullptr && (start->flags & START_FLAG_STREAM_INFO) != 0;
    SoundEntry entry;
    if (!pce::snd::ReadSound(archive, id, &entry)) {
        return RESULT_NOT_FOUND;
    }
    uint32_t playerId = entry.playerId;
    if (start != nullptr && (start->flags & START_FLAG_PLAYER) != 0) {
        playerId = static_cast<uint32_t>(start->playerId);
    }
    handle->DetachSound();
    if (!MakeRoom(archive, playerId, entry.kind)) {
        return RESULT_NO_SOUND_LEFT;
    }
    int slot = 0;
    while (slot < SOUND_COUNT && s_Sounds[slot].state != STATE_FREE) {
        slot++;
    }
    if (slot == SOUND_COUNT) {
        return RESULT_NO_SOUND_LEFT;
    }
    Sound* sound = &s_Sounds[slot];
    sound->id = id;
    sound->owner = this;
    sound->archive = archive;
    sound->entry = entry;
    sound->playerId = playerId;
    sound->priority = 64;
    sound->startOrder = ++s_StartCount;
    sound->mix = start != nullptr && (start->flags & START_FLAG_LISTENER) != 0 ? start->listener
                                                                             : pce::snd::GetFirstSubMix();
    sound->wave = WaveInfo();
    sound->known = sound->ready = sound->failed = false;
    sound->channels = 1;
    sound->stream = -1;
    sound->loaded = nullptr;
    sound->position = 0;
    sound->startOffset = 0;
    if (start != nullptr && (start->flags & START_FLAG_START_OFFSET) != 0 && start->offsetMilliseconds > 0) {
        sound->startOffset = start->offsetMilliseconds;
    }
    sound->volume = sound->track = sound->mute = sound->pause = sound->stop = Fader();
    sound->pitch = 1.0f;
    sound->pan = sound->span = sound->lowPass = 0.0f;
    sound->filterType = -1;
    sound->filterValue = 0.0f;
    sound->mixMode = 0;
    sound->mixParameter[0] = sound->mixParameter[1] = MixParameter();
    memset(&sound->busMix, 0, sizeof(sound->busMix));
    sound->busMixEnabled = false;
    sound->mainSend = 0.0f;
    memset(sound->send, 0, sizeof(sound->send));
    sound->paused = sound->frozen = sound->stopping = false;
    sound->hold = hold;
    sound->holdLeft = HOLD_FRAMES;
    sound->actor = nullptr;
    ClearAmbient(&sound->ambient);
    sound->voice.Reset();

    if (entry.kind == pce::snd::Kind_Stream) {
        std::string path;
        // A stream that the game has read into its own memory is read from its file again: nothing tells how long the
        // game keeps that memory.
        if (stream && start->streamPath != nullptr) {
            path = start->streamPath;
        } else if (!pce::snd::GetStreamPath(archive, entry, &path)) {
            return RESULT_NOT_FOUND;
        }
        sound->wave.loop = entry.streamLoop;
        sound->wave.loopStart = entry.streamLoopStart;
        sound->wave.frames = entry.streamLoopEnd;
        sound->startOffset = sound->startOffset * sound->wave.sampleRate / 1000;
        sound->position = sound->startOffset;
        pce::snd::StreamStart begin = {path.c_str(), entry.streamLoop, entry.streamLoopStart, entry.streamLoopEnd,
                                       sound->startOffset};
        pce::audio::MusicReplacement music;
        if (pce::audio::FindMusic(path, &music)) {
            begin.musicPath = music.path.c_str();
            begin.musicLoopStart = sound->wave.loopStart = music.loopStart;
            begin.musicLoopEnd = music.loopEnd;
            // Where the file ends is known only once it is open. Until then nothing tells the game that it began again.
            sound->wave.frames = music.loopEnd > 0 ? music.loopEnd : int64_t(1) << 40;
        }
        sound->stream = pce::snd::OpenStream(begin);
        if (sound->stream < 0) {
            return RESULT_NO_SOUND_LEFT;
        }
        sound->known = true;
    } else if (entry.kind == pce::snd::Kind_Wave) {
        pce::snd::WaveData wave;
        sound->other = pce::audio::FindSound(archive->GetItemLabel(id));
        if (pce::snd::FindLoadedWave(archive, data, entry, &wave)) {
            pce::snd::BeginWave(sound, wave);
        } else {
            pce::snd::RequestWave(slot, sound->generation);
        }
    } else {
        // The game's archive has no sequences.
        sound->ready = sound->failed = true;
    }
    sound->state = STATE_PREPARED;
    sound->handle = handle;
    handle->m_pSound = sound;
    // The game's way of handing a stream its user parameter.
    if (stream && entry.kind == pce::snd::Kind_Stream && start->userCallback != nullptr) {
        int32_t param = 0;
        start->userCallback(&param, start->userArgument);
    }
    return RESULT_SUCCESS;
}

// ---- 3D actors, listeners and managers ----

Sound3DActor::Sound3DActor(void* soundArchivePlayer, void* sound3DManager) : m_UserParam(0) {
    *State_(this) = {static_cast<SoundArchivePlayer*>(soundArchivePlayer),
                     static_cast<const Sound3DManager*>(sound3DManager), false};
    ResetPosition();
}
// Its sounds play on where they were.
Sound3DActor::~Sound3DActor() {
    SoundLock lock;
    for (Sound& sound : s_Sounds) {
        if (sound.actor == this) {
            sound.actor = nullptr;
        }
    }
}

int32_t Sound3DActor::detail_SetupSound(SoundHandle* handle, uint32_t id, bool hold, const char* addon,
                                        const StartInfo* startInfo) {
    SoundLock lock;
    // The game puts the sound's 3D parameters into the archive's hook for the length of this call.
    int32_t result = State_(this)->player->detail_SetupSound(handle, id, hold, addon, startInfo);
    Sound* sound = static_cast<Sound*>(handle->m_pSound);
    if (result == RESULT_SUCCESS && sound != nullptr) {
        sound->archive->ReadSound3DInfo(&sound->info3d, id);
        sound->actor = this;
        Update3d(sound);
    }
    return result;
}

void Sound3DActor::SetVelocity(const nn::util::Vector3fType& velocity) { m_Velocity = velocity; }

void Sound3DActor::SetPosition(const nn::util::Vector3fType& position) {
    if (State_(this)->placed) {
        float before[4], after[4], way[4] = {};
        memcpy(before, &m_Position, sizeof(before));
        memcpy(after, &position, sizeof(after));
        for (int i = 0; i < 3; i++) {
            way[i] = after[i] - before[i];
        }
        memcpy(&m_Velocity, way, sizeof(way));
    }
    m_Position = position;
    State_(this)->placed = true;
}

void Sound3DActor::ResetPosition() {
    memset(&m_Position, 0, sizeof(m_Position));
    memset(&m_Velocity, 0, sizeof(m_Velocity));
    State_(this)->placed = false;
}

Sound3DListener::Sound3DListener() {
    memset(pad_00, 0, sizeof(pad_00));
    memset(m_Position, 0, sizeof(m_Position));
    m_MaxVolumeDistance = 1.0f;
    m_InteriorSize = 1.0f;
    m_UnitDistance = 1.0f;
    m_MaxBiquadFilterValue = 0.0f;
    m_OutputTypeFlags = 1;
}

// The matrix is the view matrix (rows of axes, the translation in the last): the eye is taken back out of it.
void Sound3DListener::SetMatrix(const float matrix[4][4]) {
    static_assert(sizeof(pad_00) == sizeof(float[4][4]), "the matrix");
    memcpy(pad_00, matrix, sizeof(pad_00));
    for (int i = 0; i < 3; i++) {
        m_Position[i] = -(matrix[3][0] * matrix[i][0] + matrix[3][1] * matrix[i][1] + matrix[3][2] * matrix[i][2]);
    }
    m_Position[3] = 0.0f;
}
void Sound3DListener::SetInteriorSize(float size) { m_InteriorSize = size; }
void Sound3DListener::SetMaxVolumeDistance(float distance) { m_MaxVolumeDistance = distance; }
void Sound3DListener::SetUnitDistance(float distance) { m_UnitDistance = distance; }
void Sound3DListener::SetMaxBiquadFilterValue(float value) { m_MaxBiquadFilterValue = value; }

Sound3DManager::Sound3DManager()
    : m_MaxPriorityReduction(32), m_PanRange(1.0f), m_SonicVelocity(340.0f / 60.0f), m_BiquadFilterType(0) {
    memset(pad_00, 0, sizeof(pad_00));
}
size_t Sound3DManager::GetRequiredMemSize(const SoundArchive*) { return 0x100; }
bool Sound3DManager::Initialize(const SoundArchive*, void*, size_t) { return true; }
void Sound3DManager::Finalize() {}
void Sound3DManager::SetBiquadFilterType(int type) { m_BiquadFilterType = type; }
void Sound3DManager::SetEngine(Sound3DEngine* engine) {
    SoundLock lock;
    EngineOf(this) = engine;
}

// The rules are those of the game's own copy of this calculation (snd::Manager::UpdateSurround and
// snd::target::BaseNX::GetVolumeAt): full volume up to a distance, then a step down for each further unit; the pan is
// the sine of the direction, less within the interior.
void Sound3DCalculator::CalcVolumeAndPriority(float* volume, int32_t* priority, const Sound3DManager& manager,
                                              const Sound3DListener& listener, const Sound3DParam& actor,
                                              float distance) {
    const ActorParam& param = static_cast<const ActorParam&>(actor);
    float v = 1.0f;
    float over = distance - listener.m_MaxVolumeDistance;
    if (over > 0.0f && listener.m_UnitDistance > 0.0f) {
        float units = over / listener.m_UnitDistance;
        v = param.decayCurve == 1 ? powf(param.decayRatio, units) : 1.0f - (1.0f - param.decayRatio) * units;
    }
    *volume = v < 0.01f ? 0.0f : v;
    *priority = -static_cast<int32_t>((1.0f - *volume) * manager.m_MaxPriorityReduction);
}
void Sound3DCalculator::CalcPan(float* pan, float* span, const Sound3DManager& manager, const Sound3DListener& listener,
                                const Sound3DParam& actor, const CalcPanParam&) {
    const float(*m)[4] = reinterpret_cast<const float(*)[4]>(listener.pad_00);
    // Into the listener's view: x to the right, z to the back.
    float x = 0, z = 0;
    for (int i = 0; i < 3; i++) {
        x += (actor.position[i] - listener.m_Position[i]) * m[i][0];
        z += (actor.position[i] - listener.m_Position[i]) * m[i][2];
    }
    float distance = sqrtf(x * x + z * z);
    float scale = distance > listener.m_InteriorSize ? distance : listener.m_InteriorSize;
    if (!(scale > 0.0f)) {
        scale = 1.0f;
    }
    *pan = x / scale * manager.m_PanRange;
    // Behind the listener towards the rear speakers, in front only the front ones.
    *span = z > 0.0f ? z / scale * 2.0f : 0.0f;
}
void Sound3DCalculator::CalcPitch(float* pitch, const Sound3DManager& manager, const Sound3DListener&,
                                  const Sound3DParam& actor, const float (&actorToListener)[4], float distance) {
    const ActorParam& param = static_cast<const ActorParam&>(actor);
    *pitch = 1.0f;
    if (distance > 0.0f && manager.m_SonicVelocity > 0.0f && param.dopplerFactor != 0) {
        // The speed away from the listener; velocities are ways per frame.
        float away = (actor.velocity[0] * actorToListener[0] + actor.velocity[1] * actorToListener[1] +
                      actor.velocity[2] * actorToListener[2]) / distance * (param.dopplerFactor / 32.0f);
        *pitch = Clamp(manager.m_SonicVelocity / (manager.m_SonicVelocity + Clamp(away, -0.5f * manager.m_SonicVelocity,
                                                                                manager.m_SonicVelocity)),
                       0.5f, 2.0f);
    }
}
void Sound3DCalculator::CalcBiquadFilterValue(float* value, const Sound3DManager&, const Sound3DListener& listener,
                                              const Sound3DParam& actor, float distance) {
    // Along with the volume.
    const ActorParam& param = static_cast<const ActorParam&>(actor);
    float over = distance - listener.m_MaxVolumeDistance;
    float left = over > 0.0f && listener.m_UnitDistance > 0.0f ? powf(param.decayRatio, over / listener.m_UnitDistance) : 1.0f;
    *value = (1.0f - left) * listener.m_MaxBiquadFilterValue;
}

Sound3DEngine::Sound3DEngine() : m_CalcPanParam() {}

void Sound3DEngine::UpdateAmbientParam(const Sound3DManager* manager, const Sound3DParam* actor, uint32_t soundId,
                                       int32_t /*voiceOutCount*/, SoundAmbientParam* out) {
    UpdateAmbientParam(out, manager, actor, soundId, 0x3f);
}

int32_t Sound3DEngine::GetAmbientPriority(const Sound3DManager* manager, const Sound3DParam* actor,
                                          uint32_t soundId) {
    SoundAmbientParam out = {};
    UpdateAmbientParam(&out, manager, actor, soundId, SOUND3D_UPDATE_PRIORITY);
    return out.priority;
}

void Sound3DEngine::UpdateAmbientParam(SoundAmbientParam* out, const Sound3DManager*, const Sound3DParam*, uint32_t,
                                       uint32_t updateFlags) {
    if (updateFlags & SOUND3D_UPDATE_VOLUME) out->volume = 1.0f;
    if (updateFlags & SOUND3D_UPDATE_PRIORITY) out->priority = 0;
    if (updateFlags & SOUND3D_UPDATE_PAN) out->pan = 0.0f;
    if (updateFlags & SOUND3D_UPDATE_SPAN) out->span = 0.0f;
    if (updateFlags & SOUND3D_UPDATE_PITCH) out->pitch = 1.0f;
    if (updateFlags & SOUND3D_UPDATE_FILTER) out->biquadFilterValue = 0.0f;
}

ProfileReader::ProfileReader() : m_Link(), m_RecordIndex(0), m_ReadIndex(0) {}

// ---- SoundSystem: its start, its thread and its end (the effect lists are in atk_effects.cpp). ----

SoundSystem::SoundSystemParam::SoundSystemParam() {
    memset(this, 0, sizeof(*this));
    soundThreadPriority = 4;
    taskThreadPriority = 16;
    rendererSampleRate = 48000;
    voiceCountMax = 96;
    soundThreadCommandQueueCount = 256;
    taskThreadCommandQueueCount = 32;
    enableSoundThread = true;
}

size_t SoundSystem::GetRequiredMemSize(const SoundSystemParam&) { return 0x1000; }

bool SoundSystem::Initialize(const SoundSystemParam& param, const InitializeBufferSet&) {
    Finalize();
    snd::target::AudioSystem::GetInstance();  // made here, not on the new thread
    pce::snd::StartReaders(s_Thread.output != nullptr);
    s_ClockTime = pce::os::MonotonicNanoseconds();
    s_Thread.exit = false;
    if (nn::os::CreateThread(&s_Thread.thread, RunSoundThread, nullptr, s_ThreadStack, sizeof(s_ThreadStack),
                             param.soundThreadPriority)
            .IsFailure()) {
        return false;
    }
    nn::os::SetThreadName(&s_Thread.thread, "SoundThread");
    s_Thread.running = true;
    nn::os::StartThread(&s_Thread.thread);
    return true;
}

void SoundSystem::Finalize() {
    if (!s_Thread.running) {
        return;
    }
    s_Thread.exit = true;
    nn::os::WaitThread(&s_Thread.thread);
    nn::os::DestroyThread(&s_Thread.thread);
    s_Thread.running = false;
    s_Thread.callback = nullptr;
    SoundLock lock;
    for (Sound& sound : s_Sounds) {
        Free(&sound);
    }
    pce::snd::StopReaders();
}

void SoundSystem::SetSoundFrameUserCallback(SoundFrameUserCallback callback, uintptr_t arg) {
    SoundLock lock;
    s_Thread.callback = callback;
    s_Thread.argument = arg;
}

void SoundSystem::ExecuteRendering() {}
// No player heap is used, so no load into one can fail.
void SoundSystem::SetPlayerHeapLoadFailedCallback(PlayerHeapLoadFailedCallback) {}
// The game does not ask for this sink (its own audio output is switched off).
size_t SoundSystem::ReadCircularBufferSink(void*, size_t) { return 0; }
size_t SoundSystem::GetCircularBufferSinkBufferSize() { return 0x4000; }
void SoundSystem::StopCircularBufferSink() {}

}  // namespace atk
}  // namespace nn

namespace pce {
namespace audio {
void SetOutput(Output* output) { s_Thread.output = output; }
void SetExtraSound(void (*add)(float* samples, int frames)) { s_ExtraSounds[0] = add; }
void AddExtraSound(void (*add)(float* samples, int frames)) {
    for (int i = 1; i < EXTRA_SOUNDS_MAX; i++) {
        void (*none)(float*, int) = nullptr;
        if (s_ExtraSounds[i] == add || s_ExtraSounds[i].compare_exchange_strong(none, add)) {
            return;
        }
    }
}
void SetListener(void (*listener)(const float* samples)) { s_Listener = listener; }

void SetRecorder(void (*recorder)(const float* samples)) { s_Recorder = recorder; }

bool GetHeard(const nn::atk::SoundHandle& handle, float* volume, float* pan) {
    pce::snd::SoundLock lock;
    const Sound* const sound = static_cast<const Sound*>(handle.m_pSound);
    if (sound == nullptr) {
        return false;
    }
    *volume = sound->volume.value * sound->stop.value * sound->pause.value * sound->ambient.volume;
    *pan = Clamp(sound->pan + sound->ambient.pan, -1.0f, 1.0f);
    return true;
}
void SetPaused(bool isPaused) { s_IsPaused = isPaused; }

void SetFilmed(bool isFilmed) { s_IsFilmed = isFilmed; }

void MixBlocks(int count) {
    static float s_Block[BLOCK_FRAMES * CHANNELS];
    if (!s_IsFilmed || !s_Thread.running || s_Thread.output == nullptr) {
        return;
    }
    for (int i = 0; i < count; i++) {
        {
            pce::snd::SoundLock lock;
            WaitForFiles();  // (the game may go by faster than real time)
            Step(s_Block);
        }
        for (const auto& extra : s_ExtraSounds) {
            if (void (*add)(float*, int) = extra.load()) {
                add(s_Block, BLOCK_FRAMES);
            }
        }
        if (void (*listener)(const float*) = s_Listener.load()) {
            listener(s_Block);
        }
    }
}
}  // namespace audio
}  // namespace pce
