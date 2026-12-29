#include "figure.h"

#include <math.h>

#include <algorithm>

namespace pce {
namespace play_as_anims {
namespace {

/** The colour of `picture` at a place between its pixels, multiplied by its alpha. */
void Sample(const png::Picture& picture, f32 x, f32 y, f32* out) {
    const f32 left = floorf(x), top = floorf(y);
    for (int i = 0; i < 4; i++) {
        const int px = static_cast<int>(left) + (i & 1), py = static_cast<int>(top) + (i >> 1);
        if (px < 0 || py < 0 || px >= picture.width || py >= picture.height) {
            continue;
        }
        const f32 share = ((i & 1) != 0 ? x - left : 1.0f - (x - left)) * ((i >> 1) != 0 ? y - top : 1.0f - (y - top));
        const u8* pixel = &picture.pixels[(static_cast<size_t>(py) * picture.width + px) * 4];
        const f32 alpha = pixel[3] / 255.0f * share;
        for (int c = 0; c < 3; c++) {
            out[c] += pixel[c] * alpha;
        }
        out[3] += alpha;
    }
}

}  // namespace

png::Picture DrawFigure(const Figure& figure, const std::map<std::string, png::Picture>& textures, s32 height) {
    png::Picture picture;
    f32 left = 1.0e9f, right = -1.0e9f, top = -1.0e9f, bottom = 1.0e9f;
    for (const Figure::Piece& piece : figure.pieces) {
        for (int i = 0; i < 4; i++) {
            const f32 x = piece.x + (i & 1) * piece.rightX + (i >> 1) * piece.downX, y = piece.y + (i & 1) * piece.rightY + (i >> 1) * piece.downY;
            left = std::min(left, x);
            right = std::max(right, x);
            top = std::max(top, y);
            bottom = std::min(bottom, y);
        }
    }
    if (right <= left || top <= bottom || height <= 0) {
        return picture;
    }
    const f32 scale = height / (top - bottom);
    const s32 width = static_cast<s32>(ceilf((right - left) * scale));
    std::vector<f32> sum(static_cast<size_t>(width) * height * 4);
    for (const Figure::Piece& piece : figure.pieces) {
        const auto found = textures.find(piece.texture);
        const f32 det = piece.rightX * piece.downY - piece.rightY * piece.downX;
        if (found == textures.end() || fabsf(det) < 1.0e-6f) {
            continue;
        }
        const png::Picture& texture = found->second;
        for (s32 y = 0; y < height; y++) {
            for (s32 x = 0; x < width; x++) {
                const f32 dx = left + (x + 0.5f) / scale - piece.x, dy = top - (y + 0.5f) / scale - piece.y;
                const f32 u = (dx * piece.downY - dy * piece.downX) / det, v = (piece.rightX * dy - piece.rightY * dx) / det;
                if (u < 0.0f || v < 0.0f || u > 1.0f || v > 1.0f) {
                    continue;
                }
                f32 over[4] = {};
                Sample(texture, u * texture.width - 0.5f, v * texture.height - 0.5f, over);
                f32* pixel = &sum[(static_cast<size_t>(y) * width + x) * 4];
                for (int c = 0; c < 4; c++) {
                    pixel[c] = over[c] + pixel[c] * (1.0f - over[3]);
                }
            }
        }
    }
    // The pictures of the parts are clear round their edges: cut that off.
    s32 x0 = width, x1 = 0, y0 = height, y1 = 0;
    for (s32 y = 0; y < height; y++) {
        for (s32 x = 0; x < width; x++) {
            if (sum[(static_cast<size_t>(y) * width + x) * 4 + 3] > 0.1f) {
                x0 = std::min(x0, x);
                x1 = std::max(x1, x + 1);
                y0 = std::min(y0, y);
                y1 = std::max(y1, y + 1);
            }
        }
    }
    if (x1 <= x0 || y1 <= y0) {
        return picture;
    }
    picture.width = x1 - x0;
    picture.height = y1 - y0;
    picture.pixels.resize(static_cast<size_t>(picture.width) * picture.height * 4);
    for (s32 y = y0; y < y1; y++) {
        for (s32 x = x0; x < x1; x++) {
            const f32* from = &sum[(static_cast<size_t>(y) * width + x) * 4];
            u8* to = &picture.pixels[(static_cast<size_t>(y - y0) * picture.width + (x - x0)) * 4];
            for (int c = 0; c < 3; c++) {
                to[c] = from[3] > 0.0f ? static_cast<u8>(std::min(from[c] / from[3] + 0.5f, 255.0f)) : 0;
            }
            to[3] = static_cast<u8>(std::min(from[3] * 255.0f + 0.5f, 255.0f));
        }
    }
    return picture;
}

}  // namespace play_as_anims
}  // namespace pce
