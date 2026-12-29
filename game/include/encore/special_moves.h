#pragma once
// Help with the button timing of what isn't an ordinary action command: the BINGO!'s reels and the games of the Special Moves
// (features/timing_assist/special_moves.cpp).

#include "types.h"

namespace wld {
namespace btl {
struct BtlPad;
namespace unit {
class BTLUNIT;
}  // namespace unit
}  // namespace btl
}  // namespace wld

/** Attack commands on Automatic: whether a reel stops now, `time` after they began to spin, as if A was pressed. */
bool pce_StopsReel(f32 time);
/** Attack commands on Automatic: in the game of a Special Move, `pad` holds what plays it in place of the player's own. */
void pce_PlaySpecialMove(wld::btl::BtlPad* pad);
/** What a game of a Special Move leaves the player (time, or how far a press may be off), more of it with the help that is chosen. */
f32 pce_EaseSpecialMove(f32 room);
/** The kind of command (PORT_DOJO_*, port/dojo.h) that `unit` of ours does now, -1 for none (timing_assist.cpp). */
s32 pce_GetCommandType(const wld::btl::unit::BTLUNIT* unit);
