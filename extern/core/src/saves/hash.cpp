#include "hash.h"

#include <stdio.h>
#include <string.h>

#include <algorithm>
#include <vector>

#include "../base/system.h"

namespace pcc {
namespace saves {
namespace {

uint32_t Rotate(uint32_t x, int n) { return (x >> n) | (x << (32 - n)); }

struct CrcTable {
    uint32_t values[256];
    CrcTable() {
        for (uint32_t i = 0; i < 256; i++) {
            uint32_t value = i;
            for (int bit = 0; bit < 8; bit++) {
                value = (value & 1) != 0 ? 0xedb88320 ^ (value >> 1) : value >> 1;
            }
            values[i] = value;
        }
    }
};

}  // namespace

void Sha256::AddBlock(const uint8_t* block) {
    static const uint32_t K[64] = {
        0x428a2f98, 0x71374491, 0xb5c0fbcf, 0xe9b5dba5, 0x3956c25b, 0x59f111f1, 0x923f82a4, 0xab1c5ed5, 0xd807aa98, 0x12835b01,
        0x243185be, 0x550c7dc3, 0x72be5d74, 0x80deb1fe, 0x9bdc06a7, 0xc19bf174, 0xe49b69c1, 0xefbe4786, 0x0fc19dc6, 0x240ca1cc,
        0x2de92c6f, 0x4a7484aa, 0x5cb0a9dc, 0x76f988da, 0x983e5152, 0xa831c66d, 0xb00327c8, 0xbf597fc7, 0xc6e00bf3, 0xd5a79147,
        0x06ca6351, 0x14292967, 0x27b70a85, 0x2e1b2138, 0x4d2c6dfc, 0x53380d13, 0x650a7354, 0x766a0abb, 0x81c2c92e, 0x92722c85,
        0xa2bfe8a1, 0xa81a664b, 0xc24b8b70, 0xc76c51a3, 0xd192e819, 0xd6990624, 0xf40e3585, 0x106aa070, 0x19a4c116, 0x1e376c08,
        0x2748774c, 0x34b0bcb5, 0x391c0cb3, 0x4ed8aa4a, 0x5b9cca4f, 0x682e6ff3, 0x748f82ee, 0x78a5636f, 0x84c87814, 0x8cc70208,
        0x90befffa, 0xa4506ceb, 0xbef9a3f7, 0xc67178f2};
    uint32_t w[64];
    for (int i = 0; i < 16; i++) {
        w[i] = uint32_t(block[i * 4]) << 24 | uint32_t(block[i * 4 + 1]) << 16 | uint32_t(block[i * 4 + 2]) << 8 | block[i * 4 + 3];
    }
    for (int i = 16; i < 64; i++) {
        const uint32_t s0 = Rotate(w[i - 15], 7) ^ Rotate(w[i - 15], 18) ^ (w[i - 15] >> 3);
        const uint32_t s1 = Rotate(w[i - 2], 17) ^ Rotate(w[i - 2], 19) ^ (w[i - 2] >> 10);
        w[i] = w[i - 16] + s0 + w[i - 7] + s1;
    }
    uint32_t v[8];  // a to h
    memcpy(v, state_, sizeof(v));
    for (int i = 0; i < 64; i++) {
        const uint32_t s1 = Rotate(v[4], 6) ^ Rotate(v[4], 11) ^ Rotate(v[4], 25);
        const uint32_t t1 = v[7] + s1 + ((v[4] & v[5]) ^ (~v[4] & v[6])) + K[i] + w[i];
        const uint32_t s0 = Rotate(v[0], 2) ^ Rotate(v[0], 13) ^ Rotate(v[0], 22);
        const uint32_t t2 = s0 + ((v[0] & v[1]) ^ (v[0] & v[2]) ^ (v[1] & v[2]));
        memmove(v + 1, v, 7 * sizeof(v[0]));
        v[4] += t1;
        v[0] = t1 + t2;
    }
    for (int i = 0; i < 8; i++) {
        state_[i] += v[i];
    }
}

void Sha256::Add(const void* data, size_t size) {
    const uint8_t* bytes = static_cast<const uint8_t*>(data);
    total_ += size;
    while (size > 0) {
        const size_t part = std::min(size, sizeof(rest_) - restSize_);
        memcpy(rest_ + restSize_, bytes, part);
        restSize_ += part;
        bytes += part;
        size -= part;
        if (restSize_ == sizeof(rest_)) {
            AddBlock(rest_);
            restSize_ = 0;
        }
    }
}

std::string Sha256::GetHex() {
    const uint64_t bits = total_ * 8;
    const uint8_t one = 0x80, zero = 0;
    Add(&one, 1);
    while (restSize_ != 56) {
        Add(&zero, 1);
    }
    uint8_t length[8];
    for (int i = 0; i < 8; i++) {
        length[i] = uint8_t(bits >> (56 - i * 8));
    }
    Add(length, sizeof(length));
    char hex[65];
    for (int i = 0; i < 8; i++) {
        snprintf(hex + i * 8, 9, "%08x", unsigned(state_[i]));
    }
    return std::string(hex, 64);
}

std::string HashFile(const std::string& path) {
    FILE* file = OpenFile(path, "rb");
    if (file == nullptr) {
        return std::string();
    }
    Sha256 hash;
    std::vector<char> piece(1 << 17);
    for (size_t got; (got = fread(piece.data(), 1, piece.size(), file)) > 0;) {
        hash.Add(piece.data(), got);
    }
    const bool ok = ferror(file) == 0;
    fclose(file);
    return ok ? hash.GetHex() : std::string();
}

uint32_t AddCrc32(uint32_t crc, const void* data, size_t size) {
    static const CrcTable TABLE;
    const uint8_t* bytes = static_cast<const uint8_t*>(data);
    crc = ~crc;
    for (size_t i = 0; i < size; i++) {
        crc = TABLE.values[(crc ^ bytes[i]) & 0xff] ^ (crc >> 8);
    }
    return ~crc;
}

}  // namespace saves
}  // namespace pcc
