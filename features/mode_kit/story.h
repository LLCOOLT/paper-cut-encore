#pragma once
// Whether the story has come so far (steps.cpp). In an open world every chapter has a story of its own, and the file's one number is
// only Rogueport's: whoever asks for a step of the story asks here.

#include <string>

namespace pce {
namespace modes {

/** The story is at the event with this number of the GameCube version, or past it. */
bool HasReached(int step);
/** The same by the event's name, such as "STG1_END". */
bool HasReached(const std::string& event);

}  // namespace modes
}  // namespace pce
