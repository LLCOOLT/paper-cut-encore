#include <string.h>

#include "zip.h"

namespace pcc {
namespace {

const int MAX_LENGTH = 15;  // of a code, in bits

/** The input as bits, the lowest of each byte first. Past its end come zeros, and IsPast says so. */
class Bits {
public:
    Bits(const uint8_t* data, size_t size) : mAt(data), mEnd(data + size) {}

    /** At least 57 bits are ready after it: enough for a length, a distance and their extra bits. */
    void Fill() {
        while (mCount <= 56) {
            if (mAt < mEnd) {
                mBits |= uint64_t(*mAt++) << mCount;
            } else {
                mPadding += 8;
            }
            mCount += 8;
        }
    }
    uint32_t Peek(int count) const { return uint32_t(mBits & ((uint64_t(1) << count) - 1)); }
    void Drop(int count) {
        mBits >>= count;
        mCount -= count;
    }
    uint32_t Take(int count) {
        const uint32_t value = Peek(count);
        Drop(count);
        return value;
    }
    bool IsPast() const { return mCount < mPadding; }

    /** Copies `size` whole bytes from the next byte on. */
    bool Copy(uint8_t* out, size_t size) {
        if (IsPast()) {
            return false;
        }
        mAt -= (mCount - mPadding) / 8;  // (those already in mBits; a begun byte is skipped)
        mBits = 0;
        mCount = 0;
        mPadding = 0;
        if (size > size_t(mEnd - mAt)) {
            return false;
        }
        if (size > 0) {
            memcpy(out, mAt, size);
        }
        mAt += size;
        return true;
    }

private:
    const uint8_t *mAt, *mEnd;
    uint64_t mBits = 0;
    int mCount = 0;    // of the bits in mBits
    int mPadding = 0;  // of those, the zeros past the end
};

/** A Huffman code, as a table by the next bits of the input. */
class Code {
public:
    /** `lengths`: each symbol's in bits, 0 for one that doesn't occur. False: more codes than their lengths allow. */
    bool Set(const uint8_t* lengths, int symbols) {
        int counts[MAX_LENGTH + 1] = {};
        for (int i = 0; i < symbols; i++) {
            counts[lengths[i]]++;
        }
        counts[0] = 0;
        mBits = MAX_LENGTH;
        while (mBits > 1 && counts[mBits] == 0) {
            mBits--;
        }
        uint32_t next[MAX_LENGTH + 2] = {};
        for (int length = 1; length <= MAX_LENGTH; length++) {
            if (next[length] + uint32_t(counts[length]) > (1u << length)) {
                return false;
            }
            next[length + 1] = (next[length] + uint32_t(counts[length])) << 1;
        }
        mTable.assign(size_t(1) << mBits, 0);
        for (int symbol = 0; symbol < symbols; symbol++) {
            const int length = lengths[symbol];
            if (length == 0) {
                continue;
            }
            // the code comes with its highest bit first, everything else with its lowest: turned round for the table
            uint32_t code = next[length]++, turned = 0;
            for (int i = 0; i < length; i++) {
                turned |= ((code >> i) & 1) << (length - 1 - i);
            }
            for (size_t at = turned; at < mTable.size(); at += size_t(1) << length) {
                mTable[at] = uint16_t(symbol << 4 | length);
            }
        }
        return true;
    }

