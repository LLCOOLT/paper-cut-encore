// Ogg Opus: RFC 3533's pages and RFC 7845's headers. Every page and packet is checked against the file's size.

#include <math.h>
#include <string.h>

#include <algorithm>
#include <new>

#include "opus_packets.h"

namespace pcc {
namespace audio {

namespace {

const size_t PAGE_HEADER = 27;  // and a byte for each segment
const size_t PACKET_MAX = 1 << 17;  // an Opus packet is at most a few kB a stream; more is a damaged file. Not
                                    // OpusTags: a cover picture in it is any size, up to the file's
const size_t TAG_MAX = 256;
enum { PAGE_CONTINUED = 1, PAGE_FIRST = 2, PAGE_LAST = 4 };

uint32_t Get16(const uint8_t* p) {
    return p[0] | uint32_t(p[1]) << 8;
}

uint32_t Get32(const uint8_t* p) {
    return Get16(p) | Get16(p + 2) << 16;
}

/** OpusHead: version 0.x, the channels, the pre-skip, the gain, the mapping. nullptr, or why it can't play. */
const char* ReadHead(const uint8_t* packet, size_t size, OpusLayout* layout) {
    if (size < 19 || memcmp(packet, "OpusHead", 8) != 0 || (packet[8] & 0xF0) != 0 || packet[9] == 0) {
        return "it isn't Ogg Opus";
    }
    layout->channels = packet[9];
    layout->skip = Get16(packet + 10);
    const int gain = int16_t(Get16(packet + 16));  // in 1/256 dB
    layout->gain = gain != 0 ? float(pow(10.0, gain / (20.0 * 256.0))) : 1.0f;
    const int family = packet[18];
    if (family == 0 && layout->channels <= 2) {
        layout->streams = 1;
        layout->coupled = layout->channels == 2 ? 1 : 0;
        layout->mapping[1] = 1;
    } else if (family == 1 && layout->channels <= 8 && size >= 21 + size_t(layout->channels)) {
        layout->streams = packet[19];
        layout->coupled = packet[20];
        memcpy(layout->mapping, packet + 21, size_t(layout->channels));
    } else {
        return "its channel layout isn't one this reads";
    }
    return nullptr;
}

/** OpusTags: the vendor, then a count and the comments, each a length and its text. False: it is damaged. */
bool ReadTags(const uint8_t* packet, size_t size, const TagFunction& tag) {
    if (size < 16 || memcmp(packet, "OpusTags", 8) != 0) {
        return false;
    }
    size_t at = 8;
    size_t length = Get32(packet + at);
    at += 4;
    if (length > size - at || size - at - length < 4) {
        return false;
    }
    at += length;
    const uint32_t count = Get32(packet + at);
    at += 4;
    for (uint32_t i = 0; i < count; i++) {
        if (size - at < 4) {
            return false;
        }
        length = Get32(packet + at);
        at += 4;
        if (length > size - at) {
            return false;
        }
        if (tag && length < TAG_MAX) {
            tag(std::string_view(reinterpret_cast<const char*>(packet) + at, length));
        }
        at += length;
    }
    return true;
}

/** Puts the packets together inside the file's own bytes: a packet's pieces are moved up to its first, over the page
 *  headers between, which have been read by then. */
const char* ReadPages(std::vector<uint8_t>* file, const TagFunction& tag, OpusLayout* layout,
                      std::vector<OpusPacket>* packets) {
    uint8_t* data = file->data();
    const size_t size = file->size();
    size_t at = 0;
    uint32_t serial = 0;
    size_t packetAt = 0, packetSize = 0;  // the packet being put together
    int headers = 0;                      // finished: OpusHead, then OpusTags; the packets after them are sound
    bool ended = false;
    while (!ended && size - at >= PAGE_HEADER) {
        uint8_t page[PAGE_HEADER + 255];  // a copy: a packet put together may go over it
        memcpy(page, data + at, std::min(size - at, sizeof(page)));
        if (memcmp(page, "OggS", 4) != 0 || page[4] != 0) {
            return at == 0 ? "it isn't an Ogg file" : "a page in it is damaged";
        }
        const size_t segments = page[26];
        size_t body = 0;
        for (size_t i = 0; i < segments && PAGE_HEADER + i < size - at; i++) {
            body += page[PAGE_HEADER + i];
        }
        if (PAGE_HEADER + segments + body > size - at) {
            return "it is cut short";
        }
        if (at == 0) {
            if ((page[5] & PAGE_FIRST) == 0) {
                return "it doesn't begin as an Ogg stream does";
            }
            serial = Get32(page + 14);
        }
        size_t segment = at + PAGE_HEADER + segments;
        at = segment + body;
        if (Get32(page + 14) != serial) {
            continue;  // another stream's
        }
        if ((page[5] & PAGE_CONTINUED) == 0) {
            packetSize = 0;  // a packet left open before is dropped
        }
        for (size_t i = 0; i < segments; i++) {
            const size_t length = page[PAGE_HEADER + i];
            if (headers != 1 && packetSize + length > PACKET_MAX) {
                return "a packet in it is too large";
            }
            if (packetSize == 0) {
                packetAt = segment;
            }
            memmove(data + packetAt + packetSize, data + segment, length);
            packetSize += length;
            segment += length;
            if (length == 255) {
                continue;  // the packet goes on
            }
            const uint8_t* packet = data + packetAt;
            if (headers == 0) {
                const char* why = ReadHead(packet, packetSize, layout);
                if (why != nullptr) {
                    return why;
                }
                headers++;
            } else if (headers == 1) {
                if (!ReadTags(packet, packetSize, tag)) {
                    return "its OpusTags header is damaged";
                }
                headers++;
            } else if (packetSize > 0) {
                packets->push_back({uint32_t(packetAt), uint32_t(packetSize), 0});
            }
            packetSize = 0;
        }
        const uint64_t granule = Get32(page + 6) | uint64_t(Get32(page + 10)) << 32;
        if (granule != UINT64_MAX && headers == 2 && !packets->empty()) {
            layout->end = uint32_t(std::min<uint64_t>(granule, UINT32_MAX));
        }
        ended = (page[5] & PAGE_LAST) != 0;
    }
    return headers == 0 ? "it isn't Ogg Opus" : headers == 1 ? "its OpusTags header is missing" : nullptr;
}

}  // namespace

std::unique_ptr<Stream> OpenOggOpus(std::vector<uint8_t> file, const TagFunction& tag, std::string* error) {
    const char* why = nullptr;
    std::unique_ptr<Stream> stream;
    try {
        OpusLayout layout;
        std::vector<OpusPacket> packets;
        if (file.size() < 64 || file.size() > OPUS_FILE_MAX) {
            why = "it is too small or too large to be music (96 MB at most)";
        } else {
            why = ReadPages(&file, tag, &layout, &packets);
        }
        if (why == nullptr) {
            stream = OpenPackets(std::move(file), std::move(packets), layout, &why);
        }
    } catch (const std::bad_alloc&) {
        why = "out of memory";
    }
    if (stream == nullptr && error != nullptr) {
        *error = why;
    }
    return stream;
}

bool IsOgg(const void* start, size_t size) {
    return start != nullptr && size >= 4 && memcmp(start, "OggS", 4) == 0;
}

}  // namespace audio
}  // namespace pcc
