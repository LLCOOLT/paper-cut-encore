// nn::audio. The audio outputs (the movies' sound) are added to the final mix. The effects that work on the game's own
// samples are those of effect_dsp.cpp. The renderer's voices only take the time their buffers would: the game has a
// class for them (snd::target::SoundVoiceNX) but never asks for one.

#include <math.h>
#include <stdint.h>
#include <string.h>

#include <mutex>

#include "effect_dsp.h"
#include "mixer.h"
#include "nn/audio/audio_AudioOut.h"
#include "nn/audio/audio_Compressor.h"
#include "nn/audio/audio_Device.h"
#include "nn/audio/audio_Effect.h"
#include "nn/audio/audio_Voice.h"
#include "os/internal.h"
#include "pce/system.h"

extern "C" [[noreturn]] void pce_missing(const char* what);

namespace {

const int OUT_COUNT = 8;
const int OUT_BUFFER_COUNT = 32;
const int VOICE_COUNT = 128;
const int WAVE_COUNT = 4;
const uint32_t DEFAULT_RATE = 48000;

double Now() { return pce::os::MonotonicNanoseconds() * 1e-9; }

std::mutex s_Mutex;

// What the game's 0x28 bytes of an AudioOutBuffer hold.
struct BufferInfo {
    void* data;
    size_t bufferSize;
    size_t dataSize;
};
BufferInfo* Info(const nn::audio::AudioOutBuffer* buffer) {
    return reinterpret_cast<BufferInfo*>(const_cast<uint8_t*>(buffer->storage));
}

struct Out {
    bool used, started;
    uint32_t rate, channels;
    nn::os::SystemEventType* event;
    // A ring of appended buffers; `done` of the oldest have finished playing.
    nn::audio::AudioOutBuffer* queue[OUT_BUFFER_COUNT];
    int first, count, done;
    double position;  // frames into the oldest unfinished one
    double last;      // when it was last looked at
    float volume;
    float before[2];  // the frame before `position`
};
Out s_Outs[OUT_COUNT];

int* Index(nn::audio::AudioOut* audioOut) { return reinterpret_cast<int*>(audioOut->reserved_120); }

Out* Get(const nn::audio::AudioOut* audioOut) {
    int index = *Index(const_cast<nn::audio::AudioOut*>(audioOut));
    return index >= 1 && index <= OUT_COUNT && s_Outs[index - 1].used ? &s_Outs[index - 1] : nullptr;
}

int64_t Frames(const Out* out, const nn::audio::AudioOutBuffer* buffer) {
    return Info(buffer)->dataSize / (2 * out->channels);
}

nn::audio::AudioOutBuffer* Playing(const Out* out) {
    return out->done < out->count ? out->queue[(out->first + out->done) % OUT_BUFFER_COUNT] : nullptr;
}

// Goes on to the next buffer once one is over.
void Finish(Out* out) {
    while (Playing(out) != nullptr && out->position >= Frames(out, Playing(out))) {
        out->position -= Frames(out, Playing(out));
        out->done++;
        if (out->event != nullptr) {
            pce::SignalSystemEvent(out->event);
        }
    }
    if (Playing(out) == nullptr) {
        out->position = 0;
    }
}

// When the sound thread last mixed. While it does not run, the outputs go by the clock.
double s_Mixed = -1.0;

void Run(Out* out) {
    double now = Now();
    if (out->started && now - s_Mixed > 0.25) {
        out->position += Playing(out) != nullptr ? (now - out->last) * out->rate : 0;
        Finish(out);
    }
    out->last = now;
}

nn::Result Open(nn::audio::AudioOut* audioOut, nn::os::SystemEventType* event,
                const nn::audio::AudioOutParameter& parameter) {
    std::lock_guard<std::mutex> lock(s_Mutex);
    for (int i = 0; i < OUT_COUNT; i++) {
        if (!s_Outs[i].used) {
            s_Outs[i] = {};
            s_Outs[i].used = true;
            s_Outs[i].rate = parameter.sampleRate != 0 ? parameter.sampleRate : DEFAULT_RATE;
            s_Outs[i].channels = parameter.channelCount != 0 ? parameter.channelCount : 2;
            s_Outs[i].event = event;
            s_Outs[i].volume = 1.0f;
            *Index(audioOut) = i + 1;
            return nn::Result();
        }
    }
    pce_missing("nn::audio: more audio outputs open than the game ever opens");
}

struct Wave {
    const nn::audio::WaveBuffer* buffer;
    double frames;
    bool loop;
};

struct Voice {
    bool used;
    int rate;
    float pitch;
    nn::audio::VoiceType::PlayState state;
    Wave waves[WAVE_COUNT];
    int first, count, done;
    double position;  // frames into the first unfinished buffer
    double played;
    double last;
};
Voice s_Voices[VOICE_COUNT];

Voice* Get(const nn::audio::VoiceType* voice) {
    int index;
    memcpy(&index, voice->storage, sizeof(index));
    return index >= 1 && index <= VOICE_COUNT && s_Voices[index - 1].used ? &s_Voices[index - 1] : nullptr;
}

void Run(Voice* v) {
    double now = Now();
    double frames = (now - v->last) * v->rate * v->pitch;
    v->last = now;
    if (v->state != nn::audio::VoiceType::PlayState_Play) {
        return;
    }
    while (frames > 0 && v->done < v->count) {
        const Wave& wave = v->waves[(v->first + v->done) % WAVE_COUNT];
        double left = wave.frames - v->position;
        if (wave.loop) {
            v->played += frames;
            return;
        }
        if (frames < left) {
            v->position += frames;
            v->played += frames;
            return;
        }
        frames -= left;
        v->played += left;
        v->position = 0;
        v->done++;
    }
}

size_t WorkSize(int channelCount) { return 0x1000u * (channelCount > 0 ? channelCount : 1); }

}  // namespace

