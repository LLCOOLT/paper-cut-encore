// Second language under the text (Language tab): its row. Reading the other language and showing it are the game's own (the
// GameCube game's: port/settings/features/dual_text.cpp).
#include "port/dual_text.h"
#include "port/settings.h"

#include <cstring>

namespace {

const char* const kChoices[PORT_DUAL_TEXT_REMAKE_COUNT] = {"Off",    "English", "Japanese", "German",
                                                           "French", "Spanish", "Italian",  "Dutch"};

const bool sAdded = [] {
  // (the remake has every language in itself, and changes over at once)
  const bool isDisc = std::strncmp(PORT_GAME_ID, "G8M", 3) == 0;
  const int count = isDisc ? PORT_DUAL_TEXT_COUNT : PORT_DUAL_TEXT_REMAKE_COUNT;
  portSettingsDeclare("second_text", PORT_DUAL_TEXT_OFF, 0, count - 1);
  portSettingsAddChoice("Language", "Second language under the text",
                        isDisc ? "Shows each message in a second language under its window, read from your "
                                 "own disc of that release. From the next start."
                               : "Shows each message in a second language under its window.",
                        isDisc ? PORT_SETTING_NEXT_START : 0, "second_text", kChoices, count,
                        "second language two languages bilingual dual subtitle learn japanese english text");
  return true;
}();

} // namespace

extern "C" const char* portDualTextName(int choice) {
  return kChoices[choice >= 0 && choice < PORT_DUAL_TEXT_REMAKE_COUNT ? choice : PORT_DUAL_TEXT_OFF];
}
