// The Switch SDK's container, little-endian, as public format notes describe it: a "basic info" chunk (0x80000001) with
// the places of the others, an optional "context" chunk (0x80000003) with a loop, an optional "multistream" chunk
// (0x80000005), and a "data" chunk (0x80000004) of packets, each a big-endian size and final range, then the packet.

#include <string.h>

#include <algorithm>
#include <new>

#include "opus_packets.h"

namespace pcc {
namespace audio {

namespace {

const uint32_t CHUNK_BASIC = 0x80000001, CHUNK_CONTEXT = 0x80000003, CHUNK_DATA = 0x80000004;
const uint32_t CHUNK_STREAMS = 0x80000005;
const size_t BASIC_SIZE = 0x20;
const size_t PACKET_HEADER = 8;
const int CHANNELS_MAX = 16;

uint32_t Get32(const uint8_t* p) {
    return p[0] | uint32_t(p[1]) << 8 | uint32_t(p[2]) << 16 | uint32_t(p[3]) << 24;
}

uint32_t GetBig32(const uint8_t* p) {
    return uint32_t(p[0]) << 24 | uint32_t(p[1]) << 16 | uint32_t(p[2]) << 8 | p[3];
}

/** Whether the first BASIC_SIZE bytes are the container's. */
bool IsHeader(const uint8_t* start) {
    return Get32(start) == CHUNK_BASIC && start[9] >= 1 && start[9] <= CHANNELS_MAX &&
           Get32(start + 0x10) >= BASIC_SIZE;
}

std::unique_ptr<Stream> Open(std::vector<uint8_t> file, const char** why) {
    const uint8_t* data = file.data();
    if (file.size() < 0x28 || file.size() > OPUS_FILE_MAX) {
        *why = "it is too small or too large to be music";
        return nullptr;
    }
    if (!IsHeader(data)) {
        *why = "it isn't in the Switch's Opus format";
        return nullptr;
    }
    OpusLayout layout;
    layout.channels = data[9];
    layout.skip = data[0x1C] | uint32_t(data[0x1D]) << 8;
    // the streams: the multistream chunk's, else as Opus's own defaults (one stream for two channels)
    if (Get32(data + 0x20) == CHUNK_STREAMS && file.size() >= 0x2A + size_t(layout.channels)) {
        layout.streams = data[0x28];
        layout.coupled = data[0x29];
        for (int i = 0; i < layout.channels; i++) {
            const uint8_t place = data[0x2A + i];
            layout.mapping[i] = place < layout.streams + layout.coupled ? place : SILENT;
        }
    } else {
        layout.streams = (layout.channels + 1) / 2;
        layout.coupled = layout.channels / 2;
        for (int i = 0; i < layout.channels; i++) {
            layout.mapping[i] = uint8_t(i);
        }
    }
    const uint32_t context = Get32(data + 0x18);
    if (context != 0 && context <= file.size() - 0x18 && Get32(data + context) == CHUNK_CONTEXT &&
        data[context + 9] != 0) {
        layout.loopStart = Get32(data + context + 0x10);
        layout.loopEnd = Get32(data + context + 0x14);
    }
    const uint32_t dataAt = Get32(data + 0x10);
    if (dataAt > file.size() - PACKET_HEADER || Get32(data + dataAt) != CHUNK_DATA) {
        *why = "its data chunk is missing";
        return nullptr;
    }
    size_t at = dataAt + size_t(8);
    // (a cut file: what is there)
    const size_t end = at + std::min<size_t>(Get32(data + dataAt + 4), file.size() - at);
    std::vector<OpusPacket> packets;
    while (end - at >= PACKET_HEADER) {
        const uint32_t size = GetBig32(data + at);
        at += PACKET_HEADER;
        if (size == 0 || size > end - at) {
            break;  // padding at the chunk's end
        }
        packets.push_back({uint32_t(at), size, 0});
        at += size;
    }
    return OpenPackets(std::move(file), std::move(packets), layout, why);
}

}  // namespace

std::unique_ptr<Stream> OpenSwitchOpus(std::vector<uint8_t> file, std::string* error) {
    const char* why = nullptr;
    std::unique_ptr<Stream> stream;
    try {
        stream = Open(std::move(file), &why);
    } catch (const std::bad_alloc&) {
        why = "out of memory";
    }
    if (stream == nullptr && error != nullptr) {
        *error = why;
    }
    return stream;
}

bool IsSwitchOpus(const ReadFunction& read) {
    uint8_t start[BASIC_SIZE], data[18];  // the chunk's 8 bytes, a packet's 8, its first two
    if (!read || read(0, start, sizeof(start)) != sizeof(start) || !IsHeader(start) ||
        read(Get32(start + 0x10), data, sizeof(data)) != sizeof(data) || Get32(data) != CHUNK_DATA) {
        return false;
    }
    const uint32_t size = GetBig32(data + 8);
    return size > 1 && size <= Get32(data + 4) && size < 65536 && CountSamples(data + 16, 2) > 0;
}

}  // namespace audio
}  // namespace pcc
