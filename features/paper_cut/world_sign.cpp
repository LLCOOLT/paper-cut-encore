// The sign of a thing that belongs to another world of an Archipelago session: six discs of different colours in a ring, drawn
// here (Paper Cut makes it from the game's own coin: art/recipes/archipelago.recipe).
#include "world_sign.h"

#include <math.h>
#include <string.h>

#include <algorithm>
#include <string>

#include "new_items/items.h"
#include "new_items/own_icons.h"
#include "paper_cut/game_pictures.h"
#include "wld/fld/item/data.h"

namespace {

using pce::new_items::ICON_SIZE;

const float RADIUS = ICON_SIZE * 0.185f, EDGE = ICON_SIZE * 0.028f, RING = ICON_SIZE * 0.3f;
const u8 COLORS[6][3] = {{217, 84, 78}, {226, 146, 70}, {238, 214, 92}, {116, 186, 104}, {88, 146, 214}, {170, 118, 196}};
const u8 EDGE_COLOR[3] = {58, 36, 8};

bool DrawSign(u8* rgba) {
    const int SAMPLES = 3;  // a side
    memset(rgba, 0, ICON_SIZE * ICON_SIZE * 4);
    for (int y = 0; y < ICON_SIZE; y++) {
        for (int x = 0; x < ICON_SIZE; x++) {
            float sum[4] = {};
            for (int s = 0; s < SAMPLES * SAMPLES; s++) {
                const float px = x + (s % SAMPLES + 0.5f) / SAMPLES - ICON_SIZE * 0.5f, py = y + (s / SAMPLES + 0.5f) / SAMPLES - ICON_SIZE * 0.5f;
                for (int disc = 5; disc >= 0; disc--) {  // the first lies on top
                    const float angle = disc * static_cast<float>(M_PI) / 3.0f;
                    const float dx = px - sinf(angle) * RING, dy = py + cosf(angle) * RING;
                    const float distance = sqrtf(dx * dx + dy * dy);
                    if (distance > RADIUS) {
                        continue;
                    }
                    // Lighter towards the top left, as the game's own round things are.
                    const float light = distance > RADIUS - EDGE ? 1.0f : std::clamp(1.0f - (dx + dy) / RADIUS * 0.16f, 0.8f, 1.2f);
                    const u8* const color = distance > RADIUS - EDGE ? EDGE_COLOR : COLORS[disc];
                    for (int c = 0; c < 3; c++) {
                        sum[c] += std::min(color[c] * light, 255.0f);
                    }
                    sum[3] += 1.0f;
                    break;
                }
            }
            u8* const pixel = rgba + (y * ICON_SIZE + x) * 4;
            if (sum[3] > 0.0f) {
                for (int c = 0; c < 3; c++) {
                    pixel[c] = static_cast<u8>(sum[c] / sum[3]);
                }
                pixel[3] = static_cast<u8>(255.0f * sum[3] / (SAMPLES * SAMPLES));
            }
        }
    }
    return true;
}

/** One of the game's flat icons in the size of an item's: each pixel the mean of the four places in it. */
bool ReadFlatIcon(const char* icon, u8* rgba) {
    int width = 0, height = 0;
    const auto picture = pce::paper_cut::GetIconByName(icon, ICON_SIZE, &width, &height);
    if (picture == nullptr || width <= 0 || height <= 0) {
        return false;
    }
    const int longer = std::max(width, height);
    for (int y = 0; y < ICON_SIZE; y++) {
        for (int x = 0; x < ICON_SIZE; x++) {
            int sum[4] = {};
            for (int s = 0; s < 4; s++) {
                const int px = (4 * x + 1 + s % 2 * 2) * longer / (4 * ICON_SIZE) - (longer - width) / 2;
                const int py = (4 * y + 1 + s / 2 * 2) * longer / (4 * ICON_SIZE) - (longer - height) / 2;
                if (px < 0 || py < 0 || px >= width || py >= height) {
                    continue;
                }
                const u8* const from = &(*picture)[static_cast<size_t>(py * width + px) * 4];
                for (int c = 0; c < 3; c++) {
                    sum[c] += from[c] * from[3];
                }
                sum[3] += from[3];
            }
            u8* const pixel = rgba + (y * ICON_SIZE + x) * 4;
            for (int c = 0; c < 3; c++) {
                pixel[c] = static_cast<u8>(sum[3] > 0 ? sum[c] / sum[3] : 0);
            }
            pixel[3] = static_cast<u8>(sum[3] / 4);
        }
    }
    return true;
}

}  // namespace

namespace pce {
namespace paper_cut {

void PutSign(const char* id) {
    if (auto* const row = const_cast<wld::fld::data::ItemData*>(new_items::GetRow(id))) {
        row->icon = new_items::PutIcon("ICON_PCE_OTHER_WORLD", row->icon, DrawSign);
    }
}

void PutPicture(const char* id, const char* icon) {
    if (auto* const row = const_cast<wld::fld::data::ItemData*>(new_items::GetRow(id))) {
        // The things that lie about take their pictures from a file of their own, which has none of the flat icons.
        row->icon = new_items::PutIcon(std::string("ICON_") + id, row->icon, [icon](u8* rgba) { return ReadFlatIcon(icon, rgba); });
    }
}

}  // namespace paper_cut
}  // namespace pce
