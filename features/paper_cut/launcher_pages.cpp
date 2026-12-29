// What Paper Cut's launcher asks about translations of the game's text (settings/launcher_ui.cpp). This game has its own text
// in its own languages, and the menus' language is Paper Cut's row in the settings, so there is nothing to choose here.
#include <string>

void portTranslationsLauncherDrawParts(float, int, float) {}
bool portTranslationsLauncherBusy() { return false; }
bool portTranslationsTakePicked(const char*) { return false; }
std::string portTranslationsCredits() { return ""; }