namespace pce {
namespace snd {

void MixAudioOutputs(float* interleaved) {
    std::lock_guard<std::mutex> lock(s_Mutex);
    s_Mixed = Now();
    for (Out& out : s_Outs) {
        if (!out.used || !out.started) {
            continue;
        }
        double step = static_cast<double>(out.rate) / pce::audio::SAMPLE_RATE;
        for (int i = 0; i < BLOCK; i++) {
            const nn::audio::AudioOutBuffer* buffer = Playing(&out);
            if (buffer == nullptr) {
                break;
            }
            const int16_t* samples = static_cast<const int16_t*>(Info(buffer)->data);
            int64_t at = static_cast<int64_t>(out.position);
            float part = static_cast<float>(out.position - at);
            // The first two channels; the game's movies have no more. Between two frames when the rate is another.
            for (int c = 0; c < 2; c++) {
                int from = c < static_cast<int>(out.channels) ? c : 0;
                float now = samples[at * out.channels + from] / 32768.0f;
                float before = at > 0 ? samples[(at - 1) * out.channels + from] / 32768.0f : out.before[c];
                interleaved[i * CHANNELS + c] += (step == 1.0 ? now : before + (now - before) * part) * out.volume;
            }
            int64_t frames = Frames(&out, buffer);
            for (int c = 0; c < 2 && frames > 0; c++) {
                int from = c < static_cast<int>(out.channels) ? c : 0;
                out.before[c] = out.position + step >= frames ? samples[(frames - 1) * out.channels + from] / 32768.0f
                                                              : out.before[c];
            }
            out.position += step;
            Finish(&out);
        }
    }
}

Compressor s_Compressors[64];

Compressor* Get(const nn::audio::CompressorType* type) {
    int index;
    memcpy(&index, type->storage, sizeof(index));
    return index >= 1 && index <= 64 && s_Compressors[index - 1].used ? &s_Compressors[index - 1] : nullptr;
}

void RunCompressor(const nn::audio::CompressorType* type, float (*samples)[BLOCK]) {
    Compressor* compressor = Get(type);
    if (compressor != nullptr && compressor->enabled) {
        compressor->Run(samples);
    }
}

}  // namespace snd
}  // namespace pce

