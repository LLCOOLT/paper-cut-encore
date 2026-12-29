#pragma once
// What the files of this folder that begin with "fights_" share about the battles they start (fights_battles.cpp).

#include <string>

namespace pce {
namespace kit {
struct Challenge;
}
namespace fights {

/**
 * Why no battle can be started now (in English, as Paper Cut's pages say it), or null when one can. One that was asked for
 * begins once Mario can walk.
 */
const char* GetStartRefusal();

/** A battle maker's code of Paper Cut's as a battle here. Null when it can be fought, or why it can't (in English). */
const char* ReadMadeCode(const std::string& code, kit::Challenge* battle, std::string* title, bool* isWon);

/** The code that Paper Cut and this game both read; "" for a battle of things that the GameCube game doesn't have. */
std::string WriteMadeCode(const kit::Challenge& battle, const std::string& title, bool isWon);

}  // namespace fights
}  // namespace pce
