#pragma once

#include "types.h"

namespace wld {
namespace fld {
namespace player {
class Player;
}
}  // namespace fld
}  // namespace wld

/**
 * Mario is about to jump, or not (`isJump`). Returns whether he does: with the option on, a press while he stands waits
 * until it is known whether the button is held. Held, the Spring Jump begins here.
 */
bool pce_HoldSpringJump(wld::fld::player::Player* player, bool isJump);

/**
 * Whether the jump that goes up is a tap's: the button was let go before it began, which doesn't make it a small one, since
 * nobody could have held it.
 */
bool pce_HoldSpringFull(const wld::fld::player::Player* player);

/** The turns of the stick that charge the Spring Jump, with what holding the button adds. */
f32 pce_HoldSpringTurns(f32 turns);
