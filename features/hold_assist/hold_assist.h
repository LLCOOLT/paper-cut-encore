#pragma once

#include "pce/input.h"

namespace pce {
namespace hold_assist {

/** Turns the stick of player 2 to 4 (1 to 3) while their own controller holds the key for it. Once a frame for each. */
void SpinPlayersStick(int player, input::PlayerState* pad);

}  // namespace hold_assist
}  // namespace pce
