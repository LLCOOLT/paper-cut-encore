#pragma once
// Another player's command menu, shown in this game while he chooses (Paper Cut's statesync_battle_mirror_pc.inc): his game says where
// his menu is whenever that changes, and this one opens the same menu for the unit and walks the cursor there with keys of its own, so
// that every list opens, moves and closes as for a player. It never chooses: what he does comes as the command itself.

#include "net/bytes.h"
#include "wld/btl/command.h"
#include "wld/btl/ui/btl_pad.h"

namespace pce {
namespace online {

struct MenuView {
    u8 state = 0;  // COMMAND_STATE_*
    s8 kind = 0;   // the class whose list it is, ACTCLASS_*
    u8 cursors[wld::btl::COMMAND_CURSOR_MAX] = {};
    s16 targetUnit = -1, targetParts = -1;

    bool operator==(const MenuView& other) const;
};

/** Where this player's own menu is. */
MenuView ReadMenu(wld::btl::CommandWork* command, wld::btl::unit::BTLUNIT* unit);
void PackMenu(const MenuView& view, Writer* writer);
bool UnpackMenu(Reader* reader, MenuView* view);
/** The key, of BTLPAD_*, that brings the copy a step nearer to `view`; 0: it is there, or can't be. */
u32 GetMenuKey(wld::btl::CommandWork* command, wld::btl::unit::BTLUNIT* unit, const MenuView& view);
/** Puts the copy away. */
void CloseMenu(wld::btl::CommandWork* command);

}  // namespace online
}  // namespace pce
