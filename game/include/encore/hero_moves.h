#pragma once
// What the one who is played in Mario's place does in his own way on the field: Peach floats down under her parasol
// (features/play_as/parasol.cpp), Bowser breathes fire instead of swinging the hammer (features/play_as/field_fire.cpp).

#include <string_view>

#include "math/vector.h"
#include "types.h"

namespace wld {
namespace chr {
class Chr;
class ModelCtrl;
}  // namespace chr
namespace fld {
namespace player {
class Player;
}  // namespace player
}  // namespace fld
}  // namespace wld

/** The player is about to jump: a sprint or a faster run speed doesn't make the jump longer (paper_cut/device_hooks.cpp). */
void pce_KeepsJump(wld::fld::player::Player* player);

/** The player leaves the ground with the values of his jump just set; `isGiven`: with a speed given to him. */
void pce_JumpBegins(wld::fld::player::Player* player, bool isGiven);
/** Where he is after a frame of the jump that took him from `from` to `to`; his speed was `lastSpeed` before. */
f32 pce_FloatDown(wld::fld::player::Player* player, f32 from, f32 to, f32 lastSpeed);
/** Limits the step to the side of a frame in the air. */
void pce_LimitDrift(wld::fld::player::Player* player, f32* stepX, f32* stepZ);

/** A swing of the hammer begins. */
void pce_SwingBegins(wld::fld::player::Player* player);
/** Every frame of it, before the game's own part. True: the swing holds where it is. */
bool pce_SwingGoesOn(wld::fld::player::Player* player);
void pce_SwingEnds();
/** Whether the swing is fire: it has no sound, no dust and no shaking ground of a hammer. */
bool pce_IsSwingFire();
/** The reach of the flame, as parts of the player's hit shape, and whether `chr` was hit when the part `name` met him. */
void pce_PlaceFlame(wld::fld::player::Player* player, s32 number, const math::Vec3& place, f32 radius, bool isOn);
bool pce_IsFlame(std::string_view name);
bool pce_FlameHits(const wld::chr::Chr* chr);

/**
 * A hammer comes down at `place`, as if Mario's had: whoever is under it is hit, what stands near shakes or gives way, grass
 * and dust fly. For those who swing one beside him; only once at a time, since the game knows Mario's hammer alone.
 */
void pce_HammerBlow(const math::Vec3& place);
/** Every frame: takes its reach away again. */
void pce_UpdateHammerBlow();

/** Shows such a move in place of Mario's animation; false: none goes on. `left`: he faces left. */
bool pce_ShowHeroMove(wld::chr::ModelCtrl& loads, bool left);
