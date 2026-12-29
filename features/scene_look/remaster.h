#pragma once
// Paper Cut's Remaster parts and its Soft shadows and bounce light, for the pass over the finished scene (pce/look.h).

namespace gfx {
class Camera;
}

namespace pce {
namespace gfx {
struct Look;
}
namespace scene_look {

/** Fills in the look's remaster and its way onto the screen; `focus`, `eye` and the inverse are set already. False: it is off. */
bool AddRemaster(const ::gfx::Camera& camera, gfx::Look* look);

}  // namespace scene_look
}  // namespace pce
