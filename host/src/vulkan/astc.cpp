#include "astc.h"

#include <string.h>

#include <algorithm>

namespace pce {
namespace vk {

namespace {

/** A block's 128 bits, the first bit lowest. */
struct Bits {
    uint64_t low;
    uint64_t high;

    /** Up to 32 bits from `position`; those past the end are zero. */
    uint32_t Get(int position, int count) const {
        if (count == 0 || position >= 128) {
            return 0;
        }
        uint64_t value;
        if (position >= 64) {
            value = high >> (position - 64);
        } else if (position == 0) {
            value = low;
        } else {
            value = low >> position | high << (64 - position);
        }
        return static_cast<uint32_t>(value & ((1ull << count) - 1));
    }
};

uint64_t Reverse(uint64_t v) {
    v = (v >> 1 & 0x5555555555555555ull) | (v & 0x5555555555555555ull) << 1;
    v = (v >> 2 & 0x3333333333333333ull) | (v & 0x3333333333333333ull) << 2;
    v = (v >> 4 & 0x0f0f0f0f0f0f0f0full) | (v & 0x0f0f0f0f0f0f0f0full) << 4;
    return __builtin_bswap64(v);
}

/** The ranges a sequence of integers can be stored in: a number of bits, with a base-3 or base-5 digit on top. */
struct Range {
    uint8_t trits;
    uint8_t quints;
    uint8_t bits;
};
const Range RANGES[21] = {{0, 0, 1}, {1, 0, 0}, {0, 0, 2}, {0, 1, 0}, {1, 0, 1}, {0, 0, 3}, {0, 1, 1},
                          {1, 0, 2}, {0, 0, 4}, {0, 1, 2}, {1, 0, 3}, {0, 0, 5}, {0, 1, 3}, {1, 0, 4},
                          {0, 0, 6}, {0, 1, 4}, {1, 0, 5}, {0, 0, 7}, {0, 1, 5}, {1, 0, 6}, {0, 0, 8}};

int SequenceBits(int range, int count) {
    const Range& r = RANGES[range];
    int bits = r.bits * count;
    if (r.trits != 0) {
        bits += (8 * count + 4) / 5;
    }
    if (r.quints != 0) {
        bits += (7 * count + 2) / 3;
    }
    return bits;
}

/** A stored integer: its plain bits and its digit. */
struct Value {
    uint8_t bits;
    uint8_t digit;
};

void DecodeSequence(const Bits& data, int position, int range, int count, Value* out) {
    const Range& r = RANGES[range];
    const int n = r.bits;
    if (r.trits != 0) {
        for (int i = 0; i < count; i += 5) {
            uint32_t m[5];
            uint32_t t = 0;
            static const uint8_t size[5] = {2, 2, 1, 2, 1}, shift[5] = {0, 2, 4, 5, 7};
            for (int j = 0; j < 5; j++) {
                bool present = i + j < count;
                m[j] = present ? data.Get(position, n) : 0;
                position += present ? n : 0;
                t |= present ? data.Get(position, size[j]) << shift[j] : 0;
                position += present ? size[j] : 0;
            }
            uint32_t d[5], c;
            if ((t >> 2 & 7) == 7) {
                c = (t >> 5 & 7) << 2 | (t & 3);
                d[4] = d[3] = 2;
            } else {
                c = t & 0x1f;
                if ((t >> 5 & 3) == 3) {
                    d[4] = 2;
                    d[3] = t >> 7 & 1;
                } else {
                    d[4] = t >> 7 & 1;
                    d[3] = t >> 5 & 3;
                }
            }
            if ((c & 3) == 3) {
                d[2] = 2;
                d[1] = c >> 4 & 1;
                d[0] = (c >> 3 & 1) << 1 | ((c >> 2 & 1) & ~(c >> 3 & 1));
            } else if ((c >> 2 & 3) == 3) {
                d[2] = 2;
                d[1] = 2;
                d[0] = c & 3;
            } else {
                d[2] = c >> 4 & 1;
                d[1] = c >> 2 & 3;
                d[0] = (c >> 1 & 1) << 1 | ((c & 1) & ~(c >> 1 & 1));
            }
            for (int j = 0; j < 5 && i + j < count; j++) {
                out[i + j] = {static_cast<uint8_t>(m[j]), static_cast<uint8_t>(d[j])};
            }
        }
    } else if (r.quints != 0) {
        for (int i = 0; i < count; i += 3) {
            uint32_t m[3];
            uint32_t q = 0;
            static const uint8_t size[3] = {3, 2, 2}, shift[3] = {0, 3, 5};
            for (int j = 0; j < 3; j++) {
                bool present = i + j < count;
                m[j] = present ? data.Get(position, n) : 0;
                position += present ? n : 0;
                q |= present ? data.Get(position, size[j]) << shift[j] : 0;
                position += present ? size[j] : 0;
            }
            uint32_t d[3], c;
            if ((q >> 1 & 3) == 3 && (q >> 5 & 3) == 0) {
                uint32_t q0 = q & 1;
                d[2] = q0 << 2 | ((q >> 4 & 1) & ~q0) << 1 | ((q >> 3 & 1) & ~q0);
                d[1] = d[0] = 4;
            } else {
                if ((q >> 1 & 3) == 3) {
                    d[2] = 4;
                    c = (q >> 3 & 3) << 3 | (~(q >> 5) & 3) << 1 | (q & 1);
                } else {
                    d[2] = q >> 5 & 3;
                    c = q & 0x1f;
                }
                if ((c & 7) == 5) {
                    d[1] = 4;
                    d[0] = c >> 3 & 3;
                } else {
                    d[1] = c >> 3 & 3;
                    d[0] = c & 7;
                }
            }
            for (int j = 0; j < 3 && i + j < count; j++) {
                out[i + j] = {static_cast<uint8_t>(m[j]), static_cast<uint8_t>(d[j])};
            }
        }
    } else {
        for (int i = 0; i < count; i++) {
            out[i] = {static_cast<uint8_t>(data.Get(position, n)), 0};
            position += n;
        }
    }
}

/** Repeats the `bits` bits of `value` to fill `width` bits. */
uint32_t Replicate(uint32_t value, int bits, int width) {
    uint32_t result = 0;
    for (int at = width - bits;; at -= bits) {
        if (at <= 0) {
            return result | value >> -at;
        }
        result |= value << at;
    }
}

/** An end point value, 0 to 255. */
int UnquantizeColor(int range, Value v) {
    const Range& r = RANGES[range];
    if (r.trits == 0 && r.quints == 0) {
        return static_cast<int>(Replicate(v.bits, r.bits, 8));
    }
    uint32_t a = (v.bits & 1) != 0 ? 0x1ff : 0;
    uint32_t x = v.bits >> 1;  // the bits above the lowest
    uint32_t b = 0, c = 0;
    if (r.trits != 0) {
        switch (r.bits) {
        case 1: c = 204; break;
        case 2: c = 93; b = x << 8 | x << 4 | x << 2 | x << 1; break;
        case 3: c = 44; b = x << 7 | x << 2 | x; break;
        case 4: c = 22; b = x << 6 | x; break;
        case 5: c = 11; b = x << 5 | x >> 2; break;
        case 6: c = 5; b = x << 4 | x >> 4; break;
        }
    } else {
        switch (r.bits) {
        case 1: c = 113; break;
        case 2: c = 54; b = x << 8 | x << 3 | x << 2; break;
        case 3: c = 26; b = x << 7 | x << 1 | x >> 1; break;
        case 4: c = 13; b = x << 6 | x >> 1; break;
        case 5: c = 6; b = x << 5 | x >> 3; break;
        }
    }
    uint32_t t = (v.digit * c + b) ^ a;
    return static_cast<int>((a & 0x80) | t >> 2);
}

/** A weight, 0 to 64. */
int UnquantizeWeight(int range, Value v) {
    const Range& r = RANGES[range];
    int t;
    if (r.trits == 0 && r.quints == 0) {
        t = static_cast<int>(Replicate(v.bits, r.bits, 6));
    } else if (r.bits == 0) {
        static const uint8_t three[3] = {0, 32, 63}, five[5] = {0, 16, 32, 47, 63};
        t = r.trits != 0 ? three[v.digit] : five[v.digit];
    } else {
        uint32_t a = (v.bits & 1) != 0 ? 0x7f : 0;
        uint32_t x = v.bits >> 1;
        uint32_t b = 0, c = 0;
        if (r.trits != 0) {
            switch (r.bits) {
            case 1: c = 50; break;
            case 2: c = 23; b = x << 6 | x << 2 | x; break;
            case 3: c = 11; b = x << 5 | x; break;
            }
        } else {
            switch (r.bits) {
            case 1: c = 28; break;
            case 2: c = 13; b = x << 6 | x << 1; break;
            }
        }
        uint32_t value = (v.digit * c + b) ^ a;
        t = static_cast<int>((a & 0x20) | value >> 2);
    }
    return t > 32 ? t + 1 : t;
}

struct Color {
    int c[4];
};

Color Clamped(int r, int g, int b, int a) {
    auto clamp = [](int v) { return std::min(std::max(v, 0), 255); };
    return {{clamp(r), clamp(g), clamp(b), clamp(a)}};
}
Color BlueContract(int r, int g, int b, int a) { return Clamped((r + b) >> 1, (g + b) >> 1, b, a); }

void BitTransferSigned(int& a, int& b) {
    b = b >> 1 | (a & 0x80);
    a = a >> 1 & 0x3f;
    if ((a & 0x20) != 0) {
        a -= 0x40;
    }
}

/** The two end points for `mode`; false for the modes with a high dynamic range. */
bool DecodeEndpoints(int mode, const int* in, Color* low, Color* high) {
    int v[8] = {};
    memcpy(v, in, sizeof(int) * ((mode >> 2) * 2 + 2));
    switch (mode) {
    case 0:
        *low = Clamped(v[0], v[0], v[0], 255);
        *high = Clamped(v[1], v[1], v[1], 255);
        return true;
    case 1: {
        int l0 = v[0] >> 2 | (v[1] & 0xc0);
        int l1 = std::min(l0 + (v[1] & 0x3f), 255);
        *low = Clamped(l0, l0, l0, 255);
        *high = Clamped(l1, l1, l1, 255);
        return true;
    }
    case 4:
        *low = Clamped(v[0], v[0], v[0], v[2]);
        *high = Clamped(v[1], v[1], v[1], v[3]);
        return true;
    case 5:
        BitTransferSigned(v[1], v[0]);
        BitTransferSigned(v[3], v[2]);
        *low = Clamped(v[0], v[0], v[0], v[2]);
        *high = Clamped(v[0] + v[1], v[0] + v[1], v[0] + v[1], v[2] + v[3]);
        return true;
    case 6:
    case 10:
        *low = Clamped(v[0] * v[3] >> 8, v[1] * v[3] >> 8, v[2] * v[3] >> 8, mode == 10 ? v[4] : 255);
        *high = Clamped(v[0], v[1], v[2], mode == 10 ? v[5] : 255);
        return true;
    case 8:
    case 12: {
        int a0 = mode == 12 ? v[6] : 255;
        int a1 = mode == 12 ? v[7] : 255;
        if (v[1] + v[3] + v[5] >= v[0] + v[2] + v[4]) {
            *low = Clamped(v[0], v[2], v[4], a0);
            *high = Clamped(v[1], v[3], v[5], a1);
        } else {
            *low = BlueContract(v[1], v[3], v[5], a1);
            *high = BlueContract(v[0], v[2], v[4], a0);
        }
        return true;
    }
    case 9:
    case 13: {
        BitTransferSigned(v[1], v[0]);
        BitTransferSigned(v[3], v[2]);
        BitTransferSigned(v[5], v[4]);
        int a0 = 255, a1 = 255;
        if (mode == 13) {
            BitTransferSigned(v[7], v[6]);
            a0 = v[6];
            a1 = v[6] + v[7];
        }
        if (v[1] + v[3] + v[5] >= 0) {
            *low = Clamped(v[0], v[2], v[4], a0);
            *high = Clamped(v[0] + v[1], v[2] + v[3], v[4] + v[5], a1);
        } else {
            *low = BlueContract(v[0] + v[1], v[2] + v[3], v[4] + v[5], a1);
            *high = BlueContract(v[0], v[2], v[4], a0);
        }
        return true;
    }
    default:
        return false;
    }
}

/** Which partition each texel belongs to: the pseudo-random pattern of the specification. */
struct Partitioning {
    int count;
    bool isSmall;
    uint32_t number;
    uint8_t seed[8];

