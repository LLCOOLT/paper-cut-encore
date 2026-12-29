#pragma once
// Tells RecompLauncher which achievements the player earns, when it started the game: its own list, its notices and its
// leaderboards follow them. Without the launcher every function here does nothing.
//
// The names are the events of the list that the owner uploads in the launcher's developer hub, such as "chapter1". A name
// stays the same for ever, whatever the achievement is called in the menu.
//
// All functions are for the main thread. The achievements themselves, and what a file has earned, are kept elsewhere: this
// only passes them on.

#include <string>
#include <vector>

#include "types.h"

namespace pce {
namespace recomp_achievements {

/** A file has been loaded, and has these already. They are kept in the launcher but don't count as earned under its eyes. */
void TellFile(const std::vector<std::string>& earned);
/** The player has just earned one. */
void TellEarned(const char* name);
/** The result of a leaderboard; the number and the unit are the list's. */
void TellResult(u32 board, s32 value);
/** Something helps the player from now on: a cheat or a practice tool. `reason` is a word such as "cheats". */
void TellHelp(const char* reason);
/** The launcher shows the notices itself: the game leaves out its own. */
bool HidesNotices();

}  // namespace recomp_achievements
}  // namespace pce

/** Called by the main loop after each frame. */
void pce_RecompAchievementsFrame();
