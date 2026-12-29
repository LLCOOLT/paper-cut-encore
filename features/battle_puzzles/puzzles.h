#pragma once
// The list of battle puzzles.

#include "battle_kit/challenge.h"

namespace pce {

enum Track { TRACK_TUTORIAL, TRACK_LETHAL, TRACK_HOLD, TRACK_CROWD, TRACK_HITLIST, TRACK_ODD, TRACK_GAUNTLET, TRACK_COUNT };

/** The harder variant: what is different in it; 0 as before. */
struct Master {
    bool isThere = false;
    int rounds = 0;
    unsigned rules = 0;  // more of them
    int superguards = 0;
    kit::Points points = {0, 0, 0, 0};
};

struct Puzzle {
    const char* id;  // its texts are BATTLE_PUZZLES_ and this, and _FOES, _HINT and perhaps _HINT_2
    int difficulty;  // 1 to 5
    Track track;
    kit::Challenge challenge;
    Master master;
};
const std::vector<Puzzle>& GetPuzzles();

}  // namespace pce
