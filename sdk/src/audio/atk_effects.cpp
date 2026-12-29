// Effects and mixes. An effect is on a bus between append and remove; the mixer runs those of a bus in the order in which
// they came.

#include "atk_internal.h"

#include <math.h>
#include <string.h>

#include <algorithm>

#include "effect_dsp.h"
#include "mixer.h"
#include "nn/atk/atk_EffectDelay.h"
#include "nn/atk/atk_EffectI3dl2Reverb.h"
#include "nn/atk/atk_EffectLightLimiter.h"
#include "nn/atk/atk_EffectReverb.h"
#include "snd/fx/effect_compressor.h"
#include "snd/target/audio_system.h"

namespace {

using nn::atk::EffectAux;
using nn::atk::EffectBase;
using nn::atk::OutputMixer;
using pce::snd::SoundLock;

const int SLOT_COUNT = 256;
const int8_t CHANNELS[24] = {0,  1,  2,  3,  4,  5,  6,  7,  8,  9,  10, 11,
                             12, 13, 14, 15, 16, 17, 18, 19, 20, 21, 22, 23};

struct Slot {
    const void* mixer;
    int bus;
    EffectBase* base;
    EffectAux* aux;
    uint32_t order;
};
Slot s_Slots[SLOT_COUNT];
uint32_t s_Order;

void* Config() { return &snd::target::AudioSystem::GetInstance()->m_RendererConfig; }
OutputMixer* FinalMixer() { return &snd::target::AudioSystem::GetInstance()->m_FinalMix; }

Slot* FreeSlot() {
    for (Slot& slot : s_Slots) {
        if (slot.mixer == nullptr) {
            return &slot;
        }
    }
    return nullptr;
}

bool Append(OutputMixer* mixer, int bus, EffectBase* effect, void* buffer, size_t size) {
    SoundLock lock;
    Slot* slot = FreeSlot();
    if (slot == nullptr || effect == nullptr || effect->m_IsActive) {
        return false;
    }
    effect->SetEffectBuffer(buffer, size);
    if (!effect->AddEffect(Config(), mixer)) {
        return false;
    }
    effect->SetEffectInputOutput(CHANNELS, CHANNELS, 6, 6);
    *slot = {mixer, bus, effect, nullptr, ++s_Order};
    return true;
}

// The pad of an EffectAux.
struct AuxState {
    void* buffer;
    size_t size;
    int frameCount;
    int channelCount;
    bool enabled;
    bool attached;
};
AuxState* State(const EffectAux* effect) {
    return reinterpret_cast<AuxState*>(const_cast<uint8_t*>(effect->pad_08));
}

bool Append(OutputMixer* mixer, int bus, EffectAux* effect, void* buffer, size_t size) {
    SoundLock lock;
    Slot* slot = FreeSlot();
    if (slot == nullptr || effect == nullptr || State(effect)->attached) {
        return false;
    }
    effect->SetEffectBuffer(buffer, size);
    if (!effect->Initialize()) {
        return false;
    }
    State(effect)->attached = true;
    *slot = {mixer, bus, nullptr, effect, ++s_Order};
    return true;
}

void Remove(Slot* slot) {
    if (slot->base != nullptr) {
        slot->base->RemoveEffect(Config(), const_cast<void*>(slot->mixer));
    } else {
        State(slot->aux)->attached = false;
        slot->aux->Finalize();
    }
    *slot = {};
}

// Removes what matches: `effect` (null: any) on `bus` of `mixer`.
void RemoveWhere(const void* mixer, int bus, const void* effect) {
    SoundLock lock;
    for (Slot& slot : s_Slots) {
        if (slot.mixer == mixer && slot.bus == bus &&
            (effect == nullptr || slot.base == effect || slot.aux == effect)) {
            Remove(&slot);
        }
    }
}

using pce::snd::FINAL_BUS;

// The renderer's effects: which one it is stands in the base's first pointer, its memory in the second.
enum Kind { KIND_OTHER, KIND_DELAY, KIND_REVERB, KIND_I3DL2_REVERB, KIND_LIGHT_LIMITER };
Kind KindOf(const EffectBase* effect) {
    return static_cast<Kind>(reinterpret_cast<uintptr_t>(effect->pad_08[0]));
}

// What each keeps in the bytes after the base.
template <class T>
struct EffectState {
    T settings;
    nn::TimeSpan longest;  // of a delay
    int channels;
    bool enabled;
};
template <class T, class E>
EffectState<T>* StateOf(E* effect) {
    static_assert(sizeof(EffectState<T>) <= sizeof(effect->pad_20), "EffectState fits");
    return reinterpret_cast<EffectState<T>*>(const_cast<uint8_t*>(effect->pad_20));
}
EffectState<nn::audio::DelayParameterSet>* Get(const nn::atk::EffectDelay* e) {
    return StateOf<nn::audio::DelayParameterSet>(e);
}
EffectState<nn::audio::ReverbParameterSet>* Get(const nn::atk::EffectReverb* e) {
    return StateOf<nn::audio::ReverbParameterSet>(e);
}
EffectState<nn::audio::I3dl2ReverbParameterSet>* Get(const nn::atk::EffectI3dl2Reverb* e) {
    return StateOf<nn::audio::I3dl2ReverbParameterSet>(e);
}
EffectState<pce::snd::LimiterSettings>* Get(const nn::atk::EffectLightLimiter* e) {
    return StateOf<pce::snd::LimiterSettings>(e);
}

const nn::TimeSpan LOOK_AHEAD_MAX = {500000000};

size_t MemoryOf(const EffectBase* effect) {
    switch (KindOf(effect)) {
    case KIND_DELAY: {
        auto* state = Get(static_cast<const nn::atk::EffectDelay*>(effect));
        return pce::snd::Delay::Size(state->longest, state->channels);
    }
    case KIND_REVERB:
    case KIND_I3DL2_REVERB: return sizeof(pce::snd::Reverb);
    case KIND_LIGHT_LIMITER:
        return pce::snd::Limiter::Size(LOOK_AHEAD_MAX, Get(static_cast<const nn::atk::EffectLightLimiter*>(effect))->channels);
    default: return 0x1000;
    }
}

// Hands the settings to the running effect; `start` for one that is new on its bus.
void Apply(EffectBase* effect, bool start) {
    void* memory = effect->pad_08[1];
    if (memory == nullptr || (!start && !effect->m_IsActive)) {
        return;
    }
    switch (KindOf(effect)) {
    case KIND_DELAY: {
        auto* state = Get(static_cast<nn::atk::EffectDelay*>(effect));
        auto* delay = static_cast<pce::snd::Delay*>(memory);
        start ? delay->Start(MemoryOf(effect), state->channels, state->settings) : delay->Set(state->settings);
        break;
    }
    case KIND_REVERB:
    case KIND_I3DL2_REVERB: {
        auto* plain = Get(static_cast<nn::atk::EffectReverb*>(effect));
        auto* i3dl2 = Get(static_cast<nn::atk::EffectI3dl2Reverb*>(effect));
        bool isPlain = KindOf(effect) == KIND_REVERB;
        pce::snd::ReverbSettings settings =
            isPlain ? pce::snd::MakeSettings(plain->settings) : pce::snd::MakeSettings(i3dl2->settings);
        auto* reverb = static_cast<pce::snd::Reverb*>(memory);
        start ? reverb->Start(isPlain ? plain->channels : i3dl2->channels, settings) : reverb->Set(settings);
        break;
    }
    case KIND_LIGHT_LIMITER: {
        auto* state = Get(static_cast<nn::atk::EffectLightLimiter*>(effect));
        auto* limiter = static_cast<pce::snd::Limiter*>(memory);
        start ? limiter->Start(MemoryOf(effect), state->channels, state->settings) : limiter->Set(state->settings);
        break;
    }
    default: break;
    }
}

template <class E, class T>
void Change(E* effect, T value, T decltype(Get(static_cast<E*>(nullptr))->settings)::*field) {
    SoundLock lock;
    Get(effect)->settings.*field = value;
    Apply(effect, false);
}

// An effect that is switched off lets the sound through. It works on as many channels as it was made for; the samples
// always have room for six.
void RunRendererEffect(EffectBase* effect, float (*samples)[pce::snd::BLOCK]) {
    void* memory = effect->pad_08[1];
    switch (KindOf(effect)) {
    case KIND_DELAY:
        if (memory != nullptr && Get(static_cast<nn::atk::EffectDelay*>(effect))->enabled) {
            static_cast<pce::snd::Delay*>(memory)->Run(samples);
        }
        break;
    case KIND_REVERB:
        if (memory != nullptr && Get(static_cast<nn::atk::EffectReverb*>(effect))->enabled) {
            static_cast<pce::snd::Reverb*>(memory)->Run(samples);
        }
        break;
    case KIND_I3DL2_REVERB:
        if (memory != nullptr && Get(static_cast<nn::atk::EffectI3dl2Reverb*>(effect))->enabled) {
            static_cast<pce::snd::Reverb*>(memory)->Run(samples);
        }
        break;
    case KIND_LIGHT_LIMITER:
        if (memory != nullptr && Get(static_cast<nn::atk::EffectLightLimiter*>(effect))->enabled) {
            static_cast<pce::snd::Limiter*>(memory)->Run(samples);
        }
        break;
    default:
        // The game's own compressor, which works through nn::audio.
        if (effect->GetEffectType() == 6) {
            pce::snd::RunCompressor(&static_cast<nn::atk::EffectCompressor*>(effect)->m_Compressor, samples);
        }
        break;
    }
}

// Runs a user effect: the game's code works on whole numbers of the 16-bit scale, one channel after the other.
void RunAux(EffectAux* effect, float (*samples)[pce::snd::BLOCK], int channels) {
    static int32_t s_Samples[8 * pce::snd::BLOCK];
    int count = State(effect)->channelCount;
    if (count < 1 || count > 8) {
        return;
    }
    memset(s_Samples, 0, sizeof(s_Samples));
    int shared = count < channels ? count : channels;
    for (int c = 0; c < shared; c++) {
        for (int i = 0; i < pce::snd::BLOCK; i++) {
            float x = samples[c][i] * 32768.0f;
            s_Samples[c * pce::snd::BLOCK + i] = fabsf(x) < 1e9f ? static_cast<int32_t>(lrintf(x)) : 0;
        }
    }
    EffectAux::UpdateSamplesArg arg;
    arg.sampleCountPerAudioFrame = pce::snd::BLOCK;
    arg.sampleRate = pce::audio::SAMPLE_RATE;
    arg.audioFrameCount = State(effect)->frameCount;
    arg.channelCount = count;
    arg.readSampleCount = pce::snd::BLOCK * count;
    effect->UpdateSamples(s_Samples, arg);
    for (int c = 0; c < shared; c++) {
        for (int i = 0; i < pce::snd::BLOCK; i++) {
            samples[c][i] = s_Samples[c * pce::snd::BLOCK + i] * (1.0f / 32768);
        }
    }
}

}  // namespace

