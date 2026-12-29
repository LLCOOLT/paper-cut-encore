#pragma once
// Mirror mode (Paper Cut's row, port/free_camera.h) as the picture has it now.

#include "math/matrix.h"

namespace pce {
namespace mirror {

/** The scene of this frame is turned round left to right. */
bool IsMirrored();
/** Turns the axes of something that stands in the scene towards the camera, a "?" say, so that it reads as it is in the mirror. */
void MakeReadable(math::Mtx43* place);

}  // namespace mirror
}  // namespace pce
