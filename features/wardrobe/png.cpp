#include "png.h"

#include <stdlib.h>
#include <string.h>

#include <algorithm>
#include <fstream>
#include <iterator>

namespace pce {
namespace png {
namespace {

typedef std::vector<uint8_t> Bytes;

const uint8_t SIGNATURE[8] = {0x89, 'P', 'N', 'G', '\r', '\n', 0x1a, '\n'};
const int SIZE_MAX_PICTURE = 8192;

uint32_t ReadNumber(const uint8_t* at) { return uint32_t(at[0]) << 24 | at[1] << 16 | at[2] << 8 | at[3]; }

/** Unpacks "deflate" data (RFC 1951). Everything it reads is checked, since the file can be anything. */
class Unpacker {
public:
    Unpacker(const Bytes& data, size_t start, size_t limit) : m_Data(data), m_At(start), m_Limit(limit) {}

    bool run(Bytes* out) {
        for (bool isLast = false; !isLast;) {
            isLast = take(1) != 0;
            const int kind = take(2);
            const bool isRead = kind == 0 ? copy(out) : kind == 1 ? readFixed(out) : kind == 2 && readOwn(out);
            if (!isRead || m_IsOver) {
                return false;
            }
        }
        return true;
    }

private:
    /** The codes of one alphabet: how many there are of each length, and the symbols in the order of their codes. */
    struct Codes {
        uint16_t counts[16];
        uint16_t symbols[288];

        void set(const uint8_t* lengths, int count) {
            memset(counts, 0, sizeof(counts));
            for (int i = 0; i < count; i++) {
                counts[lengths[i]]++;
            }
            counts[0] = 0;
            uint16_t starts[16] = {};
            for (int i = 1; i < 16; i++) {
                starts[i] = static_cast<uint16_t>(starts[i - 1] + counts[i - 1]);
            }
            for (int i = 0; i < count; i++) {
                if (lengths[i] != 0) {
                    symbols[starts[lengths[i]]++] = static_cast<uint16_t>(i);
                }
            }
        }
    };

    int take(int count) {
        while (m_BitCount < count) {
            if (m_At >= m_Data.size()) {
                m_IsOver = true;
                return 0;
            }
            m_Bits |= uint32_t(m_Data[m_At++]) << m_BitCount;
            m_BitCount += 8;
        }
        const int value = static_cast<int>(m_Bits & ((1u << count) - 1));
        m_Bits >>= count;
        m_BitCount -= count;
        return value;
    }

    /** The next symbol, or -1. */
    int decode(const Codes& codes) {
        int code = 0, first = 0, index = 0;
        for (int length = 1; length < 16; length++) {
            code |= take(1);
            const int count = codes.counts[length];
            if (code - first < count) {
                return m_IsOver ? -1 : codes.symbols[index + code - first];
            }
            index += count;
            first = (first + count) << 1;
            code <<= 1;
        }
        return -1;
    }

    bool copy(Bytes* out) {
        m_Bits = 0;
        m_BitCount = 0;
        if (m_At + 4 > m_Data.size()) {
            return false;
        }
        const size_t length = m_Data[m_At] | m_Data[m_At + 1] << 8;
        m_At += 4;
        if (m_At + length > m_Data.size() || out->size() + length > m_Limit) {
            return false;
        }
        out->insert(out->end(), m_Data.begin() + static_cast<ptrdiff_t>(m_At), m_Data.begin() + static_cast<ptrdiff_t>(m_At + length));
        m_At += length;
        return true;
    }

    bool readFixed(Bytes* out) {
        uint8_t lengths[288];
        for (int i = 0; i < 288; i++) {
            lengths[i] = i < 144 ? 8 : i < 256 ? 9 : i < 280 ? 7 : 8;
        }
        Codes values, distances;
        values.set(lengths, 288);
        memset(lengths, 5, 30);
        distances.set(lengths, 30);
        return readCodes(values, distances, out);
    }

    bool readOwn(Bytes* out) {
        static const uint8_t ORDER[19] = {16, 17, 18, 0, 8, 7, 9, 6, 10, 5, 11, 4, 12, 3, 13, 2, 14, 1, 15};
        const int valueCount = take(5) + 257, distanceCount = take(5) + 1, lengthCount = take(4) + 4;
        if (valueCount > 286 || distanceCount > 30) {
            return false;
        }
        uint8_t lengths[286 + 30] = {};
        for (int i = 0; i < lengthCount; i++) {
            lengths[ORDER[i]] = static_cast<uint8_t>(take(3));
        }
        Codes own;
        own.set(lengths, 19);
        memset(lengths, 0, sizeof(lengths));
        for (int i = 0; i < valueCount + distanceCount;) {
            const int symbol = decode(own);
            if (symbol < 0 || (symbol == 16 && i == 0)) {
                return false;
            }
            if (symbol < 16) {
                lengths[i++] = static_cast<uint8_t>(symbol);
                continue;
            }
            const uint8_t repeated = symbol == 16 ? lengths[i - 1] : 0;
            int count = symbol == 16 ? 3 + take(2) : symbol == 17 ? 3 + take(3) : 11 + take(7);
            if (i + count > valueCount + distanceCount) {
                return false;
            }
            while (count-- > 0) {
                lengths[i++] = repeated;
            }
        }
        Codes values, distances;
        values.set(lengths, valueCount);
        distances.set(lengths + valueCount, distanceCount);
        return readCodes(values, distances, out);
    }

