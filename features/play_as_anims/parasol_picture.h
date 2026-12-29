#pragma once
// Peach's parasol, closed, as a picture for the plane that Mario's hammer is on: she strikes with it.

#include <memory>

#include "types.h"

namespace linked {
struct Picture;
}

namespace pce {
namespace play_as_anims {

const f32 PARASOL_SCALE = 1.55f;       // of the hammer's plane
const f32 PARASOL_GRIP_HEIGHT = 0.28f;  // where she holds it, above the plane's origin

/** `rank` of the hammer, 0 to 2: pink and cream, green and white, red and gold. Main thread only. Null: it can't be made. */
const linked::Picture* GetParasolPicture(s32 rank);

}  // namespace play_as_anims
}  // namespace pce
