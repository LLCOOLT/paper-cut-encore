#pragma once
// Players of other computers whom an enemy can see and run after.

#include "types.h"

namespace wld {
namespace chr {
class Chr;
}
}  // namespace wld
namespace math {
class Vec3;
}

namespace pce {
namespace coop {

/**
 * Finds whom of the other computers' players an enemy at `place` would rather follow than somebody `*distance` away; nullptr: nobody.
 * Sets `*distance` to his. One finder for the program.
 */
typedef wld::chr::Chr* (*QuarryFinder)(const math::Vec3& place, f32* distance);
void SetQuarryFinder(QuarryFinder finder);

}  // namespace coop
}  // namespace pce
