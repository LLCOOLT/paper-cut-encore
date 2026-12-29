// What Paper Cut's settings page leaves out in this game: things the game does by itself, and those that are about the
// GameCube's disc and its hardware. A row that would do nothing is never shown.
#include <string.h>

#include "port/companion.h"
#include "port/labs.h"
#include "wide_picture/wide_picture.h"
#if defined(PCE_USE_SDL3)
#include <SDL3/SDL_system.h>
#endif

namespace {

/** Paper Cut's listed features (settings/settings_layout.cpp). */
const char* const FEATURES[] = {
    // The remake's soundtrack and sounds in place of the GameCube's: here they are the game's own.
    "remake_music",
    // Larger pictures for those of the GameCube's disc.
    "hd_textures",
};

/** Only a tablet can be held upright: a phone always lies down (features/mobile_display). */
bool IsNoTablet() {
#if defined(PCE_USE_SDL3)
    return !SDL_IsTablet();
#else
    return true;
#endif
}

bool IsNotWide() { return !wide_picture::IsWideWanted(); }

const struct {
    const char* tab;
    const char* label;                  // the row's or the section's, as it was added
    bool (*isHiddenNow)() = nullptr;    // null: always
} ROWS[] = {
    // The game's picture is 16:9 by itself and made 30 times a second: "Aspect ratio", "Pictures a second" and "Picture
    // size" (features/wide_picture, smooth_motion, sharpness) are this game's rows for the same things.
    {"Display", "Widescreen"},
    {"Display", "Frame rate"},
    {"Display", "Widescreen HUD at the edges", IsNotWide},
    {"Graphics", "Internal resolution"},
    {"Graphics", "Supersampling"},
    {"Display", "Bars where a scene ends", IsNotWide},
    {"Display", "Orientation", IsNoTablet},
    // Each picture waits here for what it needs.
    {"Graphics", "Wait for graphics to load"},
    // The game's own characters have shadows of their shape from the lights around them, and outlines of their own.
    {"Graphics", "Paper shadows"},
    {"Graphics", "Smooth paper edges"},
    // The mix is made at 48000 a second here, whatever the device takes (sdk/src/audio).
    {"Audio", "Output rate"},
    // The game has this badge itself.
    {"Audio", "Nostalgic Tunes"},
    // Hooktail fears frogs in every language of this game, and no text of it speaks of crickets.
    {"Gameplay", "Hooktail fears frogs"},
    // The game has both itself; what lies in their panels ("Japanese screen flashes", "Ask your partner") are rows then.
    {"Gameplay", "Japanese bad ending"},
    {"Enhancements", "Partner hint"},
    // Everybody has a voice of their own in this game's messages.
};

int IsFeatureNotHere(const char* id) {
    for (const char* const known : FEATURES) {
        if (strcmp(id, known) == 0) {
            return 1;
        }
    }
#if !defined(__ANDROID__)
    // Its row stands in that of the second screen, which only an Android handheld has.
    return strcmp(id, "second_screen_controls") == 0 && portCompanionDualScreen() == 0;
#else
    return 0;
#endif
}

int IsRowNotHere(const char* tab, const char* label) {
    if (tab == nullptr || label == nullptr) {
        return 0;
    }
    for (const auto& row : ROWS) {
        if (strcmp(label, row.label) == 0 && strcmp(tab, row.tab) == 0) {
            return row.isHiddenNow == nullptr || row.isHiddenNow() ? 1 : 0;
        }
    }
    return 0;
}

const bool s_IsSet = [] {
    gPortLabNotHere = IsFeatureNotHere;
    gPortSettingNotHere = IsRowNotHere;
    return true;
}();

}  // namespace
