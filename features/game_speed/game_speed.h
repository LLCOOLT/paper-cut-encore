#pragma once

#include <chrono>

#include "types.h"

namespace game_speed {

const s32 FULL_SPEED = 100;

/**
 * Waits until a frame that began at `start` has lasted as long as it does at `percent` of the full speed. The game counts
 * each of its frames as a thirtieth of a second whatever time it took, so this slows everything alike and changes no rule.
 */
void HoldFrame(std::chrono::steady_clock::time_point start, s32 percent);

/** The milliseconds that frames were held since this was asked last; for features/frame_times. */
f32 TakeHeldTime();

/** Whether a frame was held since this was asked last. */
bool TakeWasHeld();

}  // namespace game_speed
