#pragma once
// The Spin Dash (features/spin_dash).

#include "types.h"

namespace wld {
namespace fld {
namespace player {
class Player;
}  // namespace player
}  // namespace fld
}  // namespace wld

/**
 * Mario stands, walks or runs, and his speed for this frame is about to be worked out; `stickLevel` is 0 for a stick at
 * rest. True: a dash goes on, and his speed and direction are set already.
 */
bool pce_SpinDashMove(wld::fld::player::Player& player, s32 stickLevel);

/** After each frame of the player's: ends a dash that something else has stopped. */
void pce_SpinDashFrame(wld::fld::player::Player& player);
