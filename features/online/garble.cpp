// Broken messages for tests (garble.h). They are the same in every run with the same messages, and each is named in the
// log before it is read, so that the last one named is the one that ended the game.
#include "garble.h"

#include <stdio.h>
#include <string.h>

#include <algorithm>
#include <random>

namespace pce {
namespace online {
namespace {

int s_Copies = 0;
std::mt19937 s_Random(20261227);

int Pick(size_t count) { return count == 0 ? 0 : static_cast<int>(s_Random() % count); }

void Break(Bytes* bytes) {
    // What stands first says what the rest means: it is mostly left alone, or nothing behind it would ever be read.
    const size_t first = Pick(8) == 0 ? 0 : std::min<size_t>(bytes->size(), 1 + Pick(24));
    const size_t size = bytes->size() - first;
    if (size == 0) {
        return;
    }
    switch (Pick(6)) {
    case 0: bytes->resize(first + Pick(size)); break;
    case 1: (*bytes)[first + Pick(size)] = static_cast<uint8_t>(s_Random()); break;
    case 2: {
        // Numbers at the edges, where lengths, counts and places in tables go wrong.
        static const uint32_t EDGES[] = {0xffffffffu, 0x7fffffffu, 0x80000000u, 0u, 0xffffu, 0x100u, 0x7fc00000u, 0x7f800000u};
        const uint32_t value = EDGES[Pick(8)];
        const size_t at = first + Pick(size);
        memcpy(bytes->data() + at, &value, std::min<size_t>(sizeof(value), bytes->size() - at));
        break;
    }
    case 3: {
        const size_t at = first + Pick(size), count = 1 + Pick(40);
        const Bytes more(count, static_cast<uint8_t>(s_Random()));
        bytes->insert(bytes->begin() + at, more.begin(), more.end());
        break;
    }
    case 4: {
        const size_t at = first + Pick(size), count = std::min<size_t>(1 + Pick(40), bytes->size() - at);
        bytes->erase(bytes->begin() + at, bytes->begin() + at + count);
        break;
    }
    default:
        for (int i = 0; i < 8; i++) {
            (*bytes)[first + Pick(size)] = static_cast<uint8_t>(s_Random());
        }
        break;
    }
}

}  // namespace

void SetGarble(int copies) { s_Copies = std::clamp(copies, 0, 100); }

std::vector<Room::Message> Garble(const Room::Message& message) {
    std::vector<Room::Message> broken;
    for (int i = 0; i < s_Copies; i++) {
        Room::Message copy = message;
        Break(&copy.bytes);
        broken.push_back(std::move(copy));
    }
    return broken;
}

}  // namespace online
}  // namespace pce
