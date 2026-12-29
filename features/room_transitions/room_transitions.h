#pragma once
// Room transitions: the old room's picture is kept when the way out fades to black, stays on the screen while the next
// room is loaded, and leaves like a page once that one would fade in. The fades themselves still run underneath, so the
// game's scripts, which wait for them, notice nothing.

#include "types.h"

namespace pce {
namespace room_transitions {

/** The fade `name` starts on `channel`; returns how long it takes, in milliseconds. */
s32 OnFade(u32 channel, const char* name, s32 milliseconds);

}  // namespace room_transitions
}  // namespace pce
