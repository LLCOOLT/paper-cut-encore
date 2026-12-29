#pragma once
// The areas' music: it goes on where it was, and the map plays it.

#include "types.h"

namespace pce {
namespace music_comfort {

/** One frame. */
void Update();

}  // namespace music_comfort
}  // namespace pce

/** The music `music` ends, `time` milliseconds into it. */
void pce_MusicStopped(const char* music, f32 time);
/** Where the music `music` begins, in milliseconds; `time` is where the game would. */
s32 pce_GetMusicStart(const char* music, s32 time);
/** The map of the pause menu is up, and the cursor is on the area `area` (null: on none). */
void pce_MapFrame(const char* area);
