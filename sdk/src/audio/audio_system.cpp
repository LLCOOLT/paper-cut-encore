// snd::target::AudioSystem (the game's object around the renderer; only its destructor is in the game's source) and
// the type information the toolkit had for snd::target::Base.

#include "snd/target/audio_system.h"

#include <new>

#include <string.h>

#include "mixer.h"

// The mixes' base has a mutex without a default constructor, so C++ cannot write these two constructors against the
// headers: they are defined by their symbol names. An OutputMixer() in the header would replace this.
#ifdef __APPLE__
#define PCE_CXX_ASM(s) "_" s
#else
#define PCE_CXX_ASM(s) s
#endif
extern "C" {
extern void* const pce_FinalMixVtable[] asm(PCE_CXX_ASM("_ZTVN2nn3atk8FinalMixE"));
extern void* const pce_SubMixVtable[] asm(PCE_CXX_ASM("_ZTVN2nn3atk6SubMixE"));
void pce_SubMixConstructor(nn::atk::SubMix* mix) asm(PCE_CXX_ASM("_ZN2nn3atk6SubMixC1Ev"));
void pce_SubMixBaseConstructor(nn::atk::SubMix* mix) asm(PCE_CXX_ASM("_ZN2nn3atk6SubMixC2Ev"));
void pce_AudioSystemConstructor(snd::target::AudioSystem* self) asm(PCE_CXX_ASM("_ZN3snd6target11AudioSystemC1Ev"));
void pce_AudioSystemBaseConstructor(snd::target::AudioSystem* self) asm(PCE_CXX_ASM("_ZN3snd6target11AudioSystemC2Ev"));

void pce_SubMixConstructor(nn::atk::SubMix* mix) {
    memset(static_cast<void*>(mix), 0, sizeof(*mix));
    // A vtable's first two words come before the address an object holds.
    *reinterpret_cast<void* const**>(mix) = pce_SubMixVtable + 2;
    new (&mix->m_Mutex) nn::os::Mutex(true);
    new (&mix->m_Mutex_b8) nn::os::Mutex(true);
    new (&mix->m_Mutex_d8) nn::os::Mutex(true);
}
void pce_SubMixBaseConstructor(nn::atk::SubMix* mix) { pce_SubMixConstructor(mix); }

void pce_AudioSystemConstructor(snd::target::AudioSystem* self) {
    memset(static_cast<void*>(self), 0, sizeof(*self));
    new (&self->m_OutputEvent) nn::os::SystemEvent();
    new (&self->m_FrameCount) std::atomic<u64>(0);
    *reinterpret_cast<void* const**>(&self->m_FinalMix) = pce_FinalMixVtable + 2;
    new (&self->m_FinalMix.m_Mutex) nn::os::Mutex(true);
    for (nn::atk::SubMix& mix : self->m_SubMixes) {
        pce_SubMixConstructor(&mix);
    }
    new (&self->m_SubMixListMutex) nn::os::Mutex(true);
    nn::os::InitializeMutex(&self->m_Mutex, true, 0);
    new (&self->m_UpdateMutex) nn::os::Mutex(true);
    new (&self->m_Mutex_9c0) nn::os::Mutex(true);
    new (&self->m_Mutex_9e0) nn::os::Mutex(true);
    new (&self->m_Mutex_a00) nn::os::Mutex(true);
    self->m_FrameSampleCount = 240;  // 5 ms at 48 kHz
    self->m_MasterVolumeStart = 1.0f;
    self->m_MasterVolumeTarget = 1.0f;
}
void pce_AudioSystemBaseConstructor(snd::target::AudioSystem* self) { pce_AudioSystemConstructor(self); }
}

namespace snd {
namespace target {

AudioBus* AudioSystem::GetBus(s32 index) {
    // The sub mix the game made; the ones in here are never set up.
    const nn::atk::SubMix* first = pce::snd::GetFirstSubMix();
    return reinterpret_cast<AudioBus*>(first != nullptr ? const_cast<nn::atk::SubMix*>(first)
                                                       : &m_SubMixes[index >= 0 && index < 3 ? index : 0]);
}

void AudioSystem::SetBiquadFilterCallback(s32, const void*) {}

void AudioSystem::SetOutputMode(s32 mode, s32 device) {
    if (device == 0) {
        m_OutputMode = mode;
    }
}

void AudioSystem::SetMasterVolume(f32 volume, s32 fadeFrames) {
    m_MasterVolumeStart = GetMasterVolume();
    m_MasterVolumeTarget = volume;
    m_MasterVolumeFadeFrame = 0;
    m_MasterVolumeFadeFrames = fadeFrames > 0 ? fadeFrames : 0;
}

// The second volume only quietens the last frames of output before the end.
void AudioSystem::StopRenderer() {}

}  // namespace target
}  // namespace snd

// snd::target::Base declares virtual functions that only its derived class has, so the type information may be
// missing from the game's files: it is written out here.
extern "C" {
extern void* const pce_ClassTypeInfoVtable[] asm(PCE_CXX_ASM("_ZTVN10__cxxabiv117__class_type_infoE"));
__attribute__((weak)) extern const char pce_BaseTypeName[] asm(PCE_CXX_ASM("_ZTSN3snd6target4BaseE")) = "N3snd6target4BaseE";
struct PceTypeInfo {
    void* const* vtable;
    const char* name;
};
// weak: a file of the game may emit the same.
__attribute__((weak)) extern const PceTypeInfo pce_BaseTypeInfo asm(PCE_CXX_ASM("_ZTIN3snd6target4BaseE")) = {
    pce_ClassTypeInfoVtable + 2, pce_BaseTypeName};
}
