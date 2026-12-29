#pragma once
// The calls of features/story_extras/dark_boo.cpp in the battle.

#include "types.h"

namespace wld {
namespace btl {
namespace unit {
class BTLUNIT;
}
}  // namespace btl
}  // namespace wld

/** The damage of a hit, raised if it is the Atomic Dark Boo's. */
s32 pce_ChangeDarkBooDamage(const wld::btl::unit::BTLUNIT* attacker, s32 damage);

/** The numbers of Tattle's notes, changed to the Atomic Dark Boo's if `kind` is what it fights as. */
void pce_ChangeDarkBooNotes(const char* kind, s32* hp, s32* attack, s32* defense);
