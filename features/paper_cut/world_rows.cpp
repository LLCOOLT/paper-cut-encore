// Rows about the world that Paper Cut keeps in its own half, and those that have no meaning in this game: what it does by
// itself needs no switch.
#include "encore/features.h"
#include "framework/kit.h"
#include "port/settings.h"

namespace {

const char TAB[] = "Enhancements";

// (as in Paper Cut, but for the words about the player's disc)
const bool s_IsAdded = [] {
    portSettingsDeclare("rs_jp_flashes", 0, 0, 1);
    portSettingsAddToggle(TAB, "Japanese screen flashes",
                          "The strobing flashes the US release cut down: the Great Tree's time bomb, the darkness "
                          "falling, the Shadow Queen. Warning: rapid flashing light.",
                          0, "rs_jp_flashes", "flash flashes strobe photosensitive japanese restoration");
    portSettingsDeclare("rs_xnaut_crowd", 0, 0, 1);
    portSettingsAddToggle(TAB, "1000 X-Nauts in the prologue",
                          "The prologue's crowd of X-Nauts at its Japanese size: 1000, not 400, and more smoke. "
                          "From the next room.",
                          0, "rs_xnaut_crowd", "x-naut crowd 1000 prologue japanese restoration");
    return true;
}();

/** This game cooks the Japanese recipe, keeps Mario at the Shadow Queen's side, and lets the second forms be tattled.
 *  Without that: original_recipes, original_bad_ending, original_second_tattles (original_rules.inc). */
const char* const DONE_BY_THE_GAME[] = {"pg_jp_recipes", "pg_jp_bad_ending", "pg_second_tattles"};

pce::features::EachFrame s_Frame([] {
    static bool s_IsDone = false;
    if (s_IsDone) {
        return;
    }
    s_IsDone = true;  // once every file has added its rows
    for (const char* key : DONE_BY_THE_GAME) {
        portSettingsSetShown(key, [] { return 0; });
    }
});

}  // namespace
