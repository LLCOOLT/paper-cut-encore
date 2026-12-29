#pragma once
// Luigi's higher jump (features/play_as/jump.cpp).

#include "types.h"

namespace math {
class Vec3;
}  // namespace math
namespace wld {
namespace chr {
struct Jump;
}  // namespace chr
}  // namespace wld

/** The player leaves the ground at `position` with the values of `jump` just set; `isGiven`: with a speed given to him. */
void pce_StartHighJump(wld::chr::Jump& jump, const math::Vec3& position, bool isGiven);

/** One frame of `jump` has passed; its speed was `lastSpeed` before, and `wasFalling` tells whether it fell already. */
void pce_StepHighJump(wld::chr::Jump& jump, f32 lastSpeed, bool wasFalling);
