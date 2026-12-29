#pragma once

#include <string>

namespace pce {
namespace quick_resume {

/**
 * Whether a game that is kept now can go on from where Mario (or Peach) stands: on a floor that stays, as himself, as a boat, as
 * a tube or sideways, all of which he comes back in. Not in a jump or a fall, as a plane, on Yoshi, in a duct, hurt, or on
 * something that moves.
 */
bool IsSafe();

/**
 * The place for the kept game, as the game takes it for an entrance. Inside a house whose front opens for him Mario comes back
 * outside its door: a map begins with every house closed, and he would stand behind the wall. On a path behind the scenery it is
 * where he stood before the pipe: only the pipe makes him small and takes him there, a map that begins does not.
 */
std::string GetPlace();

/** Mario is on a path behind the scenery, small, where only a pipe takes him. IsSafe() is false there. */
bool IsBehindScenery();

/** A match in the Glitz Pit is booked and the guard on his way: a save of now would load without him, and the story would stay there. */
bool IsMatchBooked();

/** The game goes on from such a place. Should there be no floor any more, Mario comes in by `entrance` instead. */
void Watch(const char* map, const char* entrance);

}  // namespace quick_resume
}  // namespace pce
