// What the parts of our nn::atk share.
#pragma once

#include <stdint.h>

#include <string>

#include "nn/atk/atk_SoundArchivePlayer.h"
#include "sound_format.h"
#include "stream.h"

extern "C" [[noreturn]] void pce_missing(const char* what);

namespace pce {
namespace snd {

// The archive's entry for a sound. No file is read.
bool ReadSound(const nn::atk::SoundArchive* archive, uint32_t id, SoundEntry* entry);
// The wave of a wave sound if a group file in memory holds it.
bool FindLoadedWave(const nn::atk::SoundArchive* archive, const nn::atk::SoundDataManager* data,
                    const SoundEntry& entry, WaveData* wave);
// The same from the archive's file, for the loading thread. `find` may know the wave already.
LoadedWave* LoadWave(const nn::atk::SoundArchive* archive, const SoundEntry& entry, LoadedWave* (*find)(uint64_t key));
// The path of the file of a stream sound.
bool GetStreamPath(const nn::atk::SoundArchive* archive, const SoundEntry& entry, std::string* path);

// How many sounds a player of the archive may have at once.
int GetPlayerLimit(const nn::atk::SoundArchive* archive, uint32_t playerId);

// Ends every sound that plays from this memory (atk_player.cpp).
void StopSoundsIn(const void* data, size_t size);

// Mixes one block (5 ms) and moves everything on by it, without the threads: for tests.
void RenderBlock(float* interleaved);

// Takes the sound thread's lock while it lives.
struct SoundLock {
    SoundLock();
    ~SoundLock();
};

}  // namespace snd
}  // namespace pce
