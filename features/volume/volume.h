#pragma once

#include "types.h"

namespace pce {
namespace volume {

/** One frame: reads the options for the sound's threads. */
void Update();

}  // namespace volume
}  // namespace pce

/** What the player's choice multiplies the volume of the mixer slot `name` by. */
f32 pce_GetSlotVolume(const char* name);
