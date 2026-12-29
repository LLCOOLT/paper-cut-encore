// The threads that read: one decodes the streams ahead of the mixer, one loads waves that no group file holds.
#pragma once

#include <stdint.h>

#include "sound_format.h"

namespace pce {
namespace snd {

// ---- streams ----

struct StreamStart {
    const char* path;
    bool loop;
    int64_t loopStart, loopEnd;
    int64_t offset;  // where to begin, in frames
    // One of the player's files (pce/music.h) plays instead when it can be read. Null: none.
    const char* musicPath = nullptr;
    int64_t musicLoopStart = 0, musicLoopEnd = 0;  // the end may be 0, which is the end of the file
};

// Takes one of the streams and has its file opened and decoded from `offset` on; -1 when all are in use. It returns at
// once. The functions below may be called at any time after it; none of them waits.
int OpenStream(const StreamStart& start);
void CloseStream(int stream);
// Whether enough is decoded to begin, or it is over or failed.
bool IsStreamReady(int stream);
// Whether the file could not be read.
bool IsStreamBad(int stream);
int GetStreamChannels(int stream);
// The sound thread's side: takes decoded frames. Fewer than asked for when the decoder is late, or *ended.
int ReadStream(int stream, float* const* out, int count, bool* ended);
// The times that the decoder was late, all streams together.
uint32_t GetStreamUnderruns();

// ---- waves ----

// A wave read from the archive's file. It is freed with the last reference; count them under the sound lock.
struct LoadedWave {
    uint8_t* data;
    uint64_t size;
    WaveData wave;
    uint64_t key;
    int references;
    uint32_t lastUse;
};

// Has the wave of sound number `slot` loaded. FinishWaveLoad (atk_player.cpp) gets it, or null, on the loading thread.
void RequestWave(int slot, uint32_t generation);
void FinishWaveLoad(int slot, uint32_t generation, LoadedWave* wave);
// Fills `load` with the wave a sound needs (atk_player.cpp knows which). Called on the loading thread without locks.
LoadedWave* LoadWaveOfSlot(int slot, uint32_t generation);

// ---- threads ----

// With `loads` false the caller loads the waves, with LoadWaves.
void StartReaders(bool loads);
void LoadWaves();
// Waits until a stream has enough for a block at any pitch, or is over. Not longer than two seconds.
void WaitForStream(int stream);
void StopReaders();
// For tests without the threads: does what is due on both here and now.
void PumpReaders();

}  // namespace snd
}  // namespace pce
