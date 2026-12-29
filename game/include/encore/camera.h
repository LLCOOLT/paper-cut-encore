#pragma once
// What the remake's source asks the photo mode (features/photo_mode).

namespace gfx {
class Camera;
}

/** Before and after a camera takes its place for a frame: the photo mode moves it only for the picture. */
void pce_PutBackCamera(gfx::Camera* camera);
void pce_MoveCamera(gfx::Camera* camera);

/** Whether the process called `name` rests in this frame. */
bool pce_IsProcessHeld(const char* name);

// PCE_SKIP_TIMES=1: how long each process takes while a scene is skipped (game/src/encore/watch.cpp).
long long pce_ProcessBegins();
void pce_ProcessEnds(const char* name, long long began);
void pce_TimeProcesses(bool isOn, int frames);
