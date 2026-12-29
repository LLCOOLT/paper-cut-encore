#pragma once

#include <string>

#include "types.h"

namespace sound_guide {

/** The room in which the story goes on, "" when it has none. */
std::string GetNextPlace();
/** How many rooms `room` is away from it, 0 in it, -1 when no way is known. */
s32 GetDistance(const std::string& room);

}  // namespace sound_guide
