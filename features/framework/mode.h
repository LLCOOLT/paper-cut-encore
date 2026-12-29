#pragma once
// Runs one mode at a time (mode.cpp).

#include <string>

namespace pce {
namespace features {

/** The mode begins as soon as Mario can walk. */
void RequestMode(const std::string& id);
bool IsModeOn();
/** Whether one was asked for and has yet to begin. */
bool IsModeWanted();
/** The name of the mode that is on, the one of its folder; empty without one. */
std::string GetModeId();
/** Ends the mode that is on, wherever it is, in a battle too: the player is back where it began. */
void LeaveMode();

}  // namespace features
}  // namespace pce
