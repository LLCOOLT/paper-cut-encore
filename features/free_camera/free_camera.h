#pragma once
// The field's camera, turned by the player: Paper Cut's free camera (extern/paper_cut, port/free_camera.h, which has its
// settings and the way it turns), put on this game's camera.

namespace gfx {
namespace cam {
class Viewproj;
}
}  // namespace gfx

namespace pce {
namespace input {
struct Mouse;
}

namespace free_camera {

/** One frame, with what the mouse did in it. */
void Update(const input::Mouse& mouse);
/** The view is away from the game's own now. */
bool IsMoved();

}  // namespace free_camera
}  // namespace pce

/** Turns the field's camera once the game has placed it for this frame. */
void pce_TurnCamera(gfx::cam::Viewproj* camera);
