#pragma once
// The game as it is at a moment, without the player's own save. For the main thread.

#include <string>

namespace pce {
namespace quick_resume {

/** Paper Cut's setting for it. */
bool IsOn();

/** Whether the game can go on from here later: Mario is free, in his own part of the story, and no mode is on. */
bool IsPlaceGood();

/** The player's file as it is now, with the place where Mario stands. Only where IsPlaceGood; empty: it failed. */
std::string WriteState();

/** Keeps the state now, for the next start with quick resume. */
bool KeepNow();

/** What is kept for the file counts at its next loading, as at the start of the program. For one that came from elsewhere. */
void UseNextTime(int slot);

/** From here on it is as after a start of the program: the next file that is loaded goes on from what is kept for it. */
void BeginAgain();

/** The next time the player loads this file, the game goes on from the state, whether quick resume is on or not. */
bool GoOnFrom(int slot, const std::string& state);

}  // namespace quick_resume
}  // namespace pce
