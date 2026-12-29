#pragma once
#include "wld/fld/maplink/manager.h"
// The options of an Archipelago slot of the game's own world, as far as the game's rules are concerned (world_slot.cpp).

namespace pce {
namespace paper_cut {

/** Every enemy's HP is shown. */
bool HasSlotPeekaboo();
/** The palace or the epilogue is left out: the way leads past it. True if it was changed. */
bool ChangeSlotExit(wld::fld::maplink::LinkNode* link);
/** The one item that stands for all that a Trouble asks for, by the number the Archipelago world gives it; else null. */
const char* FindTroublePack(int number);
/** Puts those two into the game's table of items, which was just loaded. */
void AddTroublePacks();

/** Runs a function of features/paper_cut/open_world.as ("void open_world::PutCards()"), under a name of its own. */
void RunOpenWorldScript(const char* name, const char* declaration);
/** Runs a function of the room's own scripts ("tik_00::uranaisi_table_talk"). False: there is none of that name. */
bool RunRoomScript(const char* function);

}  // namespace paper_cut
}  // namespace pce
