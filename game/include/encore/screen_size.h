#pragma once
// The finished picture, which the menus and the last steps are drawn on. The game has it at 1920x1080, and at 3840x2160 when the
// world is drawn at exactly that size. A world drawn at another size above 1080 lines gets a larger one here too: otherwise its
// detail would be lost before it reaches the screen.
#include <algorithm>

#include "types.h"

/** False: the world of this size gets the game's own screen. Larger than 3840x2160 is made smaller there, for smoother edges. */
inline bool pce_GetLargeScreen(s32 worldWidth, s32 worldHeight, s32* width, s32* height) {
    if (worldHeight <= 1080) {
        return false;
    }
    *width = std::min<s32>(worldWidth, 3840);
    *height = std::min<s32>(worldHeight, 2160);
    return true;
}
