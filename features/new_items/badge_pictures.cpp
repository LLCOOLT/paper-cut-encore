#include "new_items/badge_pictures.h"

#include <math.h>
#include <string.h>

#include <algorithm>

#include "new_items/items.h"
#include "new_items/own_icons.h"
#include "paper_cut/game_pictures.h"
#include "wld/fld/data/item_data.h"
#include "wld/fld/item/data.h"

namespace pce {
namespace new_items {

namespace {

struct Pixels {
    std::shared_ptr<const std::vector<uint8_t>> rgba;
    int width = 0, height = 0;
};

bool Read(const std::string& badge, Pixels* picture) {
    picture->rgba = paper_cut::GetIconByName(badge.c_str(), ICON_SIZE, &picture->width, &picture->height);
    return picture->rgba != nullptr && picture->width > 0 && picture->height > 0;
}

/** The colour at a place from 0 to 1, between its four nearest pixels: red, green, blue from 0 to 1, and how much it covers. */
void Sample(const Pixels& picture, float u, float v, float color[4]) {
    const float x = u * static_cast<float>(picture.width) - 0.5f, y = v * static_cast<float>(picture.height) - 0.5f;
    const int left = static_cast<int>(floorf(x)), top = static_cast<int>(floorf(y));
    std::fill(color, color + 4, 0.0f);
    for (int i = 0; i < 4; i++) {
        const int column = left + i % 2, row = top + i / 2;
        if (column < 0 || row < 0 || column >= picture.width || row >= picture.height) {
            continue;
        }
        const float across = x - static_cast<float>(left), down = y - static_cast<float>(top);
        const uint8_t* const pixel = &(*picture.rgba)[static_cast<size_t>(row * picture.width + column) * 4];
        const float covers = static_cast<float>(pixel[3]) / 255.0f * (i % 2 != 0 ? across : 1.0f - across) * (i / 2 != 0 ? down : 1.0f - down);
        for (int c = 0; c < 3; c++) {
            color[c] += static_cast<float>(pixel[c]) / 255.0f * covers;
        }
        color[3] += covers;
    }
    for (int c = 0; c < 3 && color[3] > 0.0f; c++) {
        color[c] /= color[3];
    }
}

void Put(const float color[4], u8* pixel) {
    for (int c = 0; c < 4; c++) {
        pixel[c] = static_cast<u8>(std::clamp(color[c], 0.0f, 1.0f) * 255.0f + 0.5f);
    }
}

/** The hue turned, how light and how colourful it is kept. */
void Turn(float color[4], float degrees) {
    const float most = std::max({color[0], color[1], color[2]}), least = std::min({color[0], color[1], color[2]}), range = most - least;
    if (range < 0.08f || most <= 0.0f) {
        return;
    }
    float hue = most == color[0] ? (color[1] - color[2]) / range : most == color[1] ? (color[2] - color[0]) / range + 2.0f : (color[0] - color[1]) / range + 4.0f;
    hue = fmodf(hue + degrees / 60.0f + 12.0f, 6.0f);
    for (int c = 0; c < 3; c++) {
        // How far the hue is from this colour's own: red 0, green 2, blue 4.
        float away = fabsf(hue - 2.0f * static_cast<float>(c));
        away = std::min(away, 6.0f - away);
        color[c] = least + range * std::clamp(2.0f - away, 0.0f, 1.0f);
    }
}

void Show(const std::string& id, const std::string& like, std::function<bool(u8* rgba)> read) {
    wld::fld::data::ItemData* const row = const_cast<wld::fld::data::ItemData*>(GetRow(id));
    const wld::fld::data::ItemData* const look = GetRow(like);  // (the game's own search finds nothing yet while the table is made)
    if (row != nullptr && look != nullptr) {
        row->icon = PutIcon("ICON_" + id, look->icon, std::move(read));
    }
}

}  // namespace

void ShowFolded(const std::string& id, const std::string& first, const std::string& second) {
    Show(id, first, [first, second](u8* rgba) {
        Pixels parts[2];
        if (!Read(first, &parts[0]) || !Read(second, &parts[1])) {
            return false;
        }
        for (int y = 0; y < ICON_SIZE; y++) {
            for (int x = 0; x < ICON_SIZE; x++) {
                const float size = static_cast<float>(ICON_SIZE);
                const float over = static_cast<float>(x + y + 1 - ICON_SIZE) * 0.7071f;  // the pixels from the diagonal
                float color[4];
                Sample(parts[over < 0.0f ? 0 : 1], (static_cast<float>(x) + 0.5f) / size, (static_cast<float>(y) + 0.5f) / size, color);
                if (fabsf(over) < 2.0f && color[3] > 0.1f) {
                    for (int c = 0; c < 3; c++) {
                        color[c] = color[c] * 0.45f + 0.55f;
                    }
                }
                Put(color, rgba + static_cast<size_t>(y * ICON_SIZE + x) * 4);
            }
        }
        return true;
    });
}

void ShowTurned(const std::string& id, const std::string& like, float degrees) {
    Show(id, like, [like, degrees](u8* rgba) {
        Pixels picture;
        if (!Read(like, &picture)) {
            return false;
        }
        for (int i = 0; i < ICON_SIZE * ICON_SIZE; i++) {
            const float size = static_cast<float>(ICON_SIZE);
            float color[4];
            Sample(picture, (static_cast<float>(i % ICON_SIZE) + 0.5f) / size, (static_cast<float>(i / ICON_SIZE) + 0.5f) / size, color);
            Turn(color, degrees);
            Put(color, rgba + static_cast<size_t>(i) * 4);
        }
        return true;
    });
}

}  // namespace new_items
}  // namespace pce
