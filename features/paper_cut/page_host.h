#pragma once
// Paper Cut's settings page (extern/paper_cut/settings/settings_ui.cpp) over the game: what the player does reaches it here.

extern "C" {
// (settings/settings_ui.cpp and launcher_style.cpp; in Paper Cut their callers declare them too)
void portSettingsDraw(void);
int portSettingsIsOpen(void);
int portSettingsBoxUp(void);
int portSettingsPageBack(void);
void portSettingsToggle(void);
void portUiFontsFrame(void);
}

namespace pce {
namespace paper_cut {

/** In the layer's context, before Dear ImGui's NewFrame: the controller, the mouse, a finger and the keyboard, while a page is up. */
void FeedPage();
/** Between NewFrame and Render: the page, its questions and every overlay. */
void DrawPage();

}  // namespace paper_cut
}  // namespace pce
