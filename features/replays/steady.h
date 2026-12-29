#pragma once
// The game made to go the same way twice (encore/steady.h): switched on for as long as a run is recorded or played again.

#include <string>
#include <vector>

#include "types.h"

namespace pce {
namespace replays {

/** What a run needs besides the player's file and the controllers. */
struct Start {
    u32 seed = 0;     // of the game's random numbers
    s64 time = 0;     // the time of day, in seconds since 1970
    int pads[4] = {-1, -1, -1, -1};  // the numbers of the controllers of players 2 to 4 (pce/pads.h), from 1 on; -1: none
    int players[4] = {0, -1, -1, -1};  // which of them each player had at the start: a place in `pads`
    std::vector<std::pair<s32, u32>> answers;  // what the device said in its own time, each with how often in a row
};

/** The file has just been put in place, and nothing of the map before is left. `hasAnswers`: they are the recording's, and are given again. */
void BeginSteady(const Start& start, bool hasAnswers);
void EndSteady();
/** Once at the end of every step. */
void CountStep();
/** What was answered until now. */
const std::vector<std::pair<s32, u32>>& GetAnswers();
/** A number made of what the game is at: the same in two games that are in step. */
unsigned long long GetState();

std::string WriteStart(const Start& start);
bool ReadStart(const std::string& bytes, Start* start);

}  // namespace replays
}  // namespace pce
