// Weaker shakes and flashes, for those whom they trouble. Nothing of the game's rules hangs on either.
#include <string.h>

#include "encore/feature_events.h"
#include "encore/features.h"
#include "paper_cut/comfort_setting.h"

static const pce::paper_cut::Setting s_ShakeSetting("less_shake");
static const pce::paper_cut::Setting s_FlashesSetting("less_flashing");

namespace {

const f32 SHAKE_SIZE = 1.0f / 3.0f;
const f32 FLASH_STRENGTH = 0.25f;
const s32 FLASH_MSEC = 500;
const f32 FLASH_LIGHT = 3.0f * 160.0f / 255.0f;  // of red, green and blue together

/**
 * Whether the effect is one that lights up the screen for a moment. The effects' names say it: these are the words for it in
 * the names of all of the game's effects. Lights that stay on (sun, spotlights, lamps) and the glitter of stars are not among them.
 */
bool IsFlash(const char* name) {
    static const char* const PARTS[] = {"Flash", "Thunder", "Explosion", "Bakuhatu", "Alarm", "Flickering", "Spark", "Blast", "Lightning",
                                        "Shockwave", "BTL_Beam", "Laser", "White_Wave", "Condition_Bomb", "S8_055_Lightpillar"};
    for (const char* part : PARTS) {
        if (strstr(name, part) != nullptr) {
            return true;
        }
    }
    return false;
}

}  // namespace

f32 pce_GetShakeSize() { return s_ShakeSetting.IsOn() ? SHAKE_SIZE : 1.0f; }

void pce_DimFlash(const char* name, f32* color) {
    if (s_FlashesSetting.IsOn() && name != nullptr && IsFlash(name)) {
        color[3] *= FLASH_STRENGTH;
    }
}

void pce_DimCover(f32* color, bool isLeaving, s32 msec) {
    // A flash is a bright cover that is there at once and gone within half a second (Paper Cut's portFadeIsFlash). It gets
    // thinner. The long white fades stay, and so does a cover that comes: the game changes the scene behind it.
    const bool isFlash = isLeaving && msec > 0 && msec < FLASH_MSEC && color[0] + color[1] + color[2] >= FLASH_LIGHT;
    if (isFlash && s_FlashesSetting.IsOn()) {
        color[3] *= FLASH_STRENGTH;
    }
}
