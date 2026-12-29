// After the format's public description (Khronos Data Format Specification, "BPTC").
#include "bc7.h"

#include <limits.h>
#include <string.h>

#include <algorithm>
#include <cmath>

namespace pce {
namespace bc7 {
namespace {

/** How a block of each mode is built. */
struct Mode {
    int subsets, partitionBits, rotationBits, selectionBits, colourBits, alphaBits, endpointBits, sharedBits, indexBits, secondBits;
};
const Mode MODES[8] = {
    {3, 4, 0, 0, 4, 0, 1, 0, 3, 0}, {2, 6, 0, 0, 6, 0, 0, 1, 3, 0}, {3, 6, 0, 0, 5, 0, 0, 0, 2, 0}, {2, 6, 0, 0, 7, 0, 1, 0, 2, 0},
    {1, 0, 2, 1, 5, 6, 0, 0, 2, 3}, {1, 0, 2, 0, 7, 8, 0, 0, 2, 2}, {1, 0, 0, 0, 7, 7, 1, 0, 4, 0}, {2, 6, 0, 0, 5, 5, 1, 0, 2, 0},
};

// Which of two colour lines each pixel is on: one bit a pixel.
const uint16_t TWO[64] = {
    0xcccc, 0x8888, 0xeeee, 0xecc8, 0xc880, 0xfeec, 0xfec8, 0xec80, 0xc800, 0xffec, 0xfe80, 0xe800, 0xffe8, 0xff00, 0xfff0, 0xf000,
    0xf710, 0x008e, 0x7100, 0x08ce, 0x008c, 0x7310, 0x3100, 0x8cce, 0x088c, 0x3110, 0x6666, 0x366c, 0x17e8, 0x0ff0, 0x718e, 0x399c,
    0xaaaa, 0xf0f0, 0x5a5a, 0x33cc, 0x3c3c, 0x55aa, 0x9696, 0xa55a, 0x73ce, 0x13c8, 0x324c, 0x3bdc, 0x6996, 0xc33c, 0x9966, 0x0660,
    0x0272, 0x04e4, 0x4e40, 0x2720, 0xc936, 0x936c, 0x39c6, 0x639c, 0x9336, 0x9cc6, 0x817e, 0xe718, 0xccf0, 0x0fcc, 0x7744, 0xee22,
};
// Of three: two bits a pixel.
const uint32_t THREE[64] = {
    0xaa685050, 0x6a5a5040, 0x5a5a4200, 0x5450a0a8, 0xa5a50000, 0xa0a05050, 0x5555a0a0, 0x5a5a5050, 0xaa550000, 0xaa555500, 0xaaaa5500,
    0x90909090, 0x94949494, 0xa4a4a4a4, 0xa9a59450, 0x2a0a4250, 0xa5945040, 0x0a425054, 0xa5a5a500, 0x55a0a0a0, 0xa8a85454, 0x6a6a4040,
    0xa4a45000, 0x1a1a0500, 0x0050a4a4, 0xaaa59090, 0x14696914, 0x69691400, 0xa08585a0, 0xaa821414, 0x50a4a450, 0x6a5a0200, 0xa9a58000,
    0x5090a0a8, 0xa8a09050, 0x24242424, 0x00aa5500, 0x24924924, 0x24499224, 0x50a50a50, 0x500aa550, 0xaaaa4444, 0x66660000, 0xa5a0a5a0,
    0x50a050a0, 0x69286928, 0x44aaaa44, 0x66666600, 0xaa444444, 0x54a854a8, 0x95809580, 0x96969600, 0xa85454a8, 0x80959580, 0xaa141414,
    0x96960000, 0xaaaa1414, 0xa05050a0, 0xa0a5a5a0, 0x96000000, 0x40804080, 0xa9a8a9a8, 0xaaaaaa44, 0x2a4a5254,
};
// The pixel of each further line whose index is one bit shorter.
const uint8_t ANCHOR_TWO[64] = {15, 15, 15, 15, 15, 15, 15, 15, 15, 15, 15, 15, 15, 15, 15, 15, 15, 2,  8,  2,  2,  8,
                                8,  15, 2,  8,  2,  2,  8,  8,  2,  2,  15, 15, 6,  8,  2,  8,  15, 15, 2,  8,  2,  2,
                                2,  15, 15, 6,  6,  2,  6,  8,  15, 15, 2,  2,  15, 15, 15, 15, 15, 2,  2,  15};
const uint8_t ANCHOR_THREE_A[64] = {3,  3,  15, 15, 8,  3,  15, 15, 8, 8,  6,  6, 6,  5,  3,  3,  3,  3,  8, 15, 3, 3,
                                    6,  10, 5,  8,  8,  6,  8,  5,  15, 15, 8, 15, 3, 5,  6,  10, 8,  15, 15, 3, 15, 5,
                                    15, 15, 15, 15, 3,  15, 5,  5,  5, 8,  5,  10, 5, 10, 8,  13, 15, 12, 3,  3};
const uint8_t ANCHOR_THREE_B[64] = {15, 8,  8,  3,  15, 15, 3,  8,  15, 15, 15, 15, 15, 15, 15, 8,  15, 8,  15, 3,  15, 8,
                                    15, 8,  3,  15, 6,  10, 15, 15, 10, 8,  15, 3,  15, 10, 10, 8,  9,  10, 6,  15, 8,  15,
                                    3,  6,  6,  8,  15, 3,  15, 15, 15, 15, 15, 15, 15, 15, 15, 15, 3,  15, 15, 8};
const uint8_t WEIGHTS_2[4] = {0, 21, 43, 64};
const uint8_t WEIGHTS_3[8] = {0, 9, 18, 27, 37, 46, 55, 64};
const uint8_t WEIGHTS_4[16] = {0, 4, 9, 13, 17, 21, 26, 30, 34, 38, 43, 47, 51, 55, 60, 64};
const uint8_t* const WEIGHTS[5] = {nullptr, nullptr, WEIGHTS_2, WEIGHTS_3, WEIGHTS_4};

struct Bits {
    uint64_t low, high;
    int Take(int count) {
        if (count == 0) {
            return 0;
        }
        const int value = static_cast<int>(low & ((1u << count) - 1));
        low = low >> count | high << (64 - count);
        high >>= count;
        return value;
    }
};

uint8_t Mix(int from, int to, int weight) { return static_cast<uint8_t>((from * (64 - weight) + to * weight + 32) >> 6); }

/** The line through the middle of the values along which they differ most, in the first `count` channels, and where it ends. */
struct Line {
    float ends[2][4];
};
Line FindLine(const Block& block, int count) {
    float middle[4] = {};
    for (const auto& pixel : block.pixels) {
        for (int c = 0; c < count; c++) {
            middle[c] += pixel[c] / 16.0f;
        }
    }
    float spread[4][4] = {};
    for (const auto& pixel : block.pixels) {
        for (int a = 0; a < count; a++) {
            for (int b = 0; b < count; b++) {
                spread[a][b] += (pixel[a] - middle[a]) * (pixel[b] - middle[b]);
            }
        }
    }
    int widest = 0;
    for (int c = 1; c < count; c++) {
        widest = spread[c][c] > spread[widest][widest] ? c : widest;
    }
    float line[4] = {spread[widest][0], spread[widest][1], spread[widest][2], spread[widest][3]};
    for (int step = 0; step < 8; step++) {
        float next[4] = {}, length = 0.0f;
        for (int a = 0; a < count; a++) {
            for (int b = 0; b < count; b++) {
                next[a] += spread[a][b] * line[b];
            }
            length = std::max(length, std::fabs(next[a]));
        }
        for (int a = 0; a < count; a++) {
            line[a] = length > 0.0f ? next[a] / length : 0.0f;
        }
    }
    const float square = line[0] * line[0] + line[1] * line[1] + line[2] * line[2] + line[3] * line[3];
    float low = 0.0f, high = 0.0f;
    if (square > 0.0f) {
        for (const auto& pixel : block.pixels) {
            float at = 0.0f;
            for (int c = 0; c < count; c++) {
                at += (pixel[c] - middle[c]) * line[c] / square;
            }
            low = std::min(low, at);
            high = std::max(high, at);
        }
    }
    Line found = {};
    for (int c = 0; c < count; c++) {
        found.ends[0][c] = std::min(std::max(middle[c] + line[c] * low, 0.0f), 255.0f);
        found.ends[1][c] = std::min(std::max(middle[c] + line[c] * high, 0.0f), 255.0f);
    }
    return found;
}

/** Puts numbers into a block one after the other, from the lowest bit on. */
struct Writer {
    uint64_t words[2] = {};
    int at = 0;
    void Put(int value, int count) {
        for (int i = 0; i < count; i++, at++) {
            words[at / 64] |= static_cast<uint64_t>(value >> i & 1) << (at % 64);
        }
    }
};

/** One line through all four channels in sixteen steps. Returns how far off the pixels are. */
int WriteOneLine(const Block& block, uint8_t* data) {
    const Line line = FindLine(block, 4);
    // Seven bits for each channel of an end, and an eighth that its channels share.
    int ends[2][4], shared[2];
    for (int i = 0; i < 2; i++) {
        float best = -1.0f;
        for (int bit = 0; bit < 2; bit++) {
            int tried[4];
            float error = 0.0f;
            for (int c = 0; c < 4; c++) {
                const float wanted = line.ends[i][c];
                tried[c] = std::min(std::max(static_cast<int>((wanted - bit) / 2.0f + 0.5f), 0), 127);
                const float off = tried[c] * 2 + bit - wanted;
                error += off * off;
            }
            if (best < 0.0f || error < best) {
                best = error;
                shared[i] = bit;
                memcpy(ends[i], tried, sizeof(tried));
            }
        }
    }
    int from[4], way[4], wayLength = 0;
    for (int c = 0; c < 4; c++) {
        from[c] = ends[0][c] * 2 + shared[0];
        way[c] = ends[1][c] * 2 + shared[1] - from[c];
        wayLength += way[c] * way[c];
    }
    int indexes[16] = {}, error = 0;
    for (int i = 0; i < 16 && wayLength != 0; i++) {
        int at = 0;
        for (int c = 0; c < 4; c++) {
            at += (block.pixels[i][c] - from[c]) * way[c];
        }
        // The sixteen steps are nearly even.
        indexes[i] = std::min(std::max((at * 30 / wayLength + 1) / 2, 0), 15);
    }
    for (int i = 0; i < 16; i++) {
        for (int c = 0; c < 4; c++) {
            const int off = from[c] + way[c] * indexes[i] / 15 - block.pixels[i][c];
            error += off * off;
        }
    }
    // The first index has no top bit, so it has to be in the lower half.
    if (indexes[0] >= 8) {
        std::swap(shared[0], shared[1]);
        for (int c = 0; c < 4; c++) {
            std::swap(ends[0][c], ends[1][c]);
        }
        for (int& index : indexes) {
            index = 15 - index;
        }
    }
    Writer writer;
    writer.Put(1 << 6, 7);
    for (int c = 0; c < 4; c++) {
        writer.Put(ends[0][c], 7);
        writer.Put(ends[1][c], 7);
    }
    writer.Put(shared[0], 1);
    writer.Put(shared[1], 1);
    for (int i = 0; i < 16; i++) {
        writer.Put(indexes[i], i == 0 ? 3 : 4);
    }
    memcpy(data, writer.words, 16);
    return error;
}

/** The colours on one line and the transparency on another, both in four steps: for edges between two colours. */
int WriteTwoLines(const Block& block, uint8_t* data) {
    const Line line = FindLine(block, 3);
    int colours[2][3], alphas[2] = {255, 0}, steps[4][3], alphaSteps[4], indexes[16], alphaIndexes[16], error = 0;
    for (const auto& pixel : block.pixels) {
        alphas[0] = std::min<int>(alphas[0], pixel[3]);
        alphas[1] = std::max<int>(alphas[1], pixel[3]);
    }
    const int WEIGHTS[4] = {0, 21, 43, 64};
    for (int i = 0; i < 2; i++) {
        for (int c = 0; c < 3; c++) {
            colours[i][c] = static_cast<int>(line.ends[i][c] * 127.0f / 255.0f + 0.5f);
        }
    }
    for (int i = 0; i < 4; i++) {
        for (int c = 0; c < 3; c++) {
            const int low = colours[0][c] << 1 | colours[0][c] >> 6, high = colours[1][c] << 1 | colours[1][c] >> 6;
            steps[i][c] = (low * (64 - WEIGHTS[i]) + high * WEIGHTS[i] + 32) >> 6;
        }
        alphaSteps[i] = (alphas[0] * (64 - WEIGHTS[i]) + alphas[1] * WEIGHTS[i] + 32) >> 6;
    }
    for (int i = 0; i < 16; i++) {
        const uint8_t* pixel = block.pixels[i];
        int best = INT_MAX, bestAlpha = INT_MAX;
        for (int step = 0; step < 4; step++) {
            int off = 0;
            for (int c = 0; c < 3; c++) {
                off += (steps[step][c] - pixel[c]) * (steps[step][c] - pixel[c]);
            }
            const int offAlpha = (alphaSteps[step] - pixel[3]) * (alphaSteps[step] - pixel[3]);
            if (off < best) {
                best = off;
                indexes[i] = step;
            }
            if (offAlpha < bestAlpha) {
                bestAlpha = offAlpha;
                alphaIndexes[i] = step;
            }
        }
        error += best + bestAlpha;
    }
    // The first index of each has no top bit.
    if (indexes[0] >= 2) {
        std::swap(colours[0], colours[1]);
        std::transform(indexes, indexes + 16, indexes, [](int index) { return 3 - index; });
    }
    if (alphaIndexes[0] >= 2) {
        std::swap(alphas[0], alphas[1]);
        std::transform(alphaIndexes, alphaIndexes + 16, alphaIndexes, [](int index) { return 3 - index; });
    }
    Writer writer;
    writer.Put(1 << 5, 6);
    writer.Put(0, 2);
    for (int c = 0; c < 3; c++) {
        writer.Put(colours[0][c], 7);
        writer.Put(colours[1][c], 7);
    }
    writer.Put(alphas[0], 8);
    writer.Put(alphas[1], 8);
    for (int i = 0; i < 16; i++) {
        writer.Put(indexes[i], i == 0 ? 1 : 2);
    }
    for (int i = 0; i < 16; i++) {
        writer.Put(alphaIndexes[i], i == 0 ? 1 : 2);
    }
    memcpy(data, writer.words, 16);
    return error;
}

}  // namespace

bool Read(const uint8_t* data, Block* block) {
    Bits bits;
    memcpy(&bits, data, 16);
    int number = 0;
    while (number < 8 && bits.Take(1) == 0) {
        number++;
    }
    if (number == 8) {
        return false;
    }
    const Mode& mode = MODES[number];
    const int partition = bits.Take(mode.partitionBits);
    const int rotation = bits.Take(mode.rotationBits);
    const int selection = bits.Take(mode.selectionBits);
    int ends[6][4];
    const int count = mode.subsets * 2;
    for (int c = 0; c < 4; c++) {
        for (int i = 0; i < count; i++) {
            ends[i][c] = c < 3 ? bits.Take(mode.colourBits) : bits.Take(mode.alphaBits);
        }
    }
    int extra[6] = {};
    if (mode.endpointBits != 0) {
        for (int i = 0; i < count; i++) {
            extra[i] = bits.Take(1);
        }
    } else if (mode.sharedBits != 0) {
        for (int i = 0; i < count; i += 2) {
            extra[i] = extra[i + 1] = bits.Take(1);
        }
    }
    const bool hasExtra = mode.endpointBits != 0 || mode.sharedBits != 0;
    for (int i = 0; i < count; i++) {
        for (int c = 0; c < 4; c++) {
            int size = c < 3 ? mode.colourBits : mode.alphaBits;
            if (size == 0) {
                ends[i][c] = 255;
                continue;
            }
            int value = ends[i][c];
            if (hasExtra) {
                value = value << 1 | extra[i];
                size++;
            }
            value <<= 8 - size;
            ends[i][c] = value | value >> size;
        }
    }
    int subset[16], first[16], second[16];
    for (int i = 0; i < 16; i++) {
        subset[i] = mode.subsets == 2 ? TWO[partition] >> i & 1 : mode.subsets == 3 ? THREE[partition] >> (2 * i) & 3 : 0;
        const bool isAnchor = i == 0 || (mode.subsets == 2 && i == ANCHOR_TWO[partition]) ||
                              (mode.subsets == 3 && (i == ANCHOR_THREE_A[partition] || i == ANCHOR_THREE_B[partition]));
        first[i] = bits.Take(mode.indexBits - isAnchor);
    }
    for (int i = 0; i < 16; i++) {
        second[i] = mode.secondBits != 0 ? bits.Take(mode.secondBits - (i == 0)) : 0;
    }
    for (int i = 0; i < 16; i++) {
        const int* from = ends[subset[i] * 2];
        const int* to = ends[subset[i] * 2 + 1];
        int colour = WEIGHTS[mode.indexBits][first[i]], alpha = colour;
        if (mode.secondBits != 0) {
            alpha = WEIGHTS[mode.secondBits][second[i]];
            if (selection != 0) {
                std::swap(colour, alpha);
            }
        }
        uint8_t* pixel = block->pixels[i];
        for (int c = 0; c < 4; c++) {
            pixel[c] = Mix(from[c], to[c], c < 3 ? colour : alpha);
        }
        if (rotation != 0) {
            std::swap(pixel[3], pixel[rotation - 1]);
        }
    }
    return true;
}

void Write(const Block& block, uint8_t* data) {
    // Pixels that nobody sees take the colour of the others, so that the edge between them is only one of transparency.
    Block used = block;
    int sum[3] = {}, count = 0, solid = 0;
    for (const auto& pixel : block.pixels) {
        for (int c = 0; c < 3; c++) {
            sum[c] += pixel[c] * pixel[3];
        }
        count += pixel[3];
        solid += pixel[3] == 255;
    }
    for (auto& pixel : used.pixels) {
        for (int c = 0; c < 3 && pixel[3] == 0 && count != 0; c++) {
            pixel[c] = static_cast<uint8_t>(sum[c] / count);
        }
    }
    uint8_t other[16];
    const int error = WriteOneLine(used, data);
    if (solid != 16 && WriteTwoLines(used, other) < error) {
        memcpy(data, other, 16);
    }
}

}  // namespace bc7
}  // namespace pce
