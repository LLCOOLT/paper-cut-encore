#pragma once
// The numbers of a battle that a mod with code may change (features/code_mods). Without such a mod nothing changes. The
// main thread only.

#include "types.h"

namespace wld {
namespace btl {
namespace unit {
class BTLUNIT;
}  // namespace unit
}  // namespace btl
}  // namespace wld

/** The HP a hit takes; `attacker` may be null. `result` is its BTL_CODE_*, which changes when nothing or something new is left. */
s32 pce_ModDamage(const wld::btl::unit::BTLUNIT* attacker, const wld::btl::unit::BTLUNIT* target, s32 damage, u32* result);
/** The FP it takes; `result` as above. */
s32 pce_ModFpDamage(const wld::btl::unit::BTLUNIT* attacker, const wld::btl::unit::BTLUNIT* target, s32 damage, u32* result);
/** How a guard was judged, ac::DFACRESULT_*; `canCounter`: a superguard is possible against this attack. */
s32 pce_ModGuard(const wld::btl::unit::BTLUNIT* unit, s32 result, bool canCounter);
/** How difficult an action command is, 0 to 6. */
s32 pce_ModCommandLevel(s32 level);
