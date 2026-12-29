#pragma once

#include "types.h"

namespace wide_picture {

/** How many times wider than 16:9 the picture is now, 1 for one that is not. */
f32 GetWidth();
/** The same for the height: 1 for a picture that is not higher. One of the two is always 1. */
f32 GetHeight();

/** The player's choices and window give a picture wider than 16:9, whether or not the room's end cuts it (scene_ends.h). */
bool IsWideWanted();

}  // namespace wide_picture