    bool readCodes(const Codes& values, const Codes& distances, Bytes* out) {
        static const uint16_t LENGTHS[29] = {3,  4,  5,  6,  7,  8,  9,  10, 11,  13,  15,  17,  19,  23, 27,
                                             31, 35, 43, 51, 59, 67, 83, 99, 115, 131, 163, 195, 227, 258};
        static const uint8_t LENGTH_BITS[29] = {0, 0, 0, 0, 0, 0, 0, 0, 1, 1, 1, 1, 2, 2, 2, 2, 3, 3, 3, 3, 4, 4, 4, 4, 5, 5, 5, 5, 0};
        static const uint16_t DISTANCES[30] = {1,   2,   3,   4,   5,   7,    9,    13,   17,   25,   33,   49,   65,    97,    129,
                                               193, 257, 385, 513, 769, 1025, 1537, 2049, 3073, 4097, 6145, 8193, 12289, 16385, 24577};
        for (;;) {
            const int symbol = decode(values);
            if (symbol == 256) {
                return true;
            }
            if (symbol < 0 || symbol > 285) {
                return false;
            }
            if (symbol < 256) {
                if (out->size() >= m_Limit) {
                    return false;
                }
                out->push_back(static_cast<uint8_t>(symbol));
                continue;
            }
            const size_t length = LENGTHS[symbol - 257] + static_cast<size_t>(take(LENGTH_BITS[symbol - 257]));
            const int place = decode(distances);
            if (place < 0 || place > 29) {
                return false;
            }
            const size_t distance = DISTANCES[place] + static_cast<size_t>(take(place < 4 ? 0 : place / 2 - 1));
            if (distance > out->size() || out->size() + length > m_Limit) {
                return false;
            }
            for (size_t i = 0; i < length; i++) {
                out->push_back((*out)[out->size() - distance]);
            }
        }
    }

