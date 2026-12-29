#pragma once
// The trophies in Mario's house (trophy_shelf.cpp). The visit is special_places' own, which calls these.
#include <string>

namespace pce {
namespace trophy_shelf {

/** Looks up what the player has earned, for the script that sets it out (special_places::SetTrophies). How many. */
int Collect();
/** Mario wants to read one. */
bool IsAsked();
/** What it says. */
std::string TakeText();

}  // namespace trophy_shelf
}  // namespace pce
