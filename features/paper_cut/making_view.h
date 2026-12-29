#pragma once
// The map editor's camera, for the place where the game's camera is moved for the picture (features/photo_mode).

namespace gfx {
class Camera;
}

namespace pce {
namespace paper_cut {

/** Whether the editor looks at the field now, through a camera of its own. */
bool HasEditorCamera();
/** Puts the camera of the field where the editor's is. Whoever calls it keeps the game's own and puts it back. */
void PlaceEditorCamera(::gfx::Camera* camera);

}  // namespace paper_cut
}  // namespace pce
