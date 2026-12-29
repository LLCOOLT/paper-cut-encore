#pragma once
// What the Pixls find in the rooms (linked_gates.cpp).
#include "math/vector.h"
#include "types.h"

namespace linked {

/** The one of this kind (port/pixl.h, PIXL_GATE_*) that is near `at`, or null. `place`: the middle of it. */
bool FindGate(int kind, const math::Vec3& at, f32 reach, math::Vec3* place);
/** Opens those of this kind near `at`: what is in them comes out. Returns how many. */
int OpenGates(int kind, const math::Vec3& at, f32 reach);

}  // namespace linked
