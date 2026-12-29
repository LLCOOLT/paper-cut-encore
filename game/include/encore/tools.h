#pragma once
// What the remake's source asks the tools for players (features/tool_kit).

#include "types.h"

namespace scene {
class Manager;
}

/** The controller has been read: a tool may hold back, keep or replace the buttons (hid::PAD_*) and the four stick values. */
void pce_FilterPad(u32* hold, f32* sticks);

/** The game's scene has ended its map. True: a tool asked for that, and the scene comes again on the map it chose. */
bool pce_RestartAt(scene::Manager* scenes);

/** False while a replay plays: it must not write over the player's file. */
bool pce_IsReplayOff();
/** True while a replay is recorded or plays. */
bool pce_IsReplayActive();
