#pragma once
// Places on the field for the marks: Mario, the floor under a place, and rings/marks drawn flat on it.

#include "hud/hud.h"
#include "math/vector.h"
#include "wld/fld/player/player.h"

namespace explore_aids {

/** Mario while he is on the field, scenes and battles aside; null otherwise. */
wld::fld::player::Player* GetMario();

/** The floor under `place` (looked for from a little above it), false: none within `depth`. */
bool FindFloor(const math::Vec3& place, f32 depth, f32* height);

/** The part `share` (0 to 1) of a ring around `middle`, flat on the floor. */
void DrawRing(pce::hud::Canvas& canvas, const math::Vec3& middle, f32 radius, f32 share, f32 width, pce::hud::Color color);
/** A filled round, flat on the floor. */
void DrawDot(pce::hud::Canvas& canvas, const math::Vec3& middle, f32 radius, pce::hud::Color fill, pce::hud::Color border);
/** An oriented ellipse projected flat on the floor along `yawRad` (0 along +X). */
void DrawFlatEllipse(pce::hud::Canvas& canvas, const math::Vec3& middle, f32 radiusFwd, f32 radiusSide, f32 yawRad,
                     pce::hud::Color fill, pce::hud::Color border = 0, f32 borderWidth = 1.5f);
/** A directional chevron flat on the floor pointing along `yawRad`. */
void DrawFloorChevron(pce::hud::Canvas& canvas, const math::Vec3& middle, f32 size, f32 yawRad, f32 width, pce::hud::Color color);
/** A line between two places of the world. */
void DrawLine(pce::hud::Canvas& canvas, const math::Vec3& from, const math::Vec3& to, f32 width, pce::hud::Color color);

}  // namespace explore_aids
