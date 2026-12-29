#include "backs.h"

#include <math.h>
#include <string.h>

#include <algorithm>
#include <map>
#include <string>
#include <utility>
#include <vector>

#include "../paper_cut/game_pictures.h"
#include "../paper_cut/linked_paper.h"
#include "types.h"

namespace pce {
namespace wardrobe {
namespace {

struct Colour {
    f32 red, green, blue;
};

struct Sheet {
    int width = 0, height = 0;
    std::vector<u8> pixels;  // red, green, blue, alpha

    Sheet() = default;
    Sheet(int w, int h) : width(w), height(h), pixels(static_cast<size_t>(w) * h * 4) {}
    u8* at(int x, int y) { return &pixels[(static_cast<size_t>(y) * width + x) * 4]; }
    const u8* at(int x, int y) const { return &pixels[(static_cast<size_t>(y) * width + x) * 4]; }
};

u8 ToByte(f32 value) { return static_cast<u8>(std::clamp(value + 0.5f, 0.0f, 255.0f)); }

bool Read(const char* file, const char* name, int width, int height, Sheet* out) {
    std::vector<hd::Image> images;
    if (!paper_cut::ReadPictures((std::string("/character/pera/") + file).c_str(), {name}, &images) || images[0].w != width || images[0].h != height) {
        return false;  // (a mod's picture of another size has its things elsewhere)
    }
    *out = Sheet(width, height);
    std::copy(images[0].px.begin(), images[0].px.begin() + static_cast<ptrdiff_t>(out->pixels.size()), out->pixels.begin());
    return true;
}

/** Lays `from` over `to`, `scale` times as large, its left upper corner at a place, or the other way round. */
void Lay(Sheet* to, const Sheet& from, f32 left, f32 top, f32 scale, bool isTurned) {
    const int width = static_cast<int>(from.width * scale), height = static_cast<int>(from.height * scale);
    for (int y = 0; y < height; y++) {
        for (int x = 0; x < width; x++) {
            const int toX = static_cast<int>(left) + x, toY = static_cast<int>(top) + y;
            if (toX < 0 || toY < 0 || toX >= to->width || toY >= to->height) {
                continue;
            }
            const f32 fromX = std::max((x + 0.5f) / scale - 0.5f, 0.0f), fromY = std::max((y + 0.5f) / scale - 0.5f, 0.0f);
            const int x0 = std::min(static_cast<int>(fromX), from.width - 1), y0 = std::min(static_cast<int>(fromY), from.height - 1);
            f32 sum[4] = {};
            for (int k = 0; k < 4; k++) {
                const int px = std::min(x0 + k % 2, from.width - 1), py = std::min(y0 + k / 2, from.height - 1);
                const f32 share = (k % 2 != 0 ? fromX - x0 : 1.0f - fromX + x0) * (k / 2 != 0 ? fromY - y0 : 1.0f - fromY + y0);
                const u8* const pixel = from.at(isTurned ? from.width - 1 - px : px, py);
                for (int c = 0; c < 3; c++) {
                    sum[c] += pixel[c] * share * pixel[3] / 255.0f;
                }
                sum[3] += share * pixel[3] / 255.0f;
            }
            u8* const under = to->at(toX, toY);
            const f32 rest = under[3] / 255.0f * (1.0f - sum[3]), all = sum[3] + rest;
            for (int c = 0; c < 3 && all > 0.0f; c++) {
                under[c] = ToByte((sum[c] + under[c] * rest) / all);
            }
            under[3] = ToByte(all * 255.0f);
        }
    }
}

typedef std::vector<std::pair<f32, f32>> Corners;

/** A spike of the Spiny's: what lies within the corners, without the red round it. */
Sheet CutSpike(const Sheet& from, int left, int top, int right, int bottom, const Corners& corners) {
    Sheet cut(right - left, bottom - top);
    for (int y = top; y < bottom; y++) {
        for (int x = left; x < right; x++) {
            bool isInside = false;
            for (size_t i = 0, k = corners.size() - 1; i < corners.size(); k = i++) {
                const auto& [ax, ay] = corners[i];
                const auto& [bx, by] = corners[k];
                if ((ay > y) != (by > y) && x < (bx - ax) * (y - ay) / (by - ay) + ax) {
                    isInside = !isInside;
                }
            }
            const u8* const pixel = from.at(x, y);
            if (isInside && pixel[0] <= pixel[1] * 1.2f + 12.0f) {
                memcpy(cut.at(x - left, y - top), pixel, 4);
            }
        }
    }
    return cut;
}

bool IsGreen(const u8* pixel) { return pixel[3] > 128 && pixel[1] > pixel[0] * 1.5f && pixel[1] > 70; }

/** The green dome of the shell in another colour, with or without its lines. */
void PaintDome(Sheet* shell, bool isSmooth, const Colour& dark, const Colour& light, const Colour& shine) {
    for (int y = 0; y < shell->height; y++) {
        int first = shell->width, last = -1;
        for (int x = 0; x < shell->width; x++) {
            if (IsGreen(shell->at(x, y))) {
                first = std::min(first, x);
                last = x;
            }
        }
        for (int x = first; x <= last; x++) {
            u8* const pixel = shell->at(x, y);
            const f32 *const from = &dark.red, *const to = &light.red, *const gleam = &shine.red;
            if (!isSmooth) {
                if (IsGreen(pixel)) {
                    const f32 value = pixel[1] / 170.0f;
                    for (int c = 0; c < 3; c++) {
                        pixel[c] = ToByte(to[c] * value);
                    }
                }
                continue;
            }
            const f32 share = std::min(hypotf((x - 265) / 170.0f, (y - 95) / 150.0f), 1.0f);
            const f32 bright = std::clamp(1.4f - hypotf((x - 272) / 34.0f, (y - 70) / 24.0f), 0.0f, 1.0f);
            for (int c = 0; c < 3; c++) {
                const f32 value = to[c] + (from[c] - to[c]) * share;
                pixel[c] = ToByte(value + (gleam[c] - value) * bright);
            }
            pixel[3] = 255;
        }
    }
}

bool MakeSpiny(const Sheet& shell, Sheet* out) {
    Sheet spiny;
    if (!Read("TGZ", "Shell", 234, 234, &spiny)) {
        return false;
    }
    const Sheet top = CutSpike(spiny, 76, 10, 140, 82, {{106, 10}, {114, 10}, {134, 76}, {76, 76}});
    const Sheet side = CutSpike(spiny, 18, 58, 66, 114, {{20, 60}, {30, 58}, {66, 74}, {36, 112}, {28, 112}});
    const Sheet front = CutSpike(spiny, 116, 64, 186, 138, {{118, 96}, {180, 64}, {186, 72}, {168, 134}, {150, 138}, {122, 122}});
    const int ROOM = 80;  // over the shell
    const f32 width = static_cast<f32>(shell.width);
    *out = Sheet(shell.width, shell.height + ROOM);
    Lay(out, side, 62.0f, 100.0f, 1.5f, false);
    Lay(out, side, width - 62.0f - side.width * 1.5f, 100.0f, 1.5f, true);
    Lay(out, top, (width - top.width * 1.6f) * 0.5f, 0.0f, 1.6f, false);
    Lay(out, shell, 0.0f, static_cast<f32>(ROOM), 1.0f, false);
    Lay(out, front, 232.0f, 118.0f, 1.45f, false);
    Lay(out, front, width - 232.0f - front.width * 1.45f, 118.0f, 1.45f, true);
    return true;
}

/** Its body is plain to the right of the face: that covers the face, above the other way round, below pulled over. */
bool MakeBoo(Sheet* out) {
    if (!Read("TRS", "PoseAnm.015", 234, 250, out)) {
        return false;
    }
    const Sheet own = *out;
    for (int y = 0; y < 106; y++) {
        for (int x = 0; x < 111; x++) {
            memcpy(out->at(x, y), own.at(222 - x, y), 4);
        }
    }
    for (int y = 106; y < 150; y++) {
        for (int x = 48; x < 100; x++) {
            memcpy(out->at(x, y), own.at(102, y), 4);
        }
    }
    return true;
}

bool MakeKey(Sheet* out) {
    Sheet own;
    if (!Read("BOM", "Spring", 256, 256, &own)) {
        return false;
    }
    const int LEFT = 58, TOP = 30, HALF = 26, HEIGHT = 112, EDGE = 8, LINE = 4;
    Sheet key(HALF * 2 + EDGE * 2, HEIGHT + EDGE * 2);
    for (int y = 0; y < HEIGHT; y++) {
        for (int x = 0; x < HALF * 2; x++) {
            const u8* const from = own.at(LEFT + (x < HALF ? x : HALF * 2 - 1 - x), TOP + y);
            u8* const to = key.at(x + EDGE, y + EDGE);
            memcpy(to, from, 3);
            to[3] = ToByte((std::max({from[0], from[1], from[2]}) - 50) / 50.0f * 255.0f);  // (black where there is no metal)
        }
    }
    // The dark line that the game's paper things have round them.
    *out = Sheet(key.width, key.height);
    for (int y = 0; y < key.height; y++) {
        for (int x = 0; x < key.width; x++) {
            u8 most = 0;
            for (int v = std::max(y - LINE, 0); v <= std::min(y + LINE, key.height - 1); v++) {
                for (int u = std::max(x - LINE, 0); u <= std::min(x + LINE, key.width - 1); u++) {
                    most = (u - x) * (u - x) + (v - y) * (v - y) <= LINE * LINE ? std::max(most, key.at(u, v)[3]) : most;
                }
            }
            const u8 line[4] = {44, 44, 46, most};
            memcpy(out->at(x, y), line, 4);
        }
    }
    Lay(out, key, 0.0f, 0.0f, 1.0f, false);
    return true;
}

bool Make(Back back, Sheet* out) {
    if (back == BACK_BOO) {
        return MakeBoo(out);
    }
    if (back == BACK_KEY) {
        return MakeKey(out);
    }
    if (!Read("NOKT", "TurtleShell_B.001", 438, 300, out)) {
        return false;
    }
    if (back == BACK_KOOPA) {
        PaintDome(out, false, {}, {200.0f, 64.0f, 24.0f}, {});
    } else if (back == BACK_BUZZY) {
        PaintDome(out, true, {14.0f, 40.0f, 130.0f}, {24.0f, 84.0f, 190.0f}, {70.0f, 170.0f, 240.0f});
    } else {
        PaintDome(out, true, {150.0f, 40.0f, 44.0f}, {205.0f, 84.0f, 84.0f}, {240.0f, 150.0f, 150.0f});
        const Sheet shell = *out;
        return MakeSpiny(shell, out);
    }
    return true;
}

}  // namespace

std::shared_ptr<const linked::Picture> GetBackPicture(Back back) {
    static auto& s_Pictures = *new std::map<Back, std::shared_ptr<const linked::Picture>>;  // (never freed: the game may be gone first)
    const auto [found, isNew] = s_Pictures.try_emplace(back);
    Sheet made;
    if (isNew && back != BACK_NONE && Make(back, &made)) {
        // In the middle of a sheet with the shape of the one that it stands in for.
        const f32 SHAPE = 234.0f / 250.0f;
        Sheet whole(std::max(made.width, static_cast<int>(made.height * SHAPE)), std::max(made.height, static_cast<int>(made.width / SHAPE)));
        Lay(&whole, made, static_cast<f32>((whole.width - made.width) / 2), static_cast<f32>((whole.height - made.height) / 2), 1.0f, false);
        found->second = linked::MakeWholePicture(whole.pixels.data(), whole.width, whole.height);
    }
    return found->second;
}

}  // namespace wardrobe
}  // namespace pce
