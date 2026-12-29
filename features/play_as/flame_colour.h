#pragma once
// Bowser's flame grows hotter with the hammer's rank: orange, blue, white-hot, as in the GameCube version, where the two hot ones are
// the dragons'. Here the dragons' are made for a dragon that fills the stage, so his own flame takes the colours.

#include "types.h"

namespace eft {
class Effect;
}

namespace pce {
namespace hero_moves {

/** Colours `flame`, one of his, for the rank (1 to 3). All flames of its kind share the colours. */
void ColourFlame(::eft::Effect* flame, s32 rank);
/** Every frame in which it is out; a moment later the game's own colours are back. */
void HoldFlameColour();

}  // namespace hero_moves
}  // namespace pce
