#pragma once
// The numbers of the battle that is on, for Paper Cut's grades, recap, results and stats (fights_recap.cpp).

#include "types.h"

namespace wld {
namespace btl {
namespace unit {
class BTLUNIT;
}  // namespace unit
}  // namespace btl
}  // namespace wld

struct PortBattleRecap;

namespace pce {
namespace fights {

/** A hit has taken `damage`, or is about to. */
void NoteHit(const wld::btl::unit::BTLUNIT* attacker, const wld::btl::unit::BTLUNIT* target, int damage);
/** Mario or the partner guarded in time. */
void NoteGuard(bool isSuperguard);
/** The battle is won and gives so many Star Points. */
void NoteWon(int starPoints);

/** The recap of the battle that was just won, for the stats; null when the last one wasn't. */
const PortBattleRecap* GetWonRecap();

}  // namespace fights
}  // namespace pce
