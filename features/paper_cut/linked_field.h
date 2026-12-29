#pragma once
#include "as/context.h"
#include "types.h"

namespace wld {
namespace btl {
namespace unit {
class BTLUNIT;
}
}  // namespace btl
}  // namespace wld
// Where linked_partners.cpp draws the friend who carries Mario or does something for him (linked_field.cpp).
#include "math/vector.h"

namespace linked {

/** The battle that a Pixl's strike on the field opens: his own strike begins it. Nothing: it wasn't one of theirs. */
as::ContextHandle StartPixlStrike(wld::btl::unit::BTLUNIT* unit, s32 kind);

enum FieldPose { FIELD_OWN, FIELD_UNDER_MARIO, FIELD_OVER_MARIO, FIELD_ROUND_MARIO };

/** Where he is instead of where the partner walks. `at`: the place, unless FIELD_OWN. */
FieldPose GetFieldPose(math::Vec3* at);

/** What the Pixl beside Mario plays for it, by the animation's name; null for what the partner does. */
const char* GetFieldAnim();

}  // namespace linked
