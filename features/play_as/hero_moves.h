#pragma once
// Shared by the moves that the picks have for themselves on the field.

#include <string>

#include "types.h"

namespace wld {
namespace chr {
class ModelCtrl;
}  // namespace chr
}  // namespace wld
namespace gfx {
namespace models {
class DefaultObj;
}
}  // namespace gfx

namespace pce {
namespace hero_moves {

/** What the pick shows while his own move goes on. */
struct Pose {
    const char* file = nullptr;    // the pick's: "PCH" or "KPA"; null: nothing
    u8 scale = 100;                // the size he is shown in, in percent
    const char* recipe = nullptr;  // one of Paper Cut's motions, which has "R" at its end for the back,
    const char* own = nullptr;     // or an animation of his own,
    f32 share = 0.0f;              // and how far it is: 0 to 1
};
Pose GetFloatPose();
/** Puts the parasol into the hands of `peach`, her model, for this frame. */
void HoldParasol(const ::gfx::models::DefaultObj& peach);
/** `left`: which way he looks, which is the flame's way too. */
Pose GetFirePose(bool left);

}  // namespace hero_moves
}  // namespace pce
