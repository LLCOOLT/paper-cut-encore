#pragma once
// The time between the game's frames, and how much of it was work. For the settings that watch it.

#include "types.h"

namespace frame_times {

struct Frame {
    f32 milliseconds;  // since the frame before
    f32 work;          // without the time that was only waited
    f32 needed;        // as `milliseconds`, but as if no option had slowed the game down on purpose
};

/** The last frame; to be asked after each frame. */
const Frame& GetLast();

}  // namespace frame_times
