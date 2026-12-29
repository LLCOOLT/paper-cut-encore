#pragma once
// Practising one attack of a boss in the dojo (fights_battles.cpp, guard_notes.cpp, smart_enemies/pick_move.cpp).

namespace wld {
namespace btl {
namespace unit {
class BTLUNIT;
}  // namespace unit
}  // namespace btl
}  // namespace wld

/** The weapon of the attack at this place of the guard notes; empty when there is none. */
const char* pce_GetNotedWeapon(unsigned place);

/** An enemy's attack begins. True: it makes the attack that is practised, and nothing else is to choose for it. */
bool pce_DojoPicksMove(wld::btl::unit::BTLUNIT* unit);
