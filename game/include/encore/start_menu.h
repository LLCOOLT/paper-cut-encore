#pragma once
// What features do in the pages of the Start menu.

namespace ui {
namespace hud {
struct WinWork;
}  // namespace hud
}  // namespace ui

/** Before a page of the Start menu reads the frame's buttons: the steps that the pointer makes in it (menu_mouse). */
void pce_PointMenu(ui::hud::WinWork* wp);

/** One frame of the Items or the Badges page: "Find". True: its list is up and has the buttons. */
bool pce_FindInMenu(ui::hud::WinWork* wp, bool isBadges);
