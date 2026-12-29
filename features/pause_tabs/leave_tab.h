#pragma once
// The small tab with an X behind the Start menu's last one: "Leave the game?" (leave_list.h). It has no page of its own: the
// Settings page stays under it, and only A or a tap on it asks. L and R pass over it like over any other tab.

#include "types.h"

namespace ui {
namespace hud {
struct WinWork;
}  // namespace hud
}  // namespace ui

namespace pce {
namespace leave_tab {

/** The menu has it now. */
bool IsThere();
/** It is the chosen one: the Settings page under it takes no buttons. */
bool IsOn();
/** Whether this place of the menu's scene is on it. */
bool IsAt(f32 x, f32 y);
/** A click or a tap on it: the list opens as soon as the Settings page is there, which the caller turns to. */
void Choose();
/** How far the tab of this menu (WinMenu) has moved to the side to make room. */
f32 GetShift(s32 menu);

}  // namespace leave_tab
}  // namespace pce

/** One frame with the controls while it is the chosen one. False: it isn't. `outTurn` is what a page returns. */
bool pce_RunLeaveTab(ui::hud::WinWork* wp, s32* outTurn);
/** What a page returned, before the menu turns to the tab beside it: this tab stands between the last and the first. */
s32 pce_TurnToLeaveTab(ui::hud::WinWork* wp, s32 turn);
