#pragma once
// The calls of features/adventure_book in the game.

#include "types.h"

namespace wld {
namespace btl {
namespace unit {
class BTLUNIT;
}
}  // namespace btl
}  // namespace wld

/** The key for it was pressed on the menu's page with the Journal. True: the menu shall close, and the book opens then. */
bool pce_OpenAdventureBook();
/** An attack has reached somebody; `how` is one of PCE_ATTACK_* in guard_notes.h. */
void pce_CountHit(const wld::btl::unit::BTLUNIT* attacker, const wld::btl::unit::BTLUNIT* target, s32 damage, s32 how);