    Partitioning(int seedValue, int partitions, bool small) : count(partitions), isSmall(small) {
        uint32_t p = static_cast<uint32_t>(seedValue + (partitions - 1) * 1024);
        const uint32_t s = p;
        p ^= p >> 15;
        p -= p << 17;
        p += p << 7;
        p += p << 4;
        p ^= p >> 5;
        p += p << 16;
        p ^= p >> 7;
        p ^= p >> 3;
        p ^= p << 6;
        p ^= p >> 17;
        number = p;
        int shift1 = (s & 1) != 0 ? ((s & 2) != 0 ? 4 : 5) : (partitions == 3 ? 6 : 5);
        int shift2 = (s & 1) != 0 ? (partitions == 3 ? 6 : 5) : ((s & 2) != 0 ? 4 : 5);
        for (int i = 0; i < 8; i++) {
            uint32_t v = p >> (4 * i) & 0xf;
            seed[i] = static_cast<uint8_t>(v * v >> ((i & 1) == 0 ? shift1 : shift2));
        }
    }

    int At(int x, int y) const {
        if (isSmall) {
            x <<= 1;
            y <<= 1;
        }
        int a = (seed[0] * x + seed[1] * y + (number >> 14)) & 0x3f;
        int b = (seed[2] * x + seed[3] * y + (number >> 10)) & 0x3f;
        int c = count < 3 ? 0 : (seed[4] * x + seed[5] * y + (number >> 6)) & 0x3f;
        int d = count < 4 ? 0 : (seed[6] * x + seed[7] * y + (number >> 2)) & 0x3f;
        if (a >= b && a >= c && a >= d) {
            return 0;
        }
        if (b >= c && b >= d) {
            return 1;
        }
        return c >= d ? 2 : 3;
    }
};

void Fill(uint8_t r, uint8_t g, uint8_t b, uint8_t a, int width, int height, uint8_t* out, int rowBytes) {
    const uint8_t texel[4] = {r, g, b, a};
    for (int y = 0; y < height; y++) {
        for (int x = 0; x < width; x++) {
            memcpy(out + y * rowBytes + x * 4, texel, 4);
        }
    }
}

uint8_t To8Bits(uint32_t value16, bool srgb) {
    return static_cast<uint8_t>(srgb ? value16 >> 8 : (value16 * 255 + 32767) / 65535);
}

}  // namespace

void DecodeAstcBlock(const uint8_t* block, int blockWidth, int blockHeight, bool srgb, uint8_t* out, int rowBytes) {
    Bits bits;
    memcpy(&bits, block, 16);
    auto fail = [&] { Fill(255, 0, 255, 255, blockWidth, blockHeight, out, rowBytes); };

    const uint32_t mode = bits.Get(0, 11);
    if ((mode & 0x1ff) == 0x1fc) {
        // One colour for the whole block.
        if ((mode & 0x200) != 0) {
            return fail();
        }
        uint8_t c[4];
        for (int i = 0; i < 4; i++) {
            c[i] = To8Bits(bits.Get(64 + i * 16, 16), srgb);
        }
        return Fill(c[0], c[1], c[2], c[3], blockWidth, blockHeight, out, rowBytes);
    }

    // The size and the range of the weight grid.
    int gridWidth, gridHeight, r;
    bool isDual = (mode & 0x400) != 0;
    bool isPrecise = (mode & 0x200) != 0;
    const int a = mode >> 5 & 3;
    int b = mode >> 7 & 3;
    if ((mode & 3) != 0) {
        r = (mode & 3) << 1 | (mode >> 4 & 1);
        switch (mode >> 2 & 3) {
        case 0: gridWidth = b + 4; gridHeight = a + 2; break;
        case 1: gridWidth = b + 8; gridHeight = a + 2; break;
        case 2: gridWidth = a + 2; gridHeight = b + 8; break;
        default:
            if ((b & 2) == 0) {
                gridWidth = a + 2;
                gridHeight = (b & 1) + 6;
            } else {
                gridWidth = (b & 1) + 2;
                gridHeight = a + 2;
            }
        }
    } else {
        r = (mode >> 2 & 3) << 1 | (mode >> 4 & 1);
        switch (b) {
        case 0: gridWidth = 12; gridHeight = a + 2; break;
        case 1: gridWidth = a + 2; gridHeight = 12; break;
        case 2:
            gridWidth = a + 6;
            gridHeight = (mode >> 9 & 3) + 6;
            isDual = isPrecise = false;
            break;
        default:
            if (a > 1) {
                return fail();
            }
            gridWidth = a == 0 ? 6 : 10;
            gridHeight = a == 0 ? 10 : 6;
        }
    }
    if (r < 2 || gridWidth > blockWidth || gridHeight > blockHeight) {
        return fail();
    }
    const int weightRange = r - 2 + (isPrecise ? 6 : 0);
    const int planes = isDual ? 2 : 1;
    const int weightCount = gridWidth * gridHeight * planes;
    const int weightBits = weightCount <= 64 ? SequenceBits(weightRange, weightCount) : 0;
    const int partitions = static_cast<int>(bits.Get(11, 2)) + 1;
    if (weightCount > 64 || weightBits < 24 || weightBits > 96 || (partitions == 4 && isDual)) {
        return fail();
    }

    // How each partition's end points are stored.
    int modes[4];
    int colorStart, colorEnd = 128 - weightBits;
    if (partitions == 1) {
        modes[0] = static_cast<int>(bits.Get(13, 4));
        colorStart = 17;
    } else {
        colorStart = 29;
        uint32_t field = bits.Get(23, 6);
        if ((field & 3) == 0) {
            for (int i = 0; i < partitions; i++) {
                modes[i] = static_cast<int>(field >> 2);
            }
        } else {
            int extra = 3 * partitions - 4;
            colorEnd -= extra;
            field |= bits.Get(colorEnd, extra) << 6;
            int base = static_cast<int>(field & 3) - 1;
            for (int i = 0; i < partitions; i++) {
                int high = field >> (2 + i) & 1;
                int low = field >> (2 + partitions + 2 * i) & 3;
                modes[i] = (base + high) << 2 | low;
            }
        }
    }
    int secondPlane = -1;
    if (isDual) {
        colorEnd -= 2;
        secondPlane = static_cast<int>(bits.Get(colorEnd, 2));
    }
    int colorCount = 0;
    for (int i = 0; i < partitions; i++) {
        colorCount += (modes[i] >> 2) * 2 + 2;
    }
    if (colorCount > 18) {
        return fail();
    }
    // The end points use the finest range that fits; there must be room for six steps.
    int colorRange = 20;
    while (colorRange >= 4 && SequenceBits(colorRange, colorCount) > colorEnd - colorStart) {
        colorRange--;
    }
    if (colorRange < 4) {
        return fail();
    }
    Value stored[64];
    DecodeSequence(bits, colorStart, colorRange, colorCount, stored);
    int colors[18];
    for (int i = 0; i < colorCount; i++) {
        colors[i] = UnquantizeColor(colorRange, stored[i]);
    }
    uint32_t ends[4][2][4];
    for (int i = 0, at = 0; i < partitions; i++) {
        Color low, high;
        if (!DecodeEndpoints(modes[i], colors + at, &low, &high)) {
            return fail();
        }
        at += (modes[i] >> 2) * 2 + 2;
        for (int c = 0; c < 4; c++) {
            ends[i][0][c] = srgb ? low.c[c] << 8 | 0x80 : low.c[c] * 257;
            ends[i][1][c] = srgb ? high.c[c] << 8 | 0x80 : high.c[c] * 257;
        }
    }

    // The weights are stored from the last bit of the block backwards.
    Bits reversed = {Reverse(bits.high), Reverse(bits.low)};
    DecodeSequence(reversed, 0, weightRange, weightCount, stored);
    int grid[2][12 * 13 + 13] = {};
    for (int i = 0; i < weightCount; i++) {
        grid[i % planes][i / planes] = UnquantizeWeight(weightRange, stored[i]);
    }

    const Partitioning pattern(partitions > 1 ? static_cast<int>(bits.Get(13, 10)) : 0, partitions,
                               blockWidth * blockHeight < 31);
    const int stepX = (1024 + blockWidth / 2) / (blockWidth - 1);
    const int stepY = (1024 + blockHeight / 2) / (blockHeight - 1);
    for (int y = 0; y < blockHeight; y++) {
        int gy = (stepY * y * (gridHeight - 1) + 32) >> 6;
        int jy = gy >> 4, fy = gy & 15;
        uint8_t* texel = out + y * rowBytes;
        for (int x = 0; x < blockWidth; x++, texel += 4) {
            int gx = (stepX * x * (gridWidth - 1) + 32) >> 6;
            int jx = gx >> 4, fx = gx & 15;
            int w11 = (fx * fy + 8) >> 4, w10 = fy - w11, w01 = fx - w11, w00 = 16 - fx - fy + w11;
            int at = jy * gridWidth + jx;
            uint32_t weight[2];
            for (int p = 0; p < planes; p++) {
                const int* g = grid[p] + at;
                // The neighbours past the grid's edge have no part in the sum; reading them must stay in bounds.
                int sum = g[0] * w00 + 8;
                if (w01 != 0) sum += g[1] * w01;
                if (w10 != 0) sum += g[gridWidth] * w10;
                if (w11 != 0) sum += g[gridWidth + 1] * w11;
                weight[p] = static_cast<uint32_t>(sum >> 4);
            }
            const uint32_t(*end)[4] = ends[partitions > 1 ? pattern.At(x, y) : 0];
            for (int c = 0; c < 4; c++) {
                uint32_t w = c == secondPlane ? weight[1] : weight[0];
                texel[c] = To8Bits((end[0][c] * (64 - w) + end[1][c] * w + 32) >> 6, srgb);
            }
        }
    }
}

void DecodeAstcRows(const uint8_t* blocks, int width, int height, int blockWidth, int blockHeight, bool srgb,
                    uint8_t* out, int firstRow, int lastRow) {
    const int columns = (width + blockWidth - 1) / blockWidth;
    uint8_t texels[12 * 12 * 4];
    for (int row = firstRow; row < lastRow; row++) {
        int rows = std::min(blockHeight, height - row * blockHeight);
        for (int column = 0; column < columns; column++) {
            const uint8_t* block = blocks + (static_cast<size_t>(row) * columns + column) * 16;
            int used = std::min(blockWidth, width - column * blockWidth);
            uint8_t* to = out + (static_cast<size_t>(row) * blockHeight * width + column * blockWidth) * 4;
            if (rows == blockHeight && used == blockWidth) {
                DecodeAstcBlock(block, blockWidth, blockHeight, srgb, to, width * 4);
                continue;
            }
            DecodeAstcBlock(block, blockWidth, blockHeight, srgb, texels, blockWidth * 4);
            for (int y = 0; y < rows; y++) {
                memcpy(to + static_cast<size_t>(y) * width * 4, texels + y * blockWidth * 4, used * 4);
            }
        }
    }
}

}  // namespace vk
}  // namespace pce
