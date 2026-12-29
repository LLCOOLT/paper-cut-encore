// The console's sound files: which sounds there are, how they play and where their samples are.
// Every read is bounds checked: a bad file gives "not found", never a crash.
#pragma once

#include <stddef.h>
#include <stdint.h>

#include <string>
#include <unordered_map>
#include <vector>

namespace pce {
namespace snd {

// Bytes somewhere: in memory, or behind a read function (a file). Offsets are relative to the source's start.
struct Source {
    typedef bool (*ReadFunction)(void* context, uint64_t offset, void* out, size_t size);

    const uint8_t* memory = nullptr;
    ReadFunction read = nullptr;
    void* context = nullptr;
    uint64_t base = 0;
    uint64_t size = 0;

    static Source Memory(const void* data, uint64_t size);
    bool Read(uint64_t offset, void* out, size_t count) const;
    // A part of this one; empty when it does not fit.
    Source Sub(uint64_t offset, uint64_t count) const;
    bool Empty() const { return size == 0; }
    uint8_t U8(uint64_t offset, bool* ok) const;
    uint16_t U16(uint64_t offset, bool* ok) const;
    uint32_t U32(uint64_t offset, bool* ok) const;
};

// How long a sound is, in sample frames. A looping one runs from 0 to `frames` and goes back to `loopStart`.
struct WaveInfo {
    bool loop = false;
    int32_t sampleRate = 48000;
    int64_t loopStart = 0;
    int64_t frames = 48000;
};

// How the samples of a wave are stored.
enum Codec { Codec_Pcm8 = 0, Codec_Pcm16 = 1, Codec_Adpcm = 2 };

const int WAVE_CHANNELS_MAX = 2;

// A wave whose bytes are in memory.
struct WaveData {
    struct Adpcm {
        int16_t coefficients[16];
        uint16_t header;  // of the first frame, and the two samples before it
        int16_t history[2];
        uint16_t loopHeader;  // the same at the loop's start
        int16_t loopHistory[2];
    };
    struct Channel {
        const uint8_t* samples = nullptr;
        Adpcm adpcm = {};
    };
    int codec = Codec_Pcm16;
    int channels = 0;
    WaveInfo info;
    Channel channel[WAVE_CHANNELS_MAX];
};

// Where a block of a sound file is.
struct Block {
    uint32_t offset = 0;
    uint32_t size = 0;
};
bool FindBlock(const Source& file, const char* magic, uint16_t id, Block* block);

enum SoundKind { Kind_Invalid = 0, Kind_Sequence = 1, Kind_Stream = 2, Kind_Wave = 3 };

// How a stream is stored: a small header, then Opus packets, each behind its size and a check value.
struct OpusFile {
    int channels = 0;
    int sampleRate = 0;
    int preSkip = 0;        // samples the encoder put before the sound
    uint64_t packets = 0;   // where the first packet is
    uint64_t end = 0;       // the end of the last
};
const int OPUS_PACKET_HEADER = 8;     // the size (big endian) and the decoder's final range
const int OPUS_PACKET_MAX = 0x2000;   // a larger size means a damaged file

struct SoundEntry {
    uint32_t fileId = 0;
    uint32_t playerId = 0;
    uint8_t volume = 0;
    SoundKind kind = Kind_Invalid;
    uint32_t waveIndex = 0;  // wave sounds: which sound of the wave sound file
    bool has3d = false;
    uint32_t flags3d = 0;
    float decayRatio = 1.0f;
    uint8_t decayCurve = 1;
    uint8_t dopplerFactor = 0;
    bool hasUserParam = false;
    uint32_t userParam = 0;
    // How it reacts to a pan: as two sounds side by side or as a balance; and whether the middle is at full volume.
    bool panBalance = false;
    uint8_t panCurve = 0;
    // Streams only: the loop (their files do not have it), the channels and the volume of the only track.
    bool streamLoop = false;
    uint32_t streamLoopStart = 0;
    uint32_t streamLoopEnd = 0;
    uint16_t streamChannels = 0;
    uint8_t trackVolume = 127;
};

struct FileEntry {
    bool external = false;
    std::string path;          // external
    bool inArchive = false;    // internal, and its bytes are in the archive's file block
    uint32_t offset = 0;       // from the file block's body
    uint32_t size = 0;
};

// The INFO block (with its block header) and the label strings of a sound archive.
bool ReadSoundEntry(const Source& info, uint32_t itemId, SoundEntry* entry);
bool ReadFileEntry(const Source& info, uint32_t fileId, FileEntry* entry);
bool ReadWaveArchiveFileId(const Source& info, uint32_t waveArchiveId, uint32_t* fileId);
// How many sounds a player may have at once.
bool ReadPlayerLimit(const Source& info, uint32_t playerId, uint32_t* limit);
// Label to item id and back, from the STRG block.
bool ReadLabels(const Source& strings, std::unordered_map<std::string, uint32_t>* ids,
                std::unordered_map<uint32_t, std::string>* labels);

bool ReadStreamInfo(const Source& bfstm, WaveInfo* info);
bool ReadWaveFileInfo(const Source& bfwav, WaveInfo* info);
// The same with the samples, which must all be in memory. It fails when any of them would be outside the file.
bool ReadWaveData(const void* bfwav, uint64_t size, WaveData* wave);
bool ReadOpusFile(const Source& file, OpusFile* opus);
// The wave a sound of a wave sound file plays: its wave archive and its number in it.
bool ReadWaveSound(const Source& bfwsd, uint32_t index, uint32_t* waveArchiveId, uint32_t* waveIndex);
bool FindWaveInArchive(const Source& bfwar, uint32_t index, Source* bfwav);

struct GroupItem {
    uint32_t fileId;
    uint32_t offset;  // from the group file's start
    uint32_t size;
};
bool ReadGroup(const Source& bfgrp, std::vector<GroupItem>* items);

}  // namespace snd
}  // namespace pce
