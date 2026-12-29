#pragma once
// What players 2 to 4 do on the field beyond coop.h: the first strike of a battle they opened, their sprint (features/coop).

#include "types.h"

namespace wld {
namespace fld {
namespace party {
class Party;
}  // namespace party
}  // namespace fld
}  // namespace wld

/**
 * The battle's first strike is about to be made; `kind` is a btl::FIRSTATTACK_* of Mario's. Whoever struck makes it: Luigi is the game's
 * Mario from now on, and a Koops or Bobbery of players 2 to 4 has the partner's place and his own attack (`kind` is that one then).
 */
void pce_CoopFirstStriker(s32* kind);
/** How much faster than the game's own run this partner goes, by the sprint of the player who walks him. */
f32 pce_CoopSprint(wld::fld::party::Party* party);
