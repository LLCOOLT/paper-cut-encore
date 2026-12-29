#pragma once
// What features/balanced_badges changes in the battle. With the option off, each returns the second value it was given.

#include "types.h"

namespace wld {
namespace btl {
namespace unit {
class BTLUNIT;
}
}  // namespace btl
}  // namespace wld

/** How many of the worn Power Rush or Mega Rush badges count. */
s32 pce_CountRushBadges(const wld::btl::unit::BTLUNIT* unit, s32 number);
/** How much Charge the unit can have. */
s32 pce_LimitCharge(const wld::btl::unit::BTLUNIT* unit, s32 most);
/** How far Power Lift can raise Attack or Defense. */
f32 pce_LimitPowerLift(f32 most);
