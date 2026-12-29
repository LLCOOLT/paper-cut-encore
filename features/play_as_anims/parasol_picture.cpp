// Its shape is the GameCube version's: a folded canopy of alternating panels with a scalloped trim, a small knob on top, and a pale
// handle with a crook at its foot, with the line round it that the hammers have.
#include "parasol_picture.h"

#include <math.h>

#include <algorithm>
#include <vector>

#include "../paper_cut/linked_paper.h"

namespace pce {
namespace play_as_anims {
namespace {

// The drawing's own lengths; the plane has the same proportions. It is made FINE times as large, and drawn twice as fine as that.
const s32 WIDTH = 102, HEIGHT = 136, FINE = 3, DOTS = FINE * 2;
const f32 LINE = 3.0f;
const f32 CANOPY_TOP = 14.0f, CANOPY_END = 76.0f, FOOT = 118.0f, CROOK = 7.0f, POLE = 2.6f;

struct Colour {
    f32 r, g, b;
    Colour operator*(f32 by) const { return {r * by, g * by, b * by}; }
    Colour operator+(const Colour& other) const { return {r + other.r, g + other.g, b + other.b}; }
};
struct Colours {
    Colour panel, cream, line;
};
const Colours kRanks[] = {
    {{246.0f, 146.0f, 182.0f}, {255.0f, 242.0f, 214.0f}, {92.0f, 64.0f, 40.0f}},
    {{78.0f, 176.0f, 98.0f}, {250.0f, 252.0f, 244.0f}, {58.0f, 58.0f, 66.0f}},
    {{216.0f, 48.0f, 44.0f}, {248.0f, 204.0f, 84.0f}, {66.0f, 38.0f, 46.0f}},
};

f32 GetHalfWidth(f32 y) {
    const f32 t = std::clamp((y - CANOPY_TOP) / 62.0f, 0.0f, 1.0f);
    return 17.0f * powf(sinf(3.1415927f * powf(t, 0.8f) * 0.62f), 0.9f);
}

/** The colour at a place, `x` from the middle. False: nothing is there. */
bool GetColour(const Colours& colours, f32 x, f32 y, Colour* out) {
    if (hypotf(x, y - 11.0f) < 4.2f) {
        *out = colours.cream * 0.97f;
        return true;
    }
    const f32 end = GetHalfWidth(73.0f);
    for (s32 i = 4; i >= 0; i--) {
        const f32 away = hypotf(x - sinf((i - 2) / 5.0f * 3.1415927f) * end * 0.98f, y - 75.5f);
        if (away < 4.6f) {
            *out = away > 3.4f ? colours.cream * 0.55f + colours.line * 0.45f : colours.cream;
            return true;
        }
    }
    const f32 half = GetHalfWidth(y);
    if (y > CANOPY_TOP && y < CANOPY_END && fabsf(x) < half) {
        const f32 across = x / half, place = asinf(across) / 3.1415927f * 5.0f + 0.5f, fold = place - floorf(place);
        const bool isCream = (static_cast<s32>(floorf(place)) & 1) != 0;
        *out = (isCream ? colours.cream : colours.panel) * (1.05f - 0.22f * fold - 0.12f * std::max(across, 0.0f));
        if (std::min(fold, 1.0f - fold) < 0.055f && y > 20.0f) {
            *out = *out * 0.62f + colours.line * 0.38f;
        }
        return true;
    }
    const f32 round = hypotf(x - CROOK, y - FOOT);
    const bool isPole = fabsf(x) < POLE && y > 70.0f && y < FOOT, isCrook = fabsf(round - CROOK) < POLE && y >= FOOT;
    if (isPole || isCrook || hypotf(x - 2.0f * CROOK, y - FOOT) < POLE) {
        *out = colours.cream * ((isPole && x > 0.6f) || (isCrook && round > CROOK + 0.6f) ? 0.86f : 1.0f);
        return true;
    }
    return false;
}

std::shared_ptr<const linked::Picture> Make(const Colours& colours) {
    const s32 width = WIDTH * DOTS, height = HEIGHT * DOTS, reach = static_cast<s32>(LINE * DOTS);
    std::vector<Colour> dots(static_cast<size_t>(width) * height, colours.line);
    std::vector<u8> isDrawn(dots.size()), isCovered(dots.size());
    for (s32 y = 0; y < height; y++) {
        for (s32 x = 0; x < width; x++) {
            const size_t at = static_cast<size_t>(y) * width + x;
            isDrawn[at] = GetColour(colours, (x + 0.5f) / DOTS - WIDTH * 0.5f, (y + 0.5f) / DOTS, &dots[at]);
        }
    }
    for (s32 y = 1; y < height - 1; y++) {
        for (s32 x = 1; x < width - 1; x++) {
            const size_t at = static_cast<size_t>(y) * width + x;
            isCovered[at] |= isDrawn[at];
            // The line is as wide as a disc whose middle goes along the edge.
            if (!isDrawn[at] || (isDrawn[at - 1] && isDrawn[at + 1] && isDrawn[at - width] && isDrawn[at + width])) {
                continue;
            }
            for (s32 v = std::max(y - reach, 0); v <= std::min(y + reach, height - 1); v++) {
                for (s32 u = std::max(x - reach, 0); u <= std::min(x + reach, width - 1); u++) {
                    if ((u - x) * (u - x) + (v - y) * (v - y) <= reach * reach) {
                        isCovered[static_cast<size_t>(v) * width + u] = 1;
                    }
                }
            }
        }
    }
    std::vector<u8> pixels(static_cast<size_t>(WIDTH * FINE) * HEIGHT * FINE * 4);
    for (s32 y = 0; y < HEIGHT * FINE; y++) {
        for (s32 x = 0; x < WIDTH * FINE; x++) {
            Colour sum = {};
            s32 count = 0;
            for (s32 i = 0; i < 4; i++) {
                const size_t at = static_cast<size_t>(2 * y + i / 2) * width + 2 * x + i % 2;
                if (isCovered[at]) {
                    sum = sum + dots[at];
                    count++;
                }
            }
            u8* const pixel = &pixels[(static_cast<size_t>(y) * WIDTH * FINE + x) * 4];
            const Colour mean = count > 0 ? sum * (1.0f / count) : colours.line;
            pixel[0] = static_cast<u8>(std::min(mean.r, 255.0f));
            pixel[1] = static_cast<u8>(std::min(mean.g, 255.0f));
            pixel[2] = static_cast<u8>(std::min(mean.b, 255.0f));
            pixel[3] = static_cast<u8>(count * 255 / 4);
        }
    }
    return linked::MakePicture(pixels.data(), WIDTH * FINE, HEIGHT * FINE, WIDTH * FINE * 0.5f, 0.0f, 1.0f / FINE, false);
}

}  // namespace

const linked::Picture* GetParasolPicture(s32 rank) {
    static std::shared_ptr<const linked::Picture> s_Pictures[3];
    rank = std::clamp<s32>(rank, 0, 2);
    if (s_Pictures[rank] == nullptr) {
        s_Pictures[rank] = Make(kRanks[rank]);
    }
    return s_Pictures[rank].get();
}

}  // namespace play_as_anims
}  // namespace pce
