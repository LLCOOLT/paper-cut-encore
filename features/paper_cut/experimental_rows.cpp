// What this game marks "Experimental" in the settings although Paper Cut does not: what is played with others online, what only a
// phone with Android has, and the modes that nobody has been seen to play here from their beginning to their end.
#include <string.h>

#include <algorithm>
#include <iterator>

#include "port/settings_place_here.h"

namespace {

const char* const ONLINE_PAGES[] = {"Online", "Online rooms"};
const char* const ROWS[] = {
    // Online, on other pages
    "Paper notes", "Paper echoes", "Weekend goal", "Relay playthrough", "Leaderboards", "Race room",
    // Only on Android
    "GPU driver", "Sync saves through a folder", "Show the system bars",
    // Modes whose end has not been seen
    "Pit of 100 Trials in co-op", "Dungeon master", "The Paper Tower", "Action-command dojo", "Field trials", "Field trials coach", "Your Troubles", "Player Troubles",
    "Daily seed", "Remix", "Remix: bosses"};

int IsExperimental(const char* tab, const char* group, const char* label) {
    const auto has = [](const auto& list, const char* name) {
        return name != nullptr && std::any_of(std::begin(list), std::end(list), [name](const char* one) { return strcmp(one, name) == 0; });
    };
    return (tab != nullptr && strcmp(tab, "Multiplayer") == 0 && has(ONLINE_PAGES, group)) || has(ROWS, label) ? 1 : 0;
}

const bool s_IsAdded = [] {
    gPortExperimentalHere = IsExperimental;
    return true;
}();

}  // namespace
