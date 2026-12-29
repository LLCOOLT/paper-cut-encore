// Paper Cut's rows that bring the remake into the GameCube game: its look, its menus, its rooms, its texts. This game is the
// remake, so they would switch on what is there already. The other way round can't be done: the GameCube game's models,
// rooms, pictures and lines aren't in this game's files, and none of them may come with the program. So no such row is
// shown. The rules of the remake that this game can go without are in original_rules.inc.
#include <string.h>

#include <algorithm>
#include <iterator>

#include "framework/kit.h"
#include "port/labs.h"

namespace {

/** Paper Cut's listed features: their rows and what the pages say about them. */
const char* const FEATURES[] = {
    "remake_models",         // Remake characters: Characters, Enemies, Items, Effects, Detail
    "remake_icons",          // Remake menus: Menus and windows, Icons, HUD, Battle icons, Tattle pictures, Title screen
    "remake_maps",           // Remake rooms: Maps, Objects, Lighting, Shadows, Cameras, Battle shadows
    "remake_chapter_cards",
};

const struct {
    const char* tab;
    const char* label;  // as it was added
} ROWS[] = {
    {"Language", "Text from the remake"},
    {"Enhancements", "Link the remake"},
    {"Enhancements", "Remake place names"},
    {"Audio", "Remake music"},
    {"Audio", "Remake sound effects"},
    // Star Power, First Attack's cost and Hammer Throw at once: the first is counted another way by this game, which
    // has no numbers for the GameCube's way.
    {"Enhancements", "Remake balance"},
    // These are in the rooms of this game.
    {"Enhancements", "New Save and Heart Blocks"},
    {"Enhancements", "New ambush battles"},
    // They are this game's prices; the way back is original_badge_prices.
    {"Enhancements", "Remake: badge prices"},
};

int (*s_LabBefore)(const char* id);
int (*s_RowBefore)(const char* tab, const char* label);

int IsFeatureNotHere(const char* id) {
    return std::any_of(std::begin(FEATURES), std::end(FEATURES), [id](const char* known) { return strcmp(id, known) == 0; }) ||
           (s_LabBefore != nullptr && s_LabBefore(id) != 0);
}

int IsRowNotHere(const char* tab, const char* label) {
    if (tab != nullptr && label != nullptr) {
        for (const auto& row : ROWS) {
            if (strcmp(label, row.label) == 0 && strcmp(tab, row.tab) == 0) {
                return 1;
            }
        }
    }
    return s_RowBefore != nullptr ? s_RowBefore(tab, label) : 0;
}

/** Asked before the other list of this kind (device_not_here.cpp), which is asked after it. */
void SetLists() {
    if (gPortLabNotHere != IsFeatureNotHere) {
        s_LabBefore = gPortLabNotHere;
        gPortLabNotHere = IsFeatureNotHere;
    }
    if (gPortSettingNotHere != IsRowNotHere) {
        s_RowBefore = gPortSettingNotHere;
        gPortSettingNotHere = IsRowNotHere;
    }
}

// At once, for the pages before the game; and at the first frame, as the other list may have taken the place since.
[[maybe_unused]] const bool s_IsSet = (SetLists(), true);
pce::features::EachFrame s_Frame([] {
    static bool s_IsDone = false;
    if (!s_IsDone) {
        s_IsDone = true;
        SetLists();
    }
});

}  // namespace
