#pragma once

#include "types.h"

/** One frame of the command "press A in time". `isStart`: its first. */
void pce_HapticsTimingFrame(bool isStart);
/** The game judges it: a press within the last `window` frames was right. `weapon` names the attack. */
void pce_HapticsTimingJudged(const char* weapon, s32 window);
/** One frame of a command with a gauge. `isInside`: letting go or pressing now is right. `isTrigger`: it is ZR's. */
void pce_HapticsGauge(bool isInside, bool isTrigger);

namespace pce {
namespace haptics {

/** How far the running command with a gauge, a stick or lights is. */
struct Gauge {
    const void* command = nullptr;  // which one runs; null: none
    bool isInside = false;          // letting go or pressing now is right
    s32 level = 0;                  // the lights that are on, the levels that are reached
};
Gauge ReadGauge();

/** One frame, in and out of battles. */
void Update();

}  // namespace haptics
}  // namespace pce
