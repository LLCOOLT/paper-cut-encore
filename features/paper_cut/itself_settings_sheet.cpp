// The sheet of the pause menu's Settings page without the panel for the game's own three buttons: Paper Cut's rows
// (settings_tab.cpp) take the whole page, and the panel with its two white boxes would lie behind them. The panel is part of
// the sheet's picture, which is made from the player's copy here: the cloth and its pattern go on below the panel, and the
// pattern repeats, so the rows below are laid over the panel, each with the colour that the sheet has at its height.
#include <string.h>

#include <algorithm>
#include <iterator>
#include <vector>

#include "../../host/src/vulkan/tiling.h"
#include "mods/pictures.h"

namespace {

using pce::mods::Picture;

const s32 WIDTH = 1780, HEIGHT = 930;  // of the picture that these places are for
const s32 LEFT = 264, RIGHT = 1516, TOP = 82, BOTTOM = 536;  // the panel, with some room
const s32 PERIOD = 164;                // of the pattern, downwards
const u32 BC3 = 0x1c, RGBA8 = 0x0b;    // the game's numbers for the channels

/** The texture's place in memory, which the game's header keeps to itself. */
struct TextureParts {
    u8 reserved00[0x10];
    u8 flags;  // bit 0: `layout` is set
    u8 reserved11[0x34 - 0x11];
    u32 layout;  // bits 0-2: the height of a block as a power of two
    u8 reserved38[0x70 - 0x38];
    const u8* const* levels;
};
static_assert(offsetof(TextureParts, levels) == 0x70, "as nn::gfx::ResTexture");

/** Four by four pixels of a BC3 picture. */
void Unpack(const u8* block, u8* to, size_t pitch) {
    s32 alpha[8] = {block[0], block[1]};
    for (s32 i = 1; i < 7; i++) {
        alpha[i + 1] = alpha[0] > alpha[1] ? ((7 - i) * alpha[0] + i * alpha[1]) / 7 : i < 5 ? ((5 - i) * alpha[0] + i * alpha[1]) / 5 : i == 5 ? 0 : 255;
    }
    u64 alphaBits = 0;
    memcpy(&alphaBits, block + 2, 6);
    u16 ends[2];
    u32 bits;
    memcpy(ends, block + 8, 4);
    memcpy(&bits, block + 12, 4);
    s32 colors[4][3];
    for (s32 i = 0; i < 2; i++) {
        const s32 r = ends[i] >> 11, g = ends[i] >> 5 & 63, b = ends[i] & 31;
        colors[i][0] = r << 3 | r >> 2;
        colors[i][1] = g << 2 | g >> 4;
        colors[i][2] = b << 3 | b >> 2;
    }
    for (s32 c = 0; c < 3; c++) {
        colors[2][c] = (2 * colors[0][c] + colors[1][c]) / 3;
        colors[3][c] = (colors[0][c] + 2 * colors[1][c]) / 3;
    }
    for (s32 i = 0; i < 16; i++) {
        u8* pixel = to + static_cast<size_t>(i / 4) * pitch + (i % 4) * 4;
        for (s32 c = 0; c < 3; c++) {
            pixel[c] = static_cast<u8>(colors[bits >> (2 * i) & 3][c]);
        }
        pixel[3] = static_cast<u8>(alpha[alphaBits >> (3 * i) & 7]);
    }
}

struct Color {
    f32 c[3];
};

/** What each row's colour is between two columns, evened out over some rows. */
std::vector<Color> MeasureRows(const std::vector<u8>& pixels, s32 from, s32 to) {
    const s32 REACH = 9;
    std::vector<Color> rows(HEIGHT), even(HEIGHT);
    for (s32 y = 0; y < HEIGHT; y++) {
        for (s32 c = 0; c < 3; c++) {
            u32 sum = 0;
            for (s32 x = from; x < to; x++) {
                sum += pixels[static_cast<size_t>(y * WIDTH + x) * 4 + c];
            }
            rows[y].c[c] = static_cast<f32>(sum) / (to - from);
        }
    }
    for (s32 y = 0; y < HEIGHT; y++) {
        const s32 first = std::max(y - REACH, 0), last = std::min(y + REACH, HEIGHT - 1);
        for (s32 c = 0; c < 3; c++) {
            f32 sum = 0.0f;
            for (s32 i = first; i <= last; i++) {
                sum += rows[i].c[c];
            }
            even[y].c[c] = sum / (last - first + 1);
        }
    }
    return even;
}

bool TakePanelAway(const nn::gfx::ResTexture& texture, Picture* picture) {
    const nn::gfx::TextureInfo& info = texture.GetTextureInfo();
    if (info.GetWidth() != WIDTH || info.GetHeight() != HEIGHT ||
        static_cast<u32>(info.GetImageFormat()) >> 8 != BC3) {
        return false;  // another version's picture
    }
    const TextureParts& parts = reinterpret_cast<const TextureParts&>(texture);
    pce::vk::TextureShape shape;
    shape.width = WIDTH;
    shape.height = HEIGHT;
    shape.levels = static_cast<u32>(info.GetMipCount());
    shape.blockWidth = shape.blockHeight = 4;
    shape.blockBytes = 16;
    shape.gobHeightLog2 = (parts.flags & 1) != 0 ? static_cast<int>(parts.layout & 7) : -1;
    const pce::vk::TileLevel level = pce::vk::ComputeTileLayout(shape).levels[0];
    std::vector<u8> blocks(static_cast<size_t>(level.columns) * level.rows * 16);
    pce::vk::Detile(level, 16, parts.levels[0], blocks.data());

    // (the last row of blocks reaches two pixels below the picture)
    const s32 columns = WIDTH / 4, rows = (HEIGHT + 3) / 4;
    std::vector<u8> pixels(static_cast<size_t>(columns) * 4 * rows * 4 * 4);
    for (s32 y = 0; y < rows; y++) {
        for (s32 x = 0; x < columns; x++) {
            Unpack(&blocks[(static_cast<size_t>(y) * level.columns + x) * 16], &pixels[static_cast<size_t>(y * WIDTH + x) * 16], WIDTH * 4);
        }
    }
    pixels.resize(static_cast<size_t>(WIDTH) * HEIGHT * 4);

    // The light falls on the upper left corner, so the colour at the left counts there.
    const std::vector<Color> atLeft = MeasureRows(pixels, LEFT - 84, LEFT - 2), atRight = MeasureRows(pixels, RIGHT + 2, RIGHT + 166);
    for (s32 y = TOP; y < BOTTOM; y++) {
        const s32 from = BOTTOM + (y - BOTTOM % PERIOD + PERIOD) % PERIOD;
        for (s32 x = LEFT; x < RIGHT; x++) {
            const f32 left = std::max(1.0f - (x - LEFT) / 140.0f, 0.0f);
            for (s32 c = 0; c < 3; c++) {
                const f32 change = (atLeft[y].c[c] - atLeft[from].c[c]) * left + (atRight[y].c[c] - atRight[from].c[c]) * (1.0f - left);
                pixels[static_cast<size_t>(y * WIDTH + x) * 4 + c] =
                    static_cast<u8>(std::clamp(pixels[static_cast<size_t>(from * WIDTH + x) * 4 + c] + change, 0.0f, 255.0f));
            }
        }
    }
    picture->channels = RGBA8;
    picture->width = WIDTH;
    picture->height = HEIGHT;
    picture->levels.push_back(std::move(pixels));
    return true;
}

[[maybe_unused]] const bool s_IsSet = (pce::mods::AddPictureChange("Sheet_Setting", TakePanelAway), true);

}  // namespace
