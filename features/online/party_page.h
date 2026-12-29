#pragma once
// "Party...": the party games as a page of pictures in the game's own list. In a room the host picks and everybody goes straight in;
// without one the same games start on this computer.

namespace pce {
namespace online {

void OpenPartyPage();
/** Starts the game of that row without the page, for the test player: null, or why not. */
const char* StartPartyGame(int row);

}  // namespace online
}  // namespace pce
