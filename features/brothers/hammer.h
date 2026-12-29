#pragma once
// Luigi's hammer on the field. The figure of the towns has no swing; it is the one that "Play as Luigi" has in Mario's place
// (features/play_as_anims), with the hammer of Mario's own file in his hand.

#include "types.h"

namespace wld {
namespace fld {
namespace npc {
class Npc;
}  // namespace npc
}  // namespace fld
}  // namespace wld

namespace pce {
namespace brothers {

// In frames, as in the GameCube version.
const int SWING_FRAMES = 26, SWING_HIT = 9;

/** Shows the swing at `frame`, 1 to SWING_FRAMES; the first loads what it needs. False: he can't be shown so. */
bool ShowSwing(wld::fld::npc::Npc* figure, int frame);
/** His own picture again. */
void EndSwing(wld::fld::npc::Npc* figure);

}  // namespace brothers
}  // namespace pce