    /** The next symbol; -1: the bits are no code. */
    int Read(Bits* bits) const {
        const uint16_t entry = mTable[bits->Peek(mBits)];
        bits->Drop(entry & 15);
        return entry != 0 ? entry >> 4 : -1;
    }

private:
    std::vector<uint16_t> mTable;  // symbol << 4 | length; 0: no code
    int mBits = 1;
};

/** The two codes that a block with codes of its own begins with. */
bool ReadCodes(Bits* bits, Code* literals, Code* distances) {
    static const uint8_t ORDER[19] = {16, 17, 18, 0, 8, 7, 9, 6, 10, 5, 11, 4, 12, 3, 13, 2, 14, 1, 15};
    bits->Fill();
    const int literalCount = int(bits->Take(5)) + 257, distanceCount = int(bits->Take(5)) + 1;
    const int lengthCount = int(bits->Take(4)) + 4;
    if (literalCount > 286 || distanceCount > 30) {
        return false;
    }
    uint8_t lengths[286 + 30] = {};
    for (int i = 0; i < lengthCount; i++) {
        bits->Fill();
        lengths[ORDER[i]] = uint8_t(bits->Take(3));
    }
    Code code;
    if (!code.Set(lengths, 19)) {
        return false;
    }
    memset(lengths, 0, sizeof(lengths));
    for (int i = 0; i < literalCount + distanceCount;) {
        bits->Fill();
        const int symbol = code.Read(bits);
        if (symbol < 0) {
            return false;
        }
        if (symbol < 16) {
            lengths[i++] = uint8_t(symbol);
            continue;
        }
        if (symbol == 16 && i == 0) {
            return false;
        }
        const uint8_t value = symbol == 16 ? lengths[i - 1] : 0;
        const int repeat = symbol == 16 ? 3 + int(bits->Take(2)) : symbol == 17 ? 3 + int(bits->Take(3)) : 11 + int(bits->Take(7));
        if (repeat > literalCount + distanceCount - i) {
            return false;
        }
        memset(lengths + i, value, size_t(repeat));
        i += repeat;
    }
    return literals->Set(lengths, literalCount) && distances->Set(lengths + literalCount, distanceCount);
}

/** The codes of a block that brings none. */
void SetFixedCodes(Code* literals, Code* distances) {
    uint8_t lengths[288];
    for (int i = 0; i < 288; i++) {
        lengths[i] = i < 144 ? 8 : i < 256 ? 9 : i < 280 ? 7 : 8;
    }
    literals->Set(lengths, 288);
    memset(lengths, 5, 30);
    distances->Set(lengths, 30);
}

/** One block's bytes, from out[*at] on. */
bool ReadBlock(Bits* bits, const Code& literals, const Code& distances, uint8_t* out, size_t size, size_t* at) {
    static const uint16_t LENGTHS[29] = {3,  4,  5,  6,  7,  8,  9,  10, 11,  13,  15,  17,  19,  23, 27,
                                         31, 35, 43, 51, 59, 67, 83, 99, 115, 131, 163, 195, 227, 258};
    static const uint8_t LENGTH_BITS[29] = {0, 0, 0, 0, 0, 0, 0, 0, 1, 1, 1, 1, 2, 2, 2, 2, 3, 3, 3, 3, 4, 4, 4, 4, 5, 5, 5, 5, 0};
    static const uint16_t DISTANCES[30] = {1,   2,   3,   4,   5,   7,    9,    13,   17,   25,   33,   49,   65,    97,    129,
                                           193, 257, 385, 513, 769, 1025, 1537, 2049, 3073, 4097, 6145, 8193, 12289, 16385, 24577};
    static const uint8_t DISTANCE_BITS[30] = {0, 0, 0, 0, 1, 1, 2, 2,  3,  3,  4,  4,  5,  5,  6,
                                              6, 7, 7, 8, 8, 9, 9, 10, 10, 11, 11, 12, 12, 13, 13};
    for (;;) {
        bits->Fill();
        const int symbol = literals.Read(bits);
        if (symbol < 0 || bits->IsPast()) {
            return false;
        }
        if (symbol < 256) {
            if (*at == size) {
                return false;
            }
            out[(*at)++] = uint8_t(symbol);
            continue;
        }
        if (symbol == 256) {
            return true;
        }
        if (symbol > 285) {
            return false;
        }
        const size_t length = LENGTHS[symbol - 257] + bits->Take(LENGTH_BITS[symbol - 257]);
        const int far = distances.Read(bits);
        if (far < 0 || far > 29) {
            return false;
        }
        const size_t distance = DISTANCES[far] + bits->Take(DISTANCE_BITS[far]);
        if (bits->IsPast() || distance > *at || length > size - *at) {
            return false;
        }
        for (size_t i = 0; i < length; i++, (*at)++) {  // (byte by byte: the two may overlap)
            out[*at] = out[*at - distance];
        }
    }
}

}  // namespace

bool Inflate(const uint8_t* data, size_t dataSize, uint8_t* out, size_t size) {
    Bits bits(data, dataSize);
    Code literals, distances;
    size_t at = 0;
    for (bool isLast = false; !isLast;) {
        bits.Fill();
        isLast = bits.Take(1) != 0;
        const uint32_t kind = bits.Take(2);
        if (kind == 0) {
            uint8_t head[4];
            if (!bits.Copy(head, 4)) {
                return false;
            }
            const size_t length = size_t(head[0] | head[1] << 8);
            if ((length ^ size_t(head[2] | head[3] << 8)) != 0xFFFF || length > size - at || !bits.Copy(out + at, length)) {
                return false;
            }
            at += length;
            continue;
        }
        if (kind == 1) {
            SetFixedCodes(&literals, &distances);
        } else if (kind == 3 || !ReadCodes(&bits, &literals, &distances)) {
            return false;
        }
        if (!ReadBlock(&bits, literals, distances, out, size, &at)) {
            return false;
        }
    }
    return at == size && !bits.IsPast();
}

uint32_t GetCrc32(const uint8_t* data, size_t size) {
    static const std::vector<uint32_t> TABLE = [] {
        std::vector<uint32_t> table(256);
        for (uint32_t i = 0; i < 256; i++) {
            uint32_t value = i;
            for (int bit = 0; bit < 8; bit++) {
                value = (value & 1) != 0 ? 0xEDB88320 ^ (value >> 1) : value >> 1;
            }
            table[i] = value;
        }
        return table;
    }();
    uint32_t crc = 0xFFFFFFFF;
    for (size_t i = 0; i < size; i++) {
        crc = TABLE[(crc ^ data[i]) & 0xFF] ^ (crc >> 8);
    }
    return ~crc;
}

}  // namespace pcc
