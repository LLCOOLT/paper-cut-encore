#pragma once
// The events the game tells the features (features/framework). With no feature that wants to know, each changes nothing.

#include "types.h"

namespace scene {
class Manager;
}

/** Called by the main loop after each frame. */
void pce_FeatureFrame();

/**
 * The game's scene has ended its map without going to the title. True: a mode is over, and the scene comes again, from the
 * player's file as it was before the mode.
 */
bool pce_RestartGame(scene::Manager* scenes);

/** The game is about to save. False: a mode is on, and nothing may be written. */
bool pce_IsSavingAllowed();

/**
 * The value of the option "FOLDER.NAME" (features/FOLDER/options.txt): 0 or 1 of a switch, the place of a choice, a
 * number. It is quick enough to ask for in every frame, and any thread may.
 */
s32 pce_GetOption(const char* key);

/**
 * Something happens that an option's script may change: calls the function `name` of every option script that has one, and
 * returns what they made of `value`. Only for the main thread.
 */
s32 pce_RunEvent(const char* name, s32 value);

namespace pouch {
struct PouchData;
}
/** Active item bag slot limit by Paper Cut's "Bag size" (10 / 15 / 20). */
s32 pce_GetItemBagSlots(const pouch::PouchData* pouch);
