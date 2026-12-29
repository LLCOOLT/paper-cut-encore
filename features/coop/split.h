#pragma once
// Split screen, and player 2's own window: a second view of the field for the players who are far from Mario. When it splits is
// Paper Cut's rule (port/split_rule.h); how the second view is drawn is said in docs/PLAYERS.md.

#include "math/matrix.h"
#include "math/vector.h"
#include "types.h"

namespace gfx {
class Camera;
}

namespace pce {
namespace split {

enum Kind {
    KIND_NONE,
    KIND_HALVES,  // both views in one picture
    KIND_WINDOW,  // the second one in a window of its own
};

/** Whether players 2 to 4 may leave the picture, as a view of their own goes with them; how far from Mario they may go then. */
bool LetsRoam();
const f32 REACH = 240.0f;

/**
 * Each frame that the field's camera follows Mario, before it is moved for the co-op: `eye` and `at` are its own. Returns how much of
 * the co-op's shift stays, 1 to 0: the first view goes back to Mario as they part.
 */
f32 Follow(const f32* at, const f32* eye, f32 tanX, f32 tanY);

/** What is drawn twice in this frame. */
Kind GetKind();
/** 0 one picture, 1 split. */
f32 GetAmount();
/** Side by side, else on top of each other. */
bool IsSideBySide();
/** The half of the picture `view` has (0 Mario's, 1 the others'): -1 left or bottom, 1 right or top. */
f32 GetSide(int view);
/** How far `view` is from Mario's, in the world. */
math::Vec3 GetOffset(int view);

/** Moves the matrices of `camera` for `view`; `game`: the field's own camera, which the others of the scene stand with. */
void MoveCamera(const ::gfx::Camera& camera, const math::Mtx43& game, int view, math::Mtx43* viewMtx, math::Mtx44* projection);

/** Where the point `world` is on the screen (-1 to 1) in the part of `view`; false: it isn't in that part. Only while the picture is split. */
bool GetScreenPos(int view, const math::Vec3& world, math::Vec3* screen);

}  // namespace split
}  // namespace pce
