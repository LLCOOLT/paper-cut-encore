// Leaves out parts of the lighting that cost the graphics card much. The game itself has rooms without shadows from the sun,
// without shade in the corners and without lamps, so its renderer can do without each of them. Not looked at in a room yet.
#include "picture_quality/lamp_shadows.h"

#include <stdio.h>
#include <stdlib.h>

#include <algorithm>
#include <atomic>
#include <string>

#include "encore/features.h"
#include "encore/picture_events.h"
#include "frame_times/frame_times.h"
#include "framework/kit.h"
#include "gfx/manager.h"
#include "hud/hud.h"
#include "port/remaster.h"
#include "pouch/pouch.h"

using pce::features::ReadLines;
using pce::features::WriteLines;

namespace {

enum { QUALITY_FULL, QUALITY_BALANCED, QUALITY_LIGHT, QUALITY_AUTO, QUALITY_CUSTOM };  // the order of options.txt
enum { LIGHTING_FULL, LIGHTING_LIGHTER, LIGHTING_OFF };

const char* const FILE_NAME = "picture_quality-auto.txt";

std::atomic<s32> s_AutoQuality(QUALITY_FULL);  // the drawing reads it in threads of its own

s32 GetQuality() {
    const s32 quality = pce_GetOption("picture_quality.quality");
    return quality == QUALITY_AUTO ? s_AutoQuality.load(std::memory_order_relaxed) : quality;
}

s32 GetLighting() {
    const s32 quality = GetQuality();
    if (quality == QUALITY_CUSTOM) {
        return pce_GetOption("picture_quality.lighting");
    }
    return quality == QUALITY_LIGHT ? LIGHTING_LIGHTER : LIGHTING_FULL;
}

bool IsDetailLighter() {
    const s32 quality = GetQuality();
    return quality == QUALITY_CUSTOM ? pce_GetOption("picture_quality.detail") != 0 : quality != QUALITY_FULL;
}

// ---------------------------------------------------------------------------------------------------------------------
// Shadow maps
// ---------------------------------------------------------------------------------------------------------------------

const s32 SMALL_SHADOWS = 11;  // the set of the shadow map sizes with 256 by 256

s32 s_OwnShadows[2] = {-1, -1};   // the game's sets, for the large and the small screen
s32 s_UsedShadows[2] = {-1, -1};  // those that stand in for them

s32 s_LampShadows = 448;

/**
 * Paper Cut's "High-resolution shadows" makes the lamps' shadow maps larger. The sun's stay the game's 1024 by 1024: with twice that, no
 * room and no stage looked different. A lighter quality makes them smaller.
 */
void PickShadowSize() {
    gfx::Manager* manager = gfx::g_Manager;
    const s32 now[2] = {manager->m_ShadowMapSizeSet, manager->m_ShadowMapSizeSetMobile};
    const bool isSmall = IsDetailLighter(), isLarge = !isSmall && portRemasterShadowsOn();
    if (const s32 lamps = isLarge ? 896 : 448; lamps != s_LampShadows) {
        s_LampShadows = lamps;
        manager->m_ShadowMapSizeSetChanged = true;  // makes all of them anew
    }
    s32 wanted[2];
    for (int i = 0; i < 2; i++) {
        if (now[i] != s_UsedShadows[i]) {
            s_OwnShadows[i] = now[i];  // each room's own settings pick the sets anew
        }
        wanted[i] = isSmall ? std::max(s_OwnShadows[i], SMALL_SHADOWS) : s_OwnShadows[i];
        s_UsedShadows[i] = wanted[i];
    }
    if (wanted[0] != now[0]) {
        manager->setShadowMapSizeSet(wanted[0]);
    }
    if (wanted[1] != now[1]) {
        manager->setShadowMapSizeSetMobile(wanted[1]);
    }
}

// ---------------------------------------------------------------------------------------------------------------------
// Auto
// ---------------------------------------------------------------------------------------------------------------------

const f32 SETTLE = 3000.0f;    // milliseconds of play that don't count, after a menu or in a new room
const f32 MEASURE = 10000.0f;
const f32 SLOW = 1000.0f / 30.0f * 1.12f;  // on average: the game wants 30 pictures a second

f32 s_Settled, s_Measured;
s32 s_Frames;

void SetAuto(s32 quality) {
    s_AutoQuality = quality;
    s_Settled = s_Measured = 0.0f;
    s_Frames = 0;
}

/** Goes one step lower after ten slow seconds of play. It never goes up again by itself, or it would go up and down. */
void Judge() {
    static bool s_WasAuto = false;
    const bool isAuto = pce_GetOption("picture_quality.quality") == QUALITY_AUTO;
    if (isAuto != s_WasAuto) {
        // Found out anew when the player picks it, else as it was when the program ended.
        static bool s_IsStart = true;
        s32 quality = QUALITY_FULL;
        if (s_IsStart && isAuto) {
            for (const std::string& line : ReadLines(FILE_NAME)) {
                quality = std::clamp(atoi(line.c_str()), static_cast<int>(QUALITY_FULL), static_cast<int>(QUALITY_LIGHT));
            }
        } else if (!isAuto) {
            WriteLines(FILE_NAME, {});
        }
        SetAuto(quality);
        s_WasAuto = isAuto;
    }
    if (pce_GetOption("picture_quality.quality") != QUALITY_AUTO || s_AutoQuality == QUALITY_LIGHT) {
        return;
    }
    if (!pce::hud::IsFieldFree() && !pce::hud::IsInBattle()) {
        SetAuto(s_AutoQuality);
        return;
    }
    const f32 frame = frame_times::GetLast().needed;
    if (s_Settled < SETTLE) {
        s_Settled += frame;
        return;
    }
    s_Measured += frame;
    s_Frames++;
    if (s_Measured < MEASURE) {
        return;
    }
    if (s_Measured / static_cast<f32>(s_Frames) > SLOW) {
        SetAuto(s_AutoQuality + 1);
        WriteLines(FILE_NAME, {std::to_string(s_AutoQuality)});
    } else {
        SetAuto(s_AutoQuality);
    }
}

pce::features::EachFrame s_Frame([] {
    if (gfx::g_Manager == nullptr) {
        return;
    }
    Judge();
    PickShadowSize();
});

}  // namespace

int pce_GetLampShadowSize() { return s_LampShadows; }

void pce_NoteLampShadows(int count) {
    static const bool s_IsWanted = getenv("TTYD_LAMP_SHADOWS") != nullptr;
    static std::string s_Room;
    if (s_IsWanted && count > 0 && pouch::g_PouchData != nullptr && s_Room != pouch::g_PouchData->mapName.c_str()) {
        s_Room = pouch::g_PouchData->mapName.c_str();
        fprintf(stderr, "[shadows] %s: %d lamps\n", s_Room.c_str(), count);
    }
}

bool pce_DrawsSunShadows() { return GetLighting() == LIGHTING_FULL; }

bool pce_DrawsLamps() { return GetLighting() != LIGHTING_OFF; }

bool pce_DrawsCornerShade() { return !IsDetailLighter(); }

f32 pce_GetGlowShare() { return IsDetailLighter() ? 0.6f : 1.0f; }
