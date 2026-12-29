#pragma once

#include "types.h"

/**
 * While the picture is split side by side, each view is drawn whole and only its half is shown: narrows the columns that a pass over
 * the scene may touch, from `left` and `width` pixels of them, to that half and a margin for the glow beside it. Else nothing changes.
 */
void pce_NarrowToHalf(s32* left, s32* width);
