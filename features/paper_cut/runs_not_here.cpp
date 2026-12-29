// Rows of Paper Cut's modes and practice tools that can do nothing in this game, and aren't shown.
#include <string.h>

#include <algorithm>
#include <iterator>

#include "framework/kit.h"
#include "port/labs.h"

namespace {

/** Paper Cut's listed features. */
const char* const FEATURES[] = {
    // A video of a replay is made from the replay's own page here (features/replays).
    "video_export",
};

const struct {
    const char* tab;
    const char* label;  // as it was added
} ROWS[] = {
    // This game has him there by itself, under the same conditions. Without him: original_whacka.
    {"Modes", "Whacka in the Pit"},
    // A new batch of prizes each time the crane has given all is this game's own way. One batch: original_crane.
    {"Modes", "Crane game prizes"},
    // The words are this game's own: "Hooktail fears frogs" of features/gamecube_versions changes them.
    {"Gameplay", "Hooktail fears frogs"},
};

int (*s_Before)(const char* id);
int (*s_RowBefore)(const char* tab, const char* label);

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

int IsNotHere(const char* id) {
    return std::any_of(std::begin(FEATURES), std::end(FEATURES), [id](const char* known) { return strcmp(id, known) == 0; }) ||
           (s_Before != nullptr && s_Before(id) != 0);
}

/**
 * The lists of this kind ask each other. The others (device_not_here.cpp, itself_rows.cpp) take their places by the end of
 * the first frame; this one comes after them, or two would ask each other for ever.
 */
pce::features::EachFrame s_Frame([] {
    static int s_Frames = 0;
    if (s_Frames < 2 && ++s_Frames == 2) {
        s_Before = gPortLabNotHere;
        gPortLabNotHere = IsNotHere;
        s_RowBefore = gPortSettingNotHere;
        gPortSettingNotHere = IsRowNotHere;
    }
});

}  // namespace