    const Bytes& m_Data;
    size_t m_At, m_Limit;
    uint32_t m_Bits = 0;
    int m_BitCount = 0;
    bool m_IsOver = false;
};

/** Undoes what was done to the rows to make them pack better. Each has a byte in front that says what. */
bool Unfilter(Bytes* rows, size_t rowSize, int height, size_t pixelSize) {
    for (int y = 0; y < height; y++) {
        uint8_t* row = rows->data() + y * (rowSize + 1) + 1;
        const uint8_t* above = y > 0 ? row - rowSize - 1 : nullptr;
        const int kind = row[-1];
        if (kind > 4) {
            return false;
        }
        for (size_t x = 0; x < rowSize; x++) {
            const int left = x >= pixelSize ? row[x - pixelSize] : 0, up = above != nullptr ? above[x] : 0;
            const int corner = above != nullptr && x >= pixelSize ? above[x - pixelSize] : 0;
            int guess = kind == 1 ? left : kind == 2 ? up : kind == 3 ? (left + up) / 2 : 0;
            if (kind == 4) {
                const int toLeft = abs(up - corner), toUp = abs(left - corner), toCorner = abs(left + up - 2 * corner);
                guess = toLeft <= toUp && toLeft <= toCorner ? left : toUp <= toCorner ? up : corner;
            }
            row[x] = static_cast<uint8_t>(row[x] + guess);
        }
    }
    return true;
}

uint32_t GetCheck(const uint8_t* data, size_t size) {
    uint32_t check = 0xffffffff;
    for (size_t i = 0; i < size; i++) {
        check ^= data[i];
        for (int bit = 0; bit < 8; bit++) {
            check = check >> 1 ^ (0xedb88320 & (0 - (check & 1)));
        }
    }
    return ~check;
}

void PutNumber(Bytes* out, uint32_t number) {
    for (int shift = 24; shift >= 0; shift -= 8) {
        out->push_back(static_cast<uint8_t>(number >> shift));
    }
}

void PutChunk(Bytes* out, const char* name, const Bytes& content) {
    PutNumber(out, static_cast<uint32_t>(content.size()));
    const size_t start = out->size();
    out->insert(out->end(), name, name + 4);
    out->insert(out->end(), content.begin(), content.end());
    PutNumber(out, GetCheck(out->data() + start, out->size() - start));
}

}  // namespace

bool Read(const std::filesystem::path& file, Picture* picture) {
    std::ifstream stream(file, std::ios::binary);
    const Bytes data((std::istreambuf_iterator<char>(stream)), std::istreambuf_iterator<char>());
    if (data.size() < 8 || memcmp(data.data(), SIGNATURE, 8) != 0) {
        return false;
    }
    int width = 0, height = 0, bits = 0, kind = -1;
    Bytes packed, palette, clearness;
    for (size_t at = 8; at + 12 <= data.size();) {
        const size_t size = ReadNumber(&data[at]);
        const uint8_t* name = &data[at + 4];
        const uint8_t* content = name + 4;
        if (size > data.size() - at - 12) {
            return false;
        }
        if (memcmp(name, "IHDR", 4) == 0 && size >= 13) {
            if (ReadNumber(content) > SIZE_MAX_PICTURE || ReadNumber(content + 4) > SIZE_MAX_PICTURE || content[12] != 0) {
                return false;
            }
            width = static_cast<int>(ReadNumber(content));
            height = static_cast<int>(ReadNumber(content + 4));
            bits = content[8];
            kind = content[9];
        } else if (memcmp(name, "PLTE", 4) == 0) {
            palette.assign(content, content + size);
        } else if (memcmp(name, "tRNS", 4) == 0) {
            clearness.assign(content, content + size);
        } else if (memcmp(name, "IDAT", 4) == 0) {
            packed.insert(packed.end(), content, content + size);
        }
        at += size + 12;
    }
    // Grey, colour, palette, grey with alpha, colour with alpha.
    const int channels = kind == 0 || kind == 3 ? 1 : kind == 2 ? 3 : kind == 4 ? 2 : kind == 6 ? 4 : 0;
    const bool isSmall = (kind == 0 || kind == 3) && (bits == 1 || bits == 2 || bits == 4);
    if (width == 0 || height == 0 || channels == 0 || (bits != 8 && !isSmall)) {
        return false;
    }
    const size_t rowSize = (static_cast<size_t>(width) * channels * bits + 7) / 8, whole = (rowSize + 1) * height;
    Bytes rows;
    rows.reserve(whole);
    if (!Unpacker(packed, 2, whole).run(&rows) || rows.size() != whole || !Unfilter(&rows, rowSize, height, std::max(channels * bits / 8, 1))) {
        return false;
    }
    picture->width = width;
    picture->height = height;
    picture->pixels.assign(static_cast<size_t>(width) * height * 4, 255);
    for (int y = 0; y < height; y++) {
        const uint8_t* row = rows.data() + y * (rowSize + 1) + 1;
        for (int x = 0; x < width; x++) {
            uint8_t* pixel = &picture->pixels[(static_cast<size_t>(y) * width + x) * 4];
            const uint8_t* from = row + x * channels;
            if (kind == 3 || kind == 0) {
                const int value = row[x * bits / 8] >> (8 - bits - x * bits % 8) & ((1 << bits) - 1);
                if (kind == 0) {
                    memset(pixel, value * 255 / ((1 << bits) - 1), 3);
                } else if (static_cast<size_t>(value) * 3 + 2 < palette.size()) {
                    memcpy(pixel, &palette[value * 3], 3);
                    pixel[3] = static_cast<size_t>(value) < clearness.size() ? clearness[value] : 255;
                }
            } else if (kind == 4) {
                memset(pixel, from[0], 3);
                pixel[3] = from[1];
            } else {
                memcpy(pixel, from, channels);
            }
        }
    }
    return true;
}

bool Write(const std::filesystem::path& file, const Picture& picture) {
    const size_t rowSize = static_cast<size_t>(picture.width) * 4;
    Bytes rows;
    for (int y = 0; y < picture.height; y++) {
        rows.push_back(0);
        rows.insert(rows.end(), picture.pixels.begin() + static_cast<ptrdiff_t>(y * rowSize),
                    picture.pixels.begin() + static_cast<ptrdiff_t>((y + 1) * rowSize));
    }
    Bytes packed = {0x78, 0x01};
    for (size_t at = 0; at < rows.size();) {
        const size_t size = std::min<size_t>(rows.size() - at, 0xffff);
        packed.push_back(at + size == rows.size());
        for (const size_t number : {size, ~size}) {
            packed.push_back(static_cast<uint8_t>(number));
            packed.push_back(static_cast<uint8_t>(number >> 8));
        }
        packed.insert(packed.end(), rows.begin() + static_cast<ptrdiff_t>(at), rows.begin() + static_cast<ptrdiff_t>(at + size));
        at += size;
    }
    uint32_t low = 1, high = 0;
    for (const uint8_t byte : rows) {
        low = (low + byte) % 65521;
        high = (high + low) % 65521;
    }
    PutNumber(&packed, high << 16 | low);

    Bytes header, out(SIGNATURE, SIGNATURE + 8);
    PutNumber(&header, static_cast<uint32_t>(picture.width));
    PutNumber(&header, static_cast<uint32_t>(picture.height));
    header.insert(header.end(), {8, 6, 0, 0, 0});
    PutChunk(&out, "IHDR", header);
    PutChunk(&out, "IDAT", packed);
    PutChunk(&out, "IEND", {});
    std::ofstream stream(file, std::ios::binary);
    stream.write(reinterpret_cast<const char*>(out.data()), static_cast<std::streamsize>(out.size()));
    return stream.good();
}

}  // namespace png
}  // namespace pce
