#pragma once
// The window before the game, for a player who starts the program by hand: which copy of the game, the settings, what is new,
// and Play. RecompLauncher does all this itself, so the window never comes there.
//
//   DATA/games.txt      the folders the player chose, one a line; the one played last is the first
//   DATA/launcher.txt   "full_screen" if the box is ticked

#include "launch.h"

namespace pce {
namespace host {

/**
 * Shows the window until the player plays or closes it (false). Then `launch->game` is a folder that works, and the shaders
 * are translated. Only on Windows; elsewhere it says how to start the program. `isInGame`: a game stands still behind it.
 */
bool RunLauncher(Launch* launch, bool isInGame = false);

}  // namespace host
}  // namespace pce
