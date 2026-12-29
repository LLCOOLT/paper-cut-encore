#pragma once
// Made-up files, and damage to them.

#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#include <algorithm>
#include <vector>

#include "pcc/audio.h"

using Bytes = std::vector<uint8_t>;

struct Random {
    uint32_t state = 1;
    /** 0 to below `limit`. */
    uint32_t Get(uint32_t limit) {
        state ^= state << 13;
        state ^= state >> 17;
        state ^= state << 5;
        return state % limit;
    }
};

inline void Put(Bytes* out, uint64_t value, int size, bool isBig) {
    for (int i = 0; i < size; i++) {
        out->push_back(uint8_t(value >> 8 * (isBig ? size - 1 - i : i)));
    }
}

/** A copy with a few bytes changed, most in the first `header` bytes; now and then cut off as well. */
inline Bytes Damage(const Bytes& good, size_t header, Random* random) {
    Bytes bad = good;
    const int changes = 1 + int(random->Get(4));
    for (int i = 0; i < changes; i++) {
        const size_t limit = random->Get(4) != 0 ? std::min(header, bad.size()) : bad.size();
        const uint8_t values[] = {0, 0xFF, 0x7F, 0x80, uint8_t(random->Get(256))};
        bad[random->Get(uint32_t(limit))] = values[random->Get(5)];
    }
    if (random->Get(4) == 0) {
        bad.resize(random->Get(uint32_t(bad.size())));
    }
    return bad;
}

/** The whole of a stream from where it is, read in pieces of `piece` frames; no more than `limit` frames. */
inline std::vector<int16_t> ReadRest(pcc::audio::Stream* stream, size_t piece = 1000, size_t limit = 1 << 22) {
    std::vector<int16_t> all;
    size_t got;
    do {
        const size_t at = all.size();
        all.resize(at + piece * 2);
        got = stream->Read(all.data() + at, piece);
        all.resize(at + got * 2);
    } while (got == piece && all.size() / 2 < limit);
    return all;
}

/** Plays a bit of a file that opened though it is damaged; it must only stay inside its memory. */
inline void Exercise(pcc::audio::Stream* stream) {
    const pcc::audio::StreamInfo info = stream->GetInfo();
    ReadRest(stream, 500, 5000);
    stream->Seek(info.length / 2);
    ReadRest(stream, 77, 1000);
    stream->Seek(info.loopStart);
    ReadRest(stream, 5, 5);
    stream->Seek(info.length - 1);
    ReadRest(stream, 5, 5);
}
