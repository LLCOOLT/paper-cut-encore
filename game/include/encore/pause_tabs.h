#pragma once
// What Paper Cut adds to the Start menu's pages (features/pause_tabs).

#include "types.h"

namespace ui {
namespace hud {
struct WinWork;
}  // namespace hud
}  // namespace ui

/** One frame of a page, before the game's own work on it. True: the frame was used, and `outTurn` is what the page returns. */
bool pce_MarioTabOverlay(ui::hud::WinWork* wp, s32* outTurn);
bool pce_PartyTabOverlay(ui::hud::WinWork* wp, s32* outTurn);
bool pce_ItemTabOverlay(ui::hud::WinWork* wp, s32* outTurn);
bool pce_BadgeTabOverlay(ui::hud::WinWork* wp, bool isWindow, s32* outTurn);
bool pce_LogTabOverlay(ui::hud::WinWork* wp, s32* outTurn);

/** The menu's tab that a finger or the mouse has just pressed on one of our pages, once; -1 for none. */
s32 pce_HitNativePauseTab(ui::hud::WinWork* wp);
