#pragma once
// The places where the size and the shape of the picture are made. Each changes nothing while its feature is off.

#include "math/vector.h"
#include "types.h"

namespace gfx {
namespace cam {
class Projection;
}  // namespace cam
class Camera;
}  // namespace gfx

// --- features/sharpness ---

/** The size the world is drawn at, from the one the game picked. */
void pce_PickPictureSize(s32* width, s32* height);
/** The largest finished picture there can be until the program ends, from the game's 1920 by 1080. */
void pce_PickLargestPicture(s32* width, s32* height);

// --- features/wide_picture ---
//
// Another shape than 16:9 leaves all the game's pictures as they are: the cameras of the screen see more to the sides (or
// above and below), squeezed into the same pixels, and the window pulls the finished picture wide again (pce/display.h).
// Places on the screen stay those of the 16:9 in the middle: -1 to 1 there, and more beside it.

/** The sides of what `projection` sees, before its matrix is made. False: they stay. */
bool pce_StretchVolume(const gfx::cam::Projection* projection, f32* left, f32* right, f32* bottom, f32* top);
/** The same as an angle (from bottom to top, in radians) and a shape, for what is left out as out of sight. */
void pce_StretchView(const gfx::cam::Projection* projection, f32* fovy, f32* aspect);
/** From a place in the squeezed picture to one of the screen, and back. Null: nothing to do. */
void pce_ToScreenUnits(const gfx::cam::Projection* projection, math::Vec3* place);
void pce_FromScreenUnits(const gfx::cam::Projection* projection, math::Vec3* place);
/** A rectangle (x, y, width, height) of the screen in a picture of this size, that drawing is cut off at. */
void pce_StretchScissor(s32* rectangle, s32 width, s32 height);

// --- features/picture_quality ---

/** Whether the shadows of the sun are drawn (where the room has them), whether lamps light anything, the shade in corners. */
bool pce_DrawsSunShadows();
bool pce_DrawsLamps();
bool pce_DrawsCornerShade();
/** The part of the scene's glow that stays. */
f32 pce_GetGlowShare();

// --- features/stereo_3d ---

/** Whether the picture being drawn is the second of the two for the two eyes. */
bool pce_IsSecondEye();
/** Before a picture is drawn: puts the cameras where the eye is. After it: puts them back; true: draw the other eye's now. */
void pce_BeginEye();
bool pce_EndEye();

// --- features/coop/split.h ---

/** After a camera has its view for a frame: what is only in the split screen's other view isn't left out as out of sight. */
void pce_WidenView(gfx::Camera* camera);
/** `screen` is where `camera` has `world` (-1 to 1): moved to where a split picture shows it. */
void pce_SplitScreenPos(gfx::Camera* camera, const math::Vec3& world, math::Vec3* screen);
/** Whether `camera` sees what it draws from the side now, although it is worked out as if it didn't. */
bool pce_IsViewSkewed();

// --- features/smooth_motion ---

/** Before a picture is drawn: what tells the player when to press comes at the game's own moment, not in a picture before it. */
void pce_NoteCues();

// --- features/smooth_play ---

/** Whether this frame's picture is left out, because the game is behind the real time. To be asked once a frame. */
bool pce_LeavesPictureOut();
