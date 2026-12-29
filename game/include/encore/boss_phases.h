#pragma once
// Bosses whose scripts turn at a fixed number of HP, with other HP than the game gives them (features/difficulty).
// Every function gives back what it was given as long as the unit has the HP of its own data.

#include "types.h"

namespace wld {
namespace btl {
namespace unit {
class BTLUNIT;
}  // namespace unit
}  // namespace btl
}  // namespace wld

/** The HP `hp` of `unit` as its own script counts them, `id` being what the script called the unit. */
s32 pce_ToScriptHp(const wld::btl::unit::BTLUNIT* unit, s32 id, s32 hp);
/** The HP that the unit's own script means by `hp`. */
s32 pce_FromScriptHp(const wld::btl::unit::BTLUNIT* unit, s32 id, s32 hp);
/** The same for HP that the script gives back, and for the number it shows then. */
s32 pce_FromScriptHeal(const wld::btl::unit::BTLUNIT* unit, s32 id, s32 hp);
/** How many of the horde of Fuzzies run off for one point of damage, `count` when the horde has the HP of its data. */
s32 pce_GetHordeLoss(const wld::btl::unit::BTLUNIT* unit, s32 count);
