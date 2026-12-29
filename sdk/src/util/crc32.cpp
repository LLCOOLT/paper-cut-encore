// The CRC-32 of zlib and PNG, which the game uses for file and key names.
#include <array>

#include "fs/crc32.h"

namespace {

constexpr std::array<unsigned, 256> MakeTable() {
    std::array<unsigned, 256> table{};
    for (unsigned i = 0; i < 256; i++) {
        unsigned value = i;
        for (int bit = 0; bit < 8; bit++) {
            value = (value & 1) != 0 ? 0xedb88320u ^ (value >> 1) : value >> 1;
        }
        table[i] = value;
    }
    return table;
}

constexpr std::array<unsigned, 256> s_Table = MakeTable();

}  // namespace

extern "C" u32 crc32(u32 crc, const void* data, size_t size) {
    const unsigned char* bytes = reinterpret_cast<const unsigned char*>(data);
    unsigned value = ~crc;
    for (size_t i = 0; i < size; i++) {
        value = s_Table[(value ^ bytes[i]) & 0xff] ^ (value >> 8);
    }
    return ~value;
}
