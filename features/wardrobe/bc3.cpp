#include "bc3.h"

#include <string.h>

#include <algorithm>
#include <cmath>

namespace pce {
namespace bc3 {
namespace {

/** Red and blue in 5 bits, green in 6. */
unsigned Pack(const float* colour) {
    const auto part = [](float value, int most) { return static_cast<unsigned>(std::clamp(value * most / 255.0f + 0.5f, 0.0f, static_cast<float>(most))); };
    return part(colour[0], 31) << 11 | part(colour[1], 63) << 5 | part(colour[2], 31);
}

void Unpack(unsigned packed, float* colour) {
    colour[0] = (packed >> 11) * 255.0f / 31.0f;
    colour[1] = (packed >> 5 & 63) * 255.0f / 63.0f;
    colour[2] = (packed & 31) * 255.0f / 31.0f;
}

}  // namespace

void Write(const uint8_t pixels[16][4], uint8_t* data) {
    // The transparency: two values and six between them.
    int high = 0, low = 255;
    for (int i = 0; i < 16; i++) {
        high = std::max<int>(high, pixels[i][3]);
        low = std::min<int>(low, pixels[i][3]);
    }
    data[0] = static_cast<uint8_t>(high);
    data[1] = static_cast<uint8_t>(low);
    uint64_t steps = 0;
    for (int i = 0; i < 16 && high != low; i++) {
        const int step = ((high - pixels[i][3]) * 14 + (high - low)) / (2 * (high - low));  // 0: the high one, 7: the low one
        steps |= static_cast<uint64_t>(step == 0 ? 0 : step == 7 ? 1 : step + 1) << (3 * i);
    }
    for (int i = 0; i < 6; i++) {
        data[2 + i] = static_cast<uint8_t>(steps >> (8 * i));
    }
    // The colours lie on the line along which those of the visible pixels differ most.
    float mean[3] = {}, count = 0.0f;
    for (int i = 0; i < 16; i++) {
        const float share = pixels[i][3] / 255.0f;
        for (int c = 0; c < 3; c++) {
            mean[c] += pixels[i][c] * share;
        }
        count += share;
    }
    float spread[3][3] = {}, line[3] = {1.0f, 1.0f, 1.0f};
    for (int c = 0; c < 3; c++) {
        mean[c] = count > 0.0f ? mean[c] / count : 0.0f;
    }
    for (int i = 0; i < 16; i++) {
        for (int a = 0; a < 3; a++) {
            for (int b = 0; b < 3; b++) {
                spread[a][b] += (pixels[i][a] - mean[a]) * (pixels[i][b] - mean[b]) * pixels[i][3] / 255.0f;
            }
        }
    }
    for (int turn = 0; turn < 8; turn++) {
        float next[3] = {}, length = 0.0f;
        for (int a = 0; a < 3; a++) {
            for (int b = 0; b < 3; b++) {
                next[a] += spread[a][b] * line[b];
            }
            length += next[a] * next[a];
        }
        if (length < 1.0e-6f) {
            break;
        }
        for (int a = 0; a < 3; a++) {
            line[a] = next[a] / std::sqrt(length);
        }
    }
    float least = 0.0f, most = 0.0f;
    const float size = line[0] * line[0] + line[1] * line[1] + line[2] * line[2];
    for (int i = 0; i < 16; i++) {
        if (pixels[i][3] == 0) {
            continue;
        }
        float along = 0.0f;
        for (int c = 0; c < 3; c++) {
            along += (pixels[i][c] - mean[c]) * line[c] / size;
        }
        least = std::min(least, along);
        most = std::max(most, along);
    }
    float ends[4][3];
    for (int c = 0; c < 3; c++) {
        ends[0][c] = mean[c] + line[c] * most;
        ends[1][c] = mean[c] + line[c] * least;
    }
    unsigned first = Pack(ends[0]), second = Pack(ends[1]);
    if (first < second) {
        std::swap(first, second);
    }
    Unpack(first, ends[0]);
    Unpack(second, ends[1]);
    for (int c = 0; c < 3; c++) {
        ends[2][c] = (2.0f * ends[0][c] + ends[1][c]) / 3.0f;
        ends[3][c] = (ends[0][c] + 2.0f * ends[1][c]) / 3.0f;
    }
    uint32_t choices = 0;
    for (int i = 0; i < 16; i++) {
        float nearest = 1.0e9f;
        uint32_t choice = 0;
        for (uint32_t k = 0; k < 4; k++) {
            float distance = 0.0f;
            for (int c = 0; c < 3; c++) {
                distance += (pixels[i][c] - ends[k][c]) * (pixels[i][c] - ends[k][c]);
            }
            if (distance < nearest) {
                nearest = distance;
                choice = k;
            }
        }
        choices |= choice << (2 * i);
    }
    const uint16_t colours[2] = {static_cast<uint16_t>(first), static_cast<uint16_t>(second)};
    memcpy(data + 8, colours, 4);
    memcpy(data + 12, &choices, 4);
}

void WriteColours(const uint8_t pixels[16][4], uint8_t* data) {
    uint8_t block[16];
    Write(pixels, block);
    memcpy(data, block + 8, 8);
}

}  // namespace bc3
}  // namespace pce
