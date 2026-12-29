#pragma once
// The one call of features/guard_notes in the battle.

#include <string>

#include "types.h"

namespace wld {
namespace btl {
namespace data {
struct WEAPON;
}
namespace unit {
class BTLUNIT;
}
}  // namespace btl
}  // namespace wld

// How the player met an attack.
const s32 PCE_ATTACK_HIT = 0;
const s32 PCE_ATTACK_GUARDED = 1;
const s32 PCE_ATTACK_SUPERGUARDED = 2;

/** An attack has reached somebody. `damage` is what it does to him, without meaning after a Superguard. */
void pce_GuardNotesAttack(const wld::btl::unit::BTLUNIT* attacker, const wld::btl::unit::BTLUNIT* target, const wld::btl::data::WEAPON* weapon,
                    s32 damage, s32 how);

/** What an attack is called in the guard notes and the battle log. Empty: it has no name. */
std::u16string pce_GetAttackName(const wld::btl::data::WEAPON* weapon);
