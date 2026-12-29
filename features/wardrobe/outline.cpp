#include "outline.h"

#include <stdlib.h>

#include <algorithm>

namespace pce {
namespace outline {
namespace {

const u8 ALPHA_SOLID = 128;
const s32 STEP = 20;       // how far the colour of a line can move from where it began, in one channel
const s32 SOFT_REACH = 2;  // how many pixels wide the soft edge can be

/** For each pixel the number of steps, also diagonal ones, to the nearest where `isFar` is 0; at the picture's edge 1. */
std::vector<s32> GetDistances(const std::vector<u8>& isFar, s32 width, s32 height) {
    std::vector<s32> distances(isFar.size());
    const auto at = [&](s32 x, s32 y) { return x < 0 || y < 0 || x >= width || y >= height ? 0 : distances[y * width + x]; };
    for (s32 y = 0; y < height; y++) {
        for (s32 x = 0; x < width; x++) {
            distances[y * width + x] =
                isFar[y * width + x] == 0 ? 0 : 1 + std::min({at(x - 1, y), at(x - 1, y - 1), at(x, y - 1), at(x + 1, y - 1)});
        }
    }
    for (s32 y = height - 1; y >= 0; y--) {
        for (s32 x = width - 1; x >= 0; x--) {
            const s32 back = 1 + std::min({at(x + 1, y), at(x + 1, y + 1), at(x, y + 1), at(x - 1, y + 1)});
            distances[y * width + x] = std::min(distances[y * width + x], back);
        }
    }
    return distances;
}

}  // namespace

std::vector<Line> Find(const Picture& picture, s32 brightest, s32 widest) {
    const s32 width = picture.width, height = picture.height, count = width * height;
    const s32 aside[4] = {-1, 1, 0, 0}, down[4] = {0, 0, -1, 1};
    std::vector<Line> lines(count, Line{0, {0, 0, 0}, -1});
    const auto pixel = [&](s32 i) { return &picture.pixels[i * 4]; };
    const auto isSolid = [&](s32 x, s32 y) {
        return x >= 0 && y >= 0 && x < width && y < height && pixel(y * width + x)[3] >= ALPHA_SOLID;
    };
    const auto isNear = [&](s32 i, const u8* colour) {
        const u8* p = pixel(i);
        return abs(p[0] - colour[0]) <= STEP && abs(p[1] - colour[1]) <= STEP && abs(p[2] - colour[2]) <= STEP;
    };
    const auto getBrightest = [&](s32 i) { return std::max({pixel(i)[0], pixel(i)[1], pixel(i)[2]}); };

    // Dark pixels at the edge of the piece, and from there on what has nearly their colour.
    std::vector<s32> queue;
    for (s32 y = 0; y < height; y++) {
        for (s32 x = 0; x < width; x++) {
            const s32 i = y * width + x;
            if (isSolid(x, y) && getBrightest(i) <= brightest &&
                !(isSolid(x - 1, y) && isSolid(x + 1, y) && isSolid(x, y - 1) && isSolid(x, y + 1))) {
                lines[i].weight = 255;
                std::copy(pixel(i), pixel(i) + 3, lines[i].colour);
                queue.push_back(i);
            }
        }
    }
    for (size_t next = 0; next < queue.size(); next++) {
        const s32 from = queue[next];
        for (s32 way = 0; way < 4; way++) {
            const s32 x = from % width + aside[way], y = from / width + down[way], i = y * width + x;
            if (isSolid(x, y) && lines[i].weight == 0 && getBrightest(i) <= brightest + 16 && isNear(i, lines[from].colour)) {
                lines[i] = lines[from];
                queue.push_back(i);
            }
        }
    }

    // What is wider than a line: the circles of that size that fit in, taken out again.
    std::vector<u8> isLine(count);
    for (s32 i = 0; i < count; i++) {
        isLine[i] = lines[i].weight != 0;
    }
    const std::vector<s32> depths = GetDistances(isLine, width, height);
    const s32 half = std::max(widest / 2, 1);
    std::vector<u8> isNoMiddle(count);
    for (s32 i = 0; i < count; i++) {
        isNoMiddle[i] = depths[i] <= half;
    }
    for (s32 y = 0; y < height; y++) {
        for (s32 x = 0; x < width; x++) {
            if (isNoMiddle[y * width + x] != 0) {
                continue;
            }
            for (s32 v = std::max(y - half, 0); v <= std::min(y + half, height - 1); v++) {
                for (s32 u = std::max(x - half, 0); u <= std::min(x + half, width - 1); u++) {
                    if ((u - x) * (u - x) + (v - y) * (v - y) <= half * half + half) {
                        lines[v * width + u].weight = 0;
                    }
                }
            }
        }
    }

    // The soft edge: how much of the line's colour is in a pixel, seen from the one behind it. Outside, the colour of the
    // nearly transparent pixels changes as well, because it is mixed in where the picture is drawn smaller or larger.
    std::vector<Line> soft = lines;
    for (s32 y = 0; y < height; y++) {
        for (s32 x = 0; x < width; x++) {
            const s32 i = y * width + x;
            if (lines[i].weight != 0) {
                continue;
            }
            s32 nearest = -1, nearestSquare = 0;
            for (s32 v = std::max(y - SOFT_REACH, 0); v <= std::min(y + SOFT_REACH, height - 1); v++) {
                for (s32 u = std::max(x - SOFT_REACH, 0); u <= std::min(x + SOFT_REACH, width - 1); u++) {
                    const s32 square = (u - x) * (u - x) + (v - y) * (v - y);
                    if (lines[v * width + u].weight != 0 && (nearest < 0 || square < nearestSquare)) {
                        nearest = v * width + u;
                        nearestSquare = square;
                    }
                }
            }
            if (nearest < 0) {
                continue;
            }
            const u8* line = lines[nearest].colour;
            s32 weight = 0;
            if (!isSolid(x, y)) {
                weight = isNear(i, line) ? 255 : 0;
            } else {
                const s32 awayX = x - nearest % width, awayY = y - nearest / width;
                const s32 stepX = awayX * 2 >= abs(awayY) && awayX > 0 ? 1 : -awayX * 2 >= abs(awayY) && awayX < 0 ? -1 : 0;
                const s32 stepY = awayY * 2 >= abs(awayX) && awayY > 0 ? 1 : -awayY * 2 >= abs(awayX) && awayY < 0 ? -1 : 0;
                const s32 behindX = x + stepX * SOFT_REACH, behindY = y + stepY * SOFT_REACH;
                if (isSolid(behindX, behindY) && lines[behindY * width + behindX].weight == 0) {
                    const u8* behind = pixel(behindY * width + behindX);
                    s32 along = 0, square = 0;
                    for (s32 c = 0; c < 3; c++) {
                        along += (behind[c] - pixel(i)[c]) * (behind[c] - line[c]);
                        square += (behind[c] - line[c]) * (behind[c] - line[c]);
                    }
                    weight = square > 0 ? std::min(std::max(along * 255 / square, 0), 255) : 0;
                    weight = weight < 24 ? 0 : weight;
                }
            }
            if (weight != 0) {
                soft[i].weight = static_cast<u8>(weight);
                std::copy(line, line + 3, soft[i].colour);
            }
        }
    }

    // Which inside each piece of the line belongs to.
    queue.clear();
    for (s32 i = 0; i < count; i++) {
        if (soft[i].weight == 0 && pixel(i)[3] >= ALPHA_SOLID) {
            soft[i].inside = i;
            queue.push_back(i);
        }
    }
    for (size_t next = 0; next < queue.size(); next++) {
        const s32 from = queue[next];
        for (s32 way = 0; way < 4; way++) {
            const s32 x = from % width + aside[way], y = from / width + down[way], i = y * width + x;
            if (x >= 0 && y >= 0 && x < width && y < height && soft[i].inside < 0 && soft[i].weight != 0) {
                soft[i].inside = soft[from].inside;
                queue.push_back(i);
            }
        }
    }
    return soft;
}

}  // namespace outline
}  // namespace pce