namespace nn {
namespace audio {

// ---- audio output ----

void InitializeAudioOutParameter(AudioOutParameter* parameter) { *parameter = {DEFAULT_RATE, 2, 0}; }

Result OpenDefaultAudioOut(AudioOut* audioOut, os::SystemEvent* event, const AudioOutParameter& parameter) {
    pce::CreateSystemEvent(event->GetBase(), true);
    event->m_IsInitialized = true;
    return Open(audioOut, event->GetBase(), parameter);
}
Result OpenDefaultAudioOut(AudioOut* audioOut, const AudioOutParameter& parameter) {
    return Open(audioOut, nullptr, parameter);
}

void CloseAudioOut(AudioOut* audioOut) {
    std::lock_guard<std::mutex> lock(s_Mutex);
    if (Out* out = Get(audioOut)) {
        out->used = false;
    }
    *Index(audioOut) = 0;
}

Result StartAudioOut(AudioOut* audioOut) {
    std::lock_guard<std::mutex> lock(s_Mutex);
    Out* out = Get(audioOut);
    if (out != nullptr && !out->started) {
        out->started = true;
        out->last = Now();
    }
    return Result();
}

void StopAudioOut(AudioOut* audioOut) {
    std::lock_guard<std::mutex> lock(s_Mutex);
    if (Out* out = Get(audioOut)) {
        out->started = false;
        out->done = out->count;  // everything comes back
    }
}

bool AppendAudioOutBuffer(AudioOut* audioOut, AudioOutBuffer* buffer) {
    std::lock_guard<std::mutex> lock(s_Mutex);
    Out* out = Get(audioOut);
    if (out == nullptr || out->count == OUT_BUFFER_COUNT) {
        return false;
    }
    Run(out);
    out->queue[(out->first + out->count) % OUT_BUFFER_COUNT] = buffer;
    out->count++;
    return true;
}

AudioOutBuffer* GetReleasedAudioOutBuffer(AudioOut* audioOut) {
    std::lock_guard<std::mutex> lock(s_Mutex);
    Out* out = Get(audioOut);
    if (out == nullptr) {
        return nullptr;
    }
    Run(out);
    if (out->done == 0) {
        return nullptr;
    }
    AudioOutBuffer* buffer = out->queue[out->first];
    out->first = (out->first + 1) % OUT_BUFFER_COUNT;
    out->count--;
    out->done--;
    return buffer;
}

int GetAudioOutBufferCount(const AudioOut* audioOut) {
    std::lock_guard<std::mutex> lock(s_Mutex);
    Out* out = Get(audioOut);
    if (out == nullptr) {
        return 0;
    }
    Run(out);
    return out->count - out->done;
}

void SetAudioOutBufferInfo(AudioOutBuffer* buffer, void* data, size_t bufferSize, size_t dataSize) {
    static_assert(sizeof(BufferInfo) <= sizeof(AudioOutBuffer), "BufferInfo fits");
    *Info(buffer) = {data, bufferSize, dataSize};
}
void* GetAudioOutBufferDataPointer(const AudioOutBuffer* buffer) { return Info(buffer)->data; }
size_t GetAudioOutBufferBufferSize(const AudioOutBuffer* buffer) { return Info(buffer)->bufferSize; }
size_t GetAudioOutBufferDataSize(const AudioOutBuffer* buffer) { return Info(buffer)->dataSize; }
int GetAudioOutChannelCount(const AudioOut* audioOut) { return Get(audioOut) ? Get(audioOut)->channels : 2; }
int GetAudioOutSampleRate(const AudioOut* audioOut) { return Get(audioOut) ? Get(audioOut)->rate : DEFAULT_RATE; }
SampleFormat GetAudioOutSampleFormat(const AudioOut*) { return SampleFormat_PcmInt16; }
void SetAudioOutVolume(AudioOut* audioOut, float volume) {
    std::lock_guard<std::mutex> lock(s_Mutex);
    if (Out* out = Get(audioOut)) {
        out->volume = volume;
    }
}
size_t GetSampleByteSize(SampleFormat format) { return format == SampleFormat_PcmInt16 ? 2 : 1; }

// ---- resampler: straight lines between the samples ----

struct ResamplerState {
    int inputRate, outputRate, channels;
    int16_t before[2];  // the last input frame
};
static_assert(sizeof(ResamplerState) <= sizeof(ResamplerType), "ResamplerState fits");
static ResamplerState* StateOf(const ResamplerType* resampler) {
    return reinterpret_cast<ResamplerState*>(const_cast<uint8_t*>(resampler->storage));
}

size_t GetRequiredBufferSizeForResampler(int channelCount) { return WorkSize(channelCount); }

Result InitializeResampler(ResamplerType* resampler, void*, size_t, int inputSampleRate, int outputSampleRate,
                           int channelCount) {
    *StateOf(resampler) = {inputSampleRate, outputSampleRate, channelCount, {}};
    return Result();
}

int GetResamplerOutputSampleCount(const ResamplerType* resampler, int inputSampleCount) {
    const ResamplerState* state = StateOf(resampler);
    return state->inputRate > 0
               ? static_cast<int>(static_cast<int64_t>(inputSampleCount) * state->outputRate / state->inputRate)
               : 0;
}

Result ProcessResamplerBuffer(ResamplerType* resampler, int* outputSampleCount, int16_t* output, size_t outputSize,
                              const int16_t* input, int inputSampleCount) {
    ResamplerState* state = StateOf(resampler);
    int channels = state->channels > 0 ? state->channels : 1;
    int64_t count = GetResamplerOutputSampleCount(resampler, inputSampleCount);
    int64_t room = outputSize / (sizeof(int16_t) * channels);
    count = count < room ? count : room;
    for (int64_t i = 0; i < count; i++) {
        double at = static_cast<double>(i + 1) * inputSampleCount / count - 1;
        int64_t to = static_cast<int64_t>(ceil(at));
        to = to < inputSampleCount ? to : inputSampleCount - 1;
        double part = at - (to - 1);
        for (int c = 0; c < channels; c++) {
            double before = to > 0 ? input[(to - 1) * channels + c] : c < 2 ? state->before[c] : 0;
            output[i * channels + c] = static_cast<int16_t>(lrint(before + (input[to * channels + c] - before) * part));
        }
    }
    for (int c = 0; c < channels && c < 2 && inputSampleCount > 0; c++) {
        state->before[c] = input[(inputSampleCount - 1) * channels + c];
    }
    *outputSampleCount = static_cast<int>(count);
    return Result();
}

// ---- memory pools: attached and detached at once ----

bool AcquireMemoryPool(AudioRendererConfig*, MemoryPoolType* pool, void*, size_t) {
    pool->_pMemoryPoolInfo = nullptr;
    return true;
}
void ReleaseMemoryPool(AudioRendererConfig*, MemoryPoolType* pool) { pool->_pMemoryPoolInfo = nullptr; }
bool RequestAttachMemoryPool(MemoryPoolType* pool) {
    pool->_pMemoryPoolInfo = pool;
    return true;
}
bool RequestDetachMemoryPool(MemoryPoolType* pool) {
    pool->_pMemoryPoolInfo = nullptr;
    return true;
}
bool IsMemoryPoolAttached(const MemoryPoolType* pool) { return pool->_pMemoryPoolInfo != nullptr; }
int GetReleasedMemoryPoolCount(const AudioRendererConfig*) { return 0; }

// ---- devices: a television that is never unplugged ----

int ListAudioDeviceName(AudioDeviceName* names, int count) {
    if (count < 1) {
        return 0;
    }
    GetActiveAudioDeviceName(&names[0]);
    return 1;
}
void GetActiveAudioDeviceName(AudioDeviceName* name) {
    memset(name, 0, sizeof(*name));
    strcpy(name->name, "AudioTvOutput");
}
void SetAudioDeviceOutputVolume(const AudioDeviceName*, float) {}
void AcquireAudioDeviceNotificationForOutput(os::SystemEvent* event) {
    pce::CreateSystemEvent(event->GetBase(), true);
    event->m_IsInitialized = true;
}

// ---- voices ----

bool AcquireVoiceSlot(AudioRendererConfig*, VoiceType* voice, s32 sampleRate, s32, SampleFormat, s32, const void*,
                      u64) {
    std::lock_guard<std::mutex> lock(s_Mutex);
    int index = 0;
    for (int i = 0; i < VOICE_COUNT; i++) {
        if (!s_Voices[i].used) {
            s_Voices[i] = {};
            s_Voices[i].used = true;
            s_Voices[i].rate = sampleRate > 0 ? sampleRate : DEFAULT_RATE;
            s_Voices[i].pitch = 1.0f;
            s_Voices[i].state = VoiceType::PlayState_Play;
            s_Voices[i].last = Now();
            index = i + 1;
            break;
        }
    }
    memset(voice->storage, 0, sizeof(voice->storage));
    memcpy(voice->storage, &index, sizeof(index));
    return index != 0;
}

void ReleaseVoiceSlot(AudioRendererConfig*, VoiceType* voice) {
    std::lock_guard<std::mutex> lock(s_Mutex);
    if (Voice* v = Get(voice)) {
        v->used = false;
    }
    memset(voice->storage, 0, sizeof(voice->storage));
}

bool IsVoiceValid(const VoiceType* voice) {
    std::lock_guard<std::mutex> lock(s_Mutex);
    return Get(voice) != nullptr;
}
void SetVoiceDestination(AudioRendererConfig*, VoiceType*, SubMixType*) {}
void SetVoicePriority(VoiceType*, s32) {}
void SetVoiceVolume(VoiceType*, f32) {}
void SetVoiceMixVolume(VoiceType*, SubMixType*, f32, s32, s32) {}

void SetVoicePitch(VoiceType* voice, f32 pitch) {
    std::lock_guard<std::mutex> lock(s_Mutex);
    if (Voice* v = Get(voice)) {
        Run(v);
        v->pitch = pitch > 0 ? pitch : 0;
    }
}

bool AppendWaveBuffer(VoiceType* voice, const WaveBuffer* waveBuffer) {
    std::lock_guard<std::mutex> lock(s_Mutex);
    Voice* v = Get(voice);
    if (v == nullptr || v->count == WAVE_COUNT) {
        return false;
    }
    Run(v);
    int frames = waveBuffer->endSampleOffset - waveBuffer->startSampleOffset;
    v->waves[(v->first + v->count) % WAVE_COUNT] = {waveBuffer, frames > 0 ? static_cast<double>(frames) : 0,
                                                   waveBuffer->loop && frames > 0};
    v->count++;
    return true;
}

const WaveBuffer* GetReleasedWaveBuffer(VoiceType* voice) {
    std::lock_guard<std::mutex> lock(s_Mutex);
    Voice* v = Get(voice);
    if (v == nullptr) {
        return nullptr;
    }
    Run(v);
    if (v->done == 0) {
        return nullptr;
    }
    const WaveBuffer* buffer = v->waves[v->first].buffer;
    v->first = (v->first + 1) % WAVE_COUNT;
    v->count--;
    v->done--;
    return buffer;
}

s32 GetWaveBufferCount(const VoiceType* voice) {
    std::lock_guard<std::mutex> lock(s_Mutex);
    Voice* v = Get(voice);
    if (v == nullptr) {
        return 0;
    }
    Run(v);
    return v->count;
}

u64 GetVoicePlayedSampleCount(const VoiceType* voice) {
    std::lock_guard<std::mutex> lock(s_Mutex);
    Voice* v = Get(voice);
    if (v == nullptr) {
        return 0;
    }
    Run(v);
    return static_cast<u64>(v->played);
}

void SetVoicePlayState(VoiceType* voice, VoiceType::PlayState state) {
    std::lock_guard<std::mutex> lock(s_Mutex);
    if (Voice* v = Get(voice)) {
        Run(v);
        v->state = state;
    }
}

VoiceType::PlayState GetVoicePlayState(const VoiceType* voice) {
    std::lock_guard<std::mutex> lock(s_Mutex);
    Voice* v = Get(voice);
    return v != nullptr ? v->state : VoiceType::PlayState_Stop;
}

// ---- compressor ----

using pce::snd::Compressor;
using pce::snd::SpeedOf;

static int Add(CompressorType* type, int channels) {
    int index = 0;
    for (int i = 0; i < 64; i++) {
        if (!pce::snd::s_Compressors[i].used) {
            // Until the game sets them: a ratio of 1 changes nothing.
            pce::snd::s_Compressors[i] = {true, false, channels, 0.0f, 1.0f, 0.0f, 1.0f, 0.001f, 0.0f};
            index = i + 1;
            break;
        }
    }
    memset(type->storage, 0, sizeof(type->storage));
    memcpy(type->storage, &index, sizeof(index));
    return index != 0 ? 0 : 1;
}
static void Remove(CompressorType* type) {
    if (Compressor* compressor = pce::snd::Get(type)) {
        compressor->used = false;
    }
    memset(type->storage, 0, sizeof(type->storage));
}

int AddCompressor(AudioRendererConfig*, CompressorType* type, FinalMixType*, int channels) { return Add(type, channels); }
int AddCompressor(AudioRendererConfig*, CompressorType* type, SubMixType*, int channels) { return Add(type, channels); }
void RemoveCompressor(AudioRendererConfig*, CompressorType* type, FinalMixType*) { Remove(type); }
void RemoveCompressor(AudioRendererConfig*, CompressorType* type, SubMixType*) { Remove(type); }
bool IsCompressorRemovable(const CompressorType*) { return true; }
void SetCompressorInputOutput(CompressorType*, const int8_t*, const int8_t*, int) {}
void SetCompressorMakeupGainEnabled(CompressorType*, bool) {}  // the game always passes "off"

#define COMPRESSOR_SETTER(NAME, TYPE, FIELD, VALUE)         \
    void NAME(CompressorType* type, TYPE value) {           \
        if (Compressor* compressor = pce::snd::Get(type)) { \
            compressor->FIELD = VALUE;                      \
        }                                                   \
    }
COMPRESSOR_SETTER(SetCompressorAttackTime, TimeSpan, attack, SpeedOf(value))
COMPRESSOR_SETTER(SetCompressorReleaseTime, TimeSpan, release, SpeedOf(value))
COMPRESSOR_SETTER(SetCompressorThreshold, float, threshold, value)
COMPRESSOR_SETTER(SetCompressorRatio, float, ratio, value >= 1.0f ? value : 1.0f)
COMPRESSOR_SETTER(SetCompressorOutGain, float, outGain, value)
COMPRESSOR_SETTER(SetCompressorEnabled, bool, enabled, value)
#undef COMPRESSOR_SETTER

// ---- CPU effects ----

// What the 0x10 bytes of each effect's type hold: the effect, in the memory the game gave, and its channels.
template <class T>
struct AuxState {
    T* effect;
    int channels;
};
template <class T, class U>
static AuxState<T>* Aux(U* type) {
    static_assert(sizeof(AuxState<T>) <= sizeof(U), "AuxState fits");
    return reinterpret_cast<AuxState<T>*>(type->storage);
}

template <class T>
static void Process(AuxState<T>* state, int32_t* output, const int32_t* input, uint32_t frames) {
    using pce::snd::BLOCK;
    int channels = state->channels;
    if (output != input) {
        memmove(output, input, frames * channels * sizeof(int32_t));
    }
    if (state->effect == nullptr) {
        return;
    }
    // The channels lie one after the other.
    float samples[pce::snd::EFFECT_CHANNELS][BLOCK];
    for (uint32_t at = 0; at + BLOCK <= frames; at += BLOCK) {
        for (int c = 0; c < channels; c++) {
            for (int i = 0; i < BLOCK; i++) {
                samples[c][i] = output[c * frames + at + i] * (1.0f / 32768);
            }
        }
        state->effect->Run(samples);
        for (int c = 0; c < channels; c++) {
            for (int i = 0; i < BLOCK; i++) {
                float x = samples[c][i] * 32768.0f;
                output[c * frames + at + i] = fabsf(x) < 1e9f ? static_cast<int32_t>(lrintf(x)) : 0;
            }
        }
    }
}

static int CheckChannels(int channels) {
    return channels < 1 ? 1 : channels > pce::snd::EFFECT_CHANNELS ? pce::snd::EFFECT_CHANNELS : channels;
}

void ProcessAuxReverb(AuxReverbType* reverb, int32_t* output, const int32_t* input, uint32_t frames) {
    Process(Aux<pce::snd::Reverb>(reverb), output, input, frames);
}
size_t GetRequiredBufferSizeForAuxReverb(int, int) { return sizeof(pce::snd::Reverb); }
void InitializeAuxReverb(AuxReverbType* reverb, void* buffer, size_t size, int, int channels) {
    auto* effect = size >= sizeof(pce::snd::Reverb) ? static_cast<pce::snd::Reverb*>(buffer) : nullptr;
    *Aux<pce::snd::Reverb>(reverb) = {effect, CheckChannels(channels)};
    if (effect != nullptr) {
        effect->Start(CheckChannels(channels), pce::snd::ReverbSettings());
    }
}
void SetAuxReverbInputOutput(AuxReverbType*, const int8_t*, const int8_t*, int) {}
void SetAuxReverbParameters(AuxReverbType* reverb, const ReverbParameterSet* parameters) {
    if (pce::snd::Reverb* effect = Aux<pce::snd::Reverb>(reverb)->effect) {
        effect->Set(pce::snd::MakeSettings(*parameters));
    }
}

void ProcessAuxI3dl2Reverb(AuxI3dl2ReverbType* reverb, int32_t* output, const int32_t* input, uint32_t frames) {
    Process(Aux<pce::snd::Reverb>(reverb), output, input, frames);
}
size_t GetRequiredBufferSizeForAuxI3dl2Reverb(int, int) { return sizeof(pce::snd::Reverb); }
void InitializeAuxI3dl2Reverb(AuxI3dl2ReverbType* reverb, void* buffer, size_t size, int, int channels) {
    auto* effect = size >= sizeof(pce::snd::Reverb) ? static_cast<pce::snd::Reverb*>(buffer) : nullptr;
    *Aux<pce::snd::Reverb>(reverb) = {effect, CheckChannels(channels)};
    if (effect != nullptr) {
        effect->Start(CheckChannels(channels), pce::snd::ReverbSettings());
    }
}
void SetAuxI3dl2ReverbInputOutput(AuxI3dl2ReverbType*, const int8_t*, const int8_t*, int) {}
void SetAuxI3dl2ReverbParameters(AuxI3dl2ReverbType* reverb, const I3dl2ReverbParameterSet* parameters) {
    if (pce::snd::Reverb* effect = Aux<pce::snd::Reverb>(reverb)->effect) {
        effect->Set(pce::snd::MakeSettings(*parameters));
    }
}
// Every preset is the I3DL2 standard's "generic" room (gains in millibels, times in seconds).
void LoadI3dl2ReverbPreset(I3dl2ReverbParameterSet* parameters, I3dl2ReverbType::Preset) {
    *parameters = {-1000.0f, -100.0f, 1.49f, 0.83f, -2602.0f, 0.007f, 200.0f, 0.011f, 100.0f, 100.0f, 5000.0f, 0.0f};
}

void ProcessAuxDelay(AuxDelayType* delay, int32_t* output, const int32_t* input, uint32_t frames) {
    Process(Aux<pce::snd::Delay>(delay), output, input, frames);
}
size_t GetRequiredBufferSizeForAuxDelay(TimeSpan longest, int, int channels) {
    return pce::snd::Delay::Size(longest, channels);
}
void InitializeAuxDelay(AuxDelayType* delay, void* buffer, size_t size, TimeSpan longest, int, int channels) {
    auto* effect = size >= pce::snd::Delay::Size(longest, channels) ? static_cast<pce::snd::Delay*>(buffer) : nullptr;
    *Aux<pce::snd::Delay>(delay) = {effect, CheckChannels(channels)};
    if (effect != nullptr) {
        effect->Start(pce::snd::Delay::Size(longest, channels), CheckChannels(channels), {longest});
    }
}
void SetAuxDelayInputOutput(AuxDelayType*, const int8_t*, const int8_t*, int) {}
void SetAuxDelayParameters(AuxDelayType* delay, const DelayParameterSet* parameters) {
    if (pce::snd::Delay* effect = Aux<pce::snd::Delay>(delay)->effect) {
        effect->Set(*parameters);
    }
}

template <class U>
static void StartLimiter(U* limiter, void* buffer, size_t size, TimeSpan longest, int channels) {
    size_t needed = pce::snd::Limiter::Size(longest, channels);
    auto* effect = size >= needed ? static_cast<pce::snd::Limiter*>(buffer) : nullptr;
    *Aux<pce::snd::Limiter>(limiter) = {effect, CheckChannels(channels)};
    if (effect != nullptr) {
        effect->Start(needed, CheckChannels(channels), pce::snd::LimiterSettings());
    }
}

void ProcessAuxLimiter(AuxLimiterType* limiter, int32_t* output, const int32_t* input, uint32_t frames) {
    Process(Aux<pce::snd::Limiter>(limiter), output, input, frames);
}
size_t GetRequiredBufferSizeForAuxLimiter(TimeSpan longest, int, int channels) {
    return pce::snd::Limiter::Size(longest, channels);
}
void InitializeAuxLimiter(AuxLimiterType* limiter, void* buffer, size_t size, TimeSpan longest, TimeSpan, int,
                          int channels) {
    StartLimiter(limiter, buffer, size, longest, channels);
}
void SetAuxLimiterInputOutput(AuxLimiterType*, const int8_t*, const int8_t*, int) {}
void SetAuxLimiterParameters(AuxLimiterType* limiter, const LimiterParameterSet* parameters) {
    if (pce::snd::Limiter* effect = Aux<pce::snd::Limiter>(limiter)->effect) {
        pce::snd::LimiterSettings settings;
        settings.threshold = parameters->threshold / 32768.0f;
        settings.attack = settings.lookAhead = parameters->attackTime;
        settings.release = parameters->releaseTime;
        effect->Set(settings);
    }
}

void ProcessAuxLightLimiter(AuxLightLimiterType* limiter, int32_t* output, const int32_t* input, uint32_t frames) {
    Process(Aux<pce::snd::Limiter>(limiter), output, input, frames);
}
size_t GetRequiredBufferSizeForAuxLightLimiter(TimeSpan longest, int, int channels) {
    return pce::snd::Limiter::Size(longest, channels);
}
void InitializeAuxLightLimiter(AuxLightLimiterType* limiter, void* buffer, size_t size, TimeSpan longest, int,
                               int channels) {
    StartLimiter(limiter, buffer, size, longest, channels);
}
void SetAuxLightLimiterInputOutput(AuxLightLimiterType*, const int8_t*, const int8_t*, int) {}
void SetAuxLightLimiterParameters(AuxLightLimiterType* limiter, const LightLimiterParameterSet* parameters) {
    if (pce::snd::Limiter* effect = Aux<pce::snd::Limiter>(limiter)->effect) {
        effect->Set({parameters->threshold, parameters->inGain, parameters->outGain, parameters->attackTime,
                     parameters->releaseTime, parameters->lookAheadTime});
    }
}

}  // namespace audio
}  // namespace nn
