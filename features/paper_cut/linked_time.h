#pragma once
// How long this frame lasts for the game, in sixtieths of a second: 2 at its usual 30 frames. The linked games' animations and
// the numbers taken over from the GameCube game count sixtieths.
#include "pouch/pouch.h"

namespace linked {

inline float GetTimeStep() { return pouch::g_PouchData != nullptr ? pouch::g_PouchData->fieldTimeStep : 2.0f; }

}  // namespace linked
