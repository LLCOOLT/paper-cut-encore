#pragma once
// Opus packets from either container, played as a stream.

#include "pcc/audio.h"

namespace pcc {
namespace audio {

const uint8_t SILENT = 255;  // in OpusLayout::mapping

struct OpusLayout {
    int channels = 0;
    int streams = 0;  // the Opus streams side by side in each packet; the first `coupled` are stereo, the rest mono
    int coupled = 0;
    uint8_t mapping[16] = {};  // each channel's place among the streams' channels, the coupled ones first; or SILENT
    uint32_t skip = 0;         // samples the encoder put before the sound
    uint32_t end = 0;          // the sample the sound ends at, with those of `skip`; 0: at the packets' end
    uint32_t loopStart = 0, loopEnd = 0;  // frames, without `skip`; no loop when they don't fit
    float gain = 1.0f;
};

struct OpusPacket {
    uint32_t offset;  // in the file
    uint32_t size;
    uint32_t start;  // its first sample, with those of `skip`; OpenPackets sets it
};

/** The samples in a packet (every stream in it has the same); 0: it is damaged. */
int CountSamples(const uint8_t* packet, size_t size);

/** The packets, which must lie inside `file`, as a stream. nullptr: `why` says why. */
std::unique_ptr<Stream> OpenPackets(std::vector<uint8_t> file, std::vector<OpusPacket> packets,
                                    const OpusLayout& layout, const char** why);

}  // namespace audio
}  // namespace pcc
