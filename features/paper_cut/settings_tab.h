#pragma once
// Paper Cut's Settings tab on the pause menu's Settings page: its tabs, sub-tabs and rows (extern/paper_cut:
// src/common/pause_rows.inc) in this game's own buttons, texts, finger and help box.

#include "types.h"

namespace ui {
namespace hud {
struct WinWork;
}
}  // namespace ui

/** The Settings page opens: puts Paper Cut's Settings on its sheet. Always taken: the page's own three buttons are on it. */
void pce_EnterPaperCutSettings(ui::hud::WinWork* wp);

/** What pce_RunPaperCutSettings asks for besides a menu page's own answers (0 stay, -1 and 1 the tab beside it, -2 close). */
const s32 PCE_SETTINGS_OPEN_VIBRATION = 2;
const s32 PCE_SETTINGS_OPEN_BRIGHTNESS = 3;
const s32 PCE_SETTINGS_OPEN_TITLE = 4;

/** One frame with the controls (winSettingMain). */
s32 pce_RunPaperCutSettings(ui::hud::WinWork* wp);

/**
 * Opens these Settings wherever the player is: on the Start menu's tab where that menu can open or is up, else on a sheet of
 * their own over the title, a battle or a scene. `tab`: a tab's English name, or "tab/page" (null: the home); `label`: a row
 * there, whose panel opens with it (null: none).
 */
void pce_OpenPaperCutSettings(const char* tab, const char* label);
/** The key and the button for them: the same press again closes them. */
void pce_TogglePaperCutSettings();
/** Paper Cut's own page with everything, a window over the game (tab: as above, or null): only for the rows that name it. */
void pce_OpenFullSettingsPage(const char* tab);
/** Out of them, and out of the Start menu around them. */
void pce_ClosePaperCutSettings();
/** They are shown and take the controls. */
bool pce_IsPaperCutSettingsUp();
/** The Start menu's tab at this place of the picture, or -1. */
s32 pce_FindStartMenuTab(ui::hud::WinWork* wp, f32 x, f32 y);

/** That tab opens as if it had been pressed; -1, or the open one: nothing happens. */
void pce_PressStartMenuTab(s32 tab);

/** The menu closes or another tab is opened: no more input. The buttons go with the sheet. */
void pce_ExitPaperCutSettings();

/** The pause menu's tab a finger or the mouse has just pressed while these Settings are open, once; -1 for none. */
s32 pce_TakePaperCutSettingsTab();
