// Button prompts' row (Controls tab): which controller's or keyboard's buttons the game shows. button_prompts.h.
#include "port/settings.h"
#include "../button_prompts.h"

#include <cstring>

namespace {

const char* const* choices() {
  static const char* sNames[] = {"Auto (the controller used last)", "GameCube (the game's own)", "Xbox",
                                 "PlayStation", "Switch", "Keyboard", "Steam Deck"};
  if (std::strncmp(PORT_GAME_ID, "G8M", 3) != 0) {
    sNames[kOriginal] = "The game's own";
  }
  return sNames;
}

const bool sAdded = [] {
  portSettingsDeclare("button_prompts", kAuto, kAuto, kSteamDeck);
  portSettingsAddChoice("Controls", "Button prompts",
                        "The buttons the game shows (in its text, menus and action commands) drawn as the ones "
                        "that do those things on your controller or keyboard, where you've mapped them.",
                        0, "button_prompts", choices(), 7,
                        "button prompts icons glyphs xbox playstation ps4 ps5 switch steam deck keyboard controller");
  return true;
}();

} // namespace
