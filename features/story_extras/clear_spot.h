#pragma once
// Where one of our people can stand on a map: never on a way out, before a door, a block or a sign that A works on, in somebody else, or
// in something that the map editor put there. Otherwise he could take the A that was meant for them.

#include "math/vector.h"

namespace pce {
namespace people {

/**
 * The spot itself, or the nearest free one on the same floor that one can walk to from there. The spot itself, too, when there is no
 * free one. `self`: the person's name.
 */
math::Vec3 FindClearSpot(const math::Vec3& spot, const char* self);

}  // namespace people
}  // namespace pce
