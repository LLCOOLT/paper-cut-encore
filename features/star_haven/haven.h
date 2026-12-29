#pragma once
// Star Haven, the plaza above the clouds where the friends and the rivals from the linked games wait (haven.cpp). Main thread
// only, but for pce_* below.

namespace pce {
namespace star_haven {

// The way in that everybody arrives by, from the pipe too: on the east walkway, looking in.
const char ARRIVAL[] = "*54,0,3,270";

/** The room is there and one of the settings that use it is on: whoever waits in Star Haven waits there and not in Rogueport. */
bool IsOpen();
/** Mario is in it. */
bool IsHere();
/** Goes there, if Mario can walk. */
bool Visit();

/** The player's file has been read. A file kept in Star Haven opens in Rogueport when the room can't be made here. */
void CheckFile();

}  // namespace star_haven
}  // namespace pce