namespace pce {
namespace snd {

void RunEffects(const OutputMixer* mixer, int bus, float (*samples)[BLOCK], int channels) {
    uint32_t done = 0;
    while (true) {
        Slot* next = nullptr;
        for (Slot& slot : s_Slots) {
            if (slot.mixer == mixer && slot.bus == bus && slot.order > done &&
                (next == nullptr || slot.order < next->order)) {
                next = &slot;
            }
        }
        if (next == nullptr) {
            return;
        }
        done = next->order;
        if (next->aux != nullptr) {
            if (next->aux->IsEnabled()) {
                RunAux(next->aux, samples, channels);
            }
        } else {
            RunRendererEffect(next->base, samples);
        }
    }
}

}  // namespace snd
}  // namespace pce

namespace nn {
namespace atk {

// ---- EffectBase ----

EffectBase::EffectBase() : pad_08(), m_IsActive(false), m_SampleRate(SampleRate_48000) {}
EffectBase::~EffectBase() {}
size_t EffectBase::GetRequiredMemSize() const { return MemoryOf(this); }
bool EffectBase::AddEffect(void*, void*) {
    Apply(this, true);
    m_IsActive = true;
    return true;
}
void EffectBase::SetEffectInputOutput(const int8_t*, const int8_t*, int, int) {}
void EffectBase::RemoveEffect(void*, void*) { m_IsActive = false; }
bool EffectBase::IsRemovable() const { return true; }
void EffectBase::UpdateBuffer(int, void**, unsigned long, SampleFormat, int, OutputMode) {}
void EffectBase::GetChannelIndices(int* out) const {
    for (int i = 0; i < 6; i++) {
        out[i] = i;
    }
}
int EffectBase::GetEffectType() const { return 0; }
void EffectBase::OnChangeOutputMode() {}
void EffectBase::SetEffectBuffer(void* buffer, unsigned long size) {
    pad_08[1] = size >= MemoryOf(this) ? buffer : nullptr;
}
bool EffectBase::SetSampleRate(SampleRate rate) {
    if (m_IsActive) {
        return false;
    }
    m_SampleRate = rate;
    return true;
}
int EffectBase::ConvertChannelModeToInt(ChannelMode mode) {
    switch (mode) {
    case ChannelMode_1Ch: return 1;
    case ChannelMode_2Ch: return 2;
    case ChannelMode_4Ch: return 4;
    default: return 6;
    }
}

// ---- the renderer's effects ----

// Nothing is heard of an effect until it is on a bus, and its memory comes with that.
#define RENDERER_EFFECT(T, KIND, ...)                                     \
    T::T() {                                                              \
        memset(pad_20, 0, sizeof(pad_20));                                \
        pad_08[0] = reinterpret_cast<void*>(static_cast<uintptr_t>(KIND)); \
        Get(this)->settings = __VA_ARGS__;                                \
        Get(this)->longest = TimeSpan::FromMilliSeconds(1000);            \
        Get(this)->channels = 6;                                          \
        Get(this)->enabled = true;                                        \
    }                                                                     \
    bool T::IsEnabled() const { return Get(this)->enabled; }              \
    bool T::SetEnabled(bool enabled) {                                    \
        Get(this)->enabled = enabled;                                     \
        return true;                                                      \
    }                                                                     \
    bool T::SetChannelMode(ChannelMode mode) {                            \
        if (m_IsActive) {                                                 \
            return false;                                                 \
        }                                                                 \
        Get(this)->channels = ConvertChannelModeToInt(mode);              \
        return true;                                                      \
    }

RENDERER_EFFECT(EffectDelay, KIND_DELAY, {TimeSpan::FromMilliSeconds(100), 1.0f, 0.3f, 0.0f, 0.0f, 0.0f})
RENDERER_EFFECT(EffectReverb, KIND_REVERB, {0, 0.5f, 0.0f, 0, 0.5f, 1.0f, 0.5f, 0.5f, 1.0f, 1.0f, 0.0f})
RENDERER_EFFECT(EffectI3dl2Reverb, KIND_I3DL2_REVERB,
                {-1000.0f, -100.0f, 1.49f, 0.83f, -2602.0f, 0.007f, 200.0f, 0.011f, 100.0f, 100.0f, 5000.0f, 0.0f})
RENDERER_EFFECT(EffectLightLimiter, KIND_LIGHT_LIMITER, {})
#undef RENDERER_EFFECT

void EffectDelay::SetDelayTimeMax(TimeSpan time) {
    if (!m_IsActive) {
        Get(this)->longest = time;
    }
}
void EffectDelay::SetDelayTime(TimeSpan value) { Change(this, value, &decltype(Get(this)->settings)::delayTime); }
void EffectDelay::SetInGain(float value) { Change(this, value, &decltype(Get(this)->settings)::inGain); }
void EffectDelay::SetFeedbackGain(float value) { Change(this, value, &decltype(Get(this)->settings)::feedbackGain); }
void EffectDelay::SetDryGain(float value) { Change(this, value, &decltype(Get(this)->settings)::dryGain); }
void EffectDelay::SetChannelSpread(float value) { Change(this, value, &decltype(Get(this)->settings)::channelSpread); }
void EffectDelay::SetLowPassAmount(float value) { Change(this, value, &decltype(Get(this)->settings)::lowPassAmount); }

void EffectReverb::SetEarlyMode(int value) { Change(this, value, &decltype(Get(this)->settings)::earlyMode); }
void EffectReverb::SetEarlyGain(float value) { Change(this, value, &decltype(Get(this)->settings)::earlyGain); }
void EffectReverb::SetPredelayTime(TimeSpan value) { Change(this, static_cast<float>(value.GetNanoSeconds() / 1e6), &decltype(Get(this)->settings)::predelayTimeMilliSeconds); }
void EffectReverb::SetLateMode(int value) { Change(this, value, &decltype(Get(this)->settings)::lateMode); }
void EffectReverb::SetLateGain(float value) { Change(this, value, &decltype(Get(this)->settings)::lateGain); }
void EffectReverb::SetDecayTime(TimeSpan value) { Change(this, static_cast<float>(value.GetNanoSeconds() / 1e9), &decltype(Get(this)->settings)::decayTimeSeconds); }
void EffectReverb::SetHighFrequencyDecayRatio(float value) { Change(this, value, &decltype(Get(this)->settings)::highFreqDecayRatio); }
void EffectReverb::SetColoration(float value) { Change(this, value, &decltype(Get(this)->settings)::coloration); }
void EffectReverb::SetReverbGain(float value) { Change(this, value, &decltype(Get(this)->settings)::reverbGain); }
void EffectReverb::SetOutGain(float value) { Change(this, value, &decltype(Get(this)->settings)::outGain); }
void EffectReverb::SetDryGain(float value) { Change(this, value, &decltype(Get(this)->settings)::dryGain); }

const float EffectI3dl2Reverb::RoomGainMin = -10000.0f;
const float EffectI3dl2Reverb::RoomGainMax = 0.0f;
const float EffectI3dl2Reverb::RoomHfGainMin = -10000.0f;
const float EffectI3dl2Reverb::RoomHfGainMax = 0.0f;
const float EffectI3dl2Reverb::ReverbGainMin = -10000.0f;
const float EffectI3dl2Reverb::ReverbGainMax = 2000.0f;
void EffectI3dl2Reverb::SetRoomGain(float value) { Change(this, value, &decltype(Get(this)->settings)::roomGain); }
void EffectI3dl2Reverb::SetRoomHfGain(float value) { Change(this, value, &decltype(Get(this)->settings)::roomHfGain); }
void EffectI3dl2Reverb::SetLateReverbDecayTime(TimeSpan value) { Change(this, static_cast<float>(value.GetNanoSeconds() / 1e9), &decltype(Get(this)->settings)::lateReverbDecayTime); }
void EffectI3dl2Reverb::SetLateReverbHfDecayRatio(float value) { Change(this, value, &decltype(Get(this)->settings)::lateReverbHfDecayRatio); }
void EffectI3dl2Reverb::SetReflectionsGain(float value) { Change(this, value, &decltype(Get(this)->settings)::reflectionsGain); }
void EffectI3dl2Reverb::SetReflectionDelayTime(TimeSpan value) { Change(this, static_cast<float>(value.GetNanoSeconds() / 1e9), &decltype(Get(this)->settings)::reflectionsDelayTime); }
void EffectI3dl2Reverb::SetReverbGain(float value) { Change(this, value, &decltype(Get(this)->settings)::reverbGain); }
void EffectI3dl2Reverb::SetLateReverbDelayTime(TimeSpan value) { Change(this, static_cast<float>(value.GetNanoSeconds() / 1e9), &decltype(Get(this)->settings)::reverbDelayTime); }
void EffectI3dl2Reverb::SetLateReverbDiffusion(float value) { Change(this, value, &decltype(Get(this)->settings)::diffusion); }
void EffectI3dl2Reverb::SetLateReverbDensity(float value) { Change(this, value, &decltype(Get(this)->settings)::density); }
void EffectI3dl2Reverb::SetHfReference(float value) { Change(this, value, &decltype(Get(this)->settings)::hfReference); }
void EffectI3dl2Reverb::SetDryGain(float value) { Change(this, value, &decltype(Get(this)->settings)::dryGain); }

void EffectLightLimiter::SetAttackTime(TimeSpan value) { Change(this, value, &decltype(Get(this)->settings)::attack); }
void EffectLightLimiter::SetReleaseTime(TimeSpan value) { Change(this, value, &decltype(Get(this)->settings)::release); }
void EffectLightLimiter::SetLookAheadTime(TimeSpan value) { Change(this, value, &decltype(Get(this)->settings)::lookAhead); }
void EffectLightLimiter::SetThreshold(float value) { Change(this, value, &decltype(Get(this)->settings)::threshold); }
void EffectLightLimiter::SetInGain(float value) { Change(this, value, &decltype(Get(this)->settings)::inGain); }
void EffectLightLimiter::SetOutGain(float value) { Change(this, value, &decltype(Get(this)->settings)::outGain); }

// ---- EffectAux ----

EffectAux::EffectAux() {
    static_assert(sizeof(AuxState) <= sizeof(pad_08), "AuxState fits");
    memset(pad_08, 0, sizeof(pad_08));
    State(this)->frameCount = 1;
    State(this)->channelCount = 2;
    State(this)->enabled = true;
}
EffectAux::~EffectAux() {}
bool EffectAux::Initialize() { return true; }
void EffectAux::Finalize() {}
void EffectAux::OnChangeOutputMode() {}
bool EffectAux::SetAudioFrameCount(int count) {
    if (State(this)->attached) {
        return false;
    }
    State(this)->frameCount = count;
    return true;
}
bool EffectAux::SetChannelCount(int count) {
    if (State(this)->attached) {
        return false;
    }
    State(this)->channelCount = count;
    return true;
}
size_t EffectAux::GetRequiredMemSize() const {
    return 0x1000u * std::max(1, State(this)->frameCount);
}
bool EffectAux::IsRemovable() const { return true; }
bool EffectAux::IsEnabled() const { return State(this)->enabled; }
void EffectAux::SetEnabled(bool enabled) { State(this)->enabled = enabled; }
void EffectAux::SetEffectBuffer(void* buffer, size_t size) {
    State(this)->buffer = buffer;
    State(this)->size = size;
}

// ---- the mixes ----

int FinalMix::GetReceiverType() const { return 1; }
int FinalMix::GetChannelCount() const { return 6; }
int FinalMix::GetBusCount() const { return 1; }

int SubMix::GetReceiverType() const { return 0; }
int SubMix::GetChannelCount() const {
    const pce::snd::SubMixState* state = pce::snd::GetSubMixState(this, false);
    return state != nullptr ? state->channelCount : 0;
}
int SubMix::GetBusCount() const {
    const pce::snd::SubMixState* state = pce::snd::GetSubMixState(this, false);
    return state != nullptr ? state->busCount : 0;
}

size_t SubMix::GetRequiredMemorySize(int, int, int, int) { return 0x1000; }
bool SubMix::Initialize(int srcBusCount, int srcChannelCount, int, int, void*, size_t) {
    SoundLock lock;
    pce::snd::SubMixState* state = pce::snd::GetSubMixState(this, true);
    if (state == nullptr || srcBusCount < 1 || srcBusCount > pce::snd::BUS_COUNT || srcChannelCount < 1 ||
        srcChannelCount > pce::snd::CHANNELS) {
        return false;
    }
    state->busCount = srcBusCount;
    state->channelCount = srcChannelCount;
    for (pce::snd::Bus& bus : state->bus) {
        bus.volume = 1.0f;
    }
    return true;
}
void SubMix::SetDestination(OutputReceiver* receiver) {
    SoundLock lock;
    if (pce::snd::SubMixState* state = pce::snd::GetSubMixState(this, false)) {
        state->destination = static_cast<OutputMixer*>(receiver);
    }
}
void SubMix::SetBusVolume(int bus, float volume) {
    SoundLock lock;
    pce::snd::SubMixState* state = pce::snd::GetSubMixState(this, false);
    if (state != nullptr && bus >= 0 && bus < pce::snd::BUS_COUNT) {
        state->bus[bus].volume = volume;
    }
}
void SubMix::SetSend(int srcBus, int dstBus, float send) {
    SoundLock lock;
    pce::snd::SubMixState* state = pce::snd::GetSubMixState(this, false);
    if (state != nullptr && srcBus >= 0 && srcBus < pce::snd::BUS_COUNT && dstBus >= 0 && dstBus < pce::snd::BUS_COUNT) {
        state->bus[srcBus].send[dstBus] = send;
    }
}
bool SubMix::IsFinalizable() const { return true; }
void SubMix::Finalize() {
    SoundLock lock;
    for (Slot& slot : s_Slots) {
        if (slot.mixer == this) {
            Remove(&slot);
        }
    }
    pce::snd::ReleaseSubMixState(this);
}

bool SubMix::AppendEffect(EffectBase* effect, int bus, void* buffer, size_t size) {
    return Append(this, bus, effect, buffer, size);
}
bool SubMix::AppendEffect(EffectAux* effect, int bus, void* buffer, size_t size) {
    return Append(this, bus, effect, buffer, size);
}
// An effect that is not there counts as removed: the game waits for true.
bool SubMix::RemoveEffect(EffectBase* effect, int bus) {
    RemoveWhere(this, bus, effect);
    return true;
}
bool SubMix::RemoveEffect(EffectAux* effect, int bus) {
    RemoveWhere(this, bus, effect);
    return true;
}
bool SubMix::ClearEffect(int bus) {
    RemoveWhere(this, bus, nullptr);
    return true;
}

bool SoundSystem::AppendEffect(int bus, EffectBase* effect, void* buffer, size_t size) {
    return Append(FinalMixer(), bus, effect, buffer, size);
}
bool SoundSystem::AppendEffect(int bus, EffectAux* effect, void* buffer, size_t size) {
    return Append(FinalMixer(), bus, effect, buffer, size);
}
void SoundSystem::RemoveEffect(int bus, EffectBase* effect) { RemoveWhere(FinalMixer(), bus, effect); }
void SoundSystem::RemoveEffect(int bus, EffectAux* effect) { RemoveWhere(FinalMixer(), bus, effect); }
void SoundSystem::ClearEffect(int bus) { RemoveWhere(FinalMixer(), bus, nullptr); }
bool SoundSystem::IsClearEffectFinished(int) { return true; }
bool SoundSystem::AppendEffectToFinalMix(EffectAux* effect, void* buffer, size_t size) {
    return Append(FinalMixer(), FINAL_BUS, effect, buffer, size);
}
void SoundSystem::RemoveEffectFromFinalMix(EffectAux* effect) { RemoveWhere(FinalMixer(), FINAL_BUS, effect); }
void SoundSystem::ClearEffectFromFinalMix() { RemoveWhere(FinalMixer(), FINAL_BUS, nullptr); }
bool SoundSystem::IsClearEffectFromFinalMixFinished() { return true; }

// The number of channels, then their volumes (atk_player.cpp reads them).
OutputBusMixVolume::OutputBusMixVolume() { memset(pad_00, 0, sizeof(pad_00)); }
void OutputBusMixVolume::SetChannelCount(int count) { memcpy(pad_00, &count, sizeof(count)); }
void OutputBusMixVolume::SetChannelVolume(int channel, float volume) {
    if (channel >= 0 && channel < 24) {
        memcpy(pad_00 + 4 + channel * 4, &volume, sizeof(volume));
    }
}

}  // namespace atk
}  // namespace nn
