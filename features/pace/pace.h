#pragma once
// How fast the game's clock runs. Each feature that wants it faster gives its own number; the greatest counts.

#include "types.h"

namespace pce {
namespace features {

/** 1, or what "Faster battles" and "Faster battle menus" want in this frame of a battle. */
f32 GetBattlePace();
/** 1, or what "Quicker moments" wants in this frame outside battles. */
f32 GetMomentPace();
/** Whether Mario has hit a Save Block and it still deals with him: its question, the saving and what it says after. */
bool IsSaveBlockBusy();

}  // namespace features
}  // namespace pce

/** The number of times the frame's step of `step` (in 60ths of a second) is to count. For the clock, once a frame. */
f32 pce_GetPace(f32 step);
/** The length of a guard's window of `frames` while the clock runs faster: as long for the player as without. */
s32 pce_StretchGuard(s32 frames);
