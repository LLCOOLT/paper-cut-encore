// What Paper Cut's launcher asks about translations of the game's text (settings/launcher_ui.cpp). Here a translation is a mod
// (features/mods/mods.h) and stands among the choices of "Text language", so there is nothing of its own to draw.
#include <string>

void pce_LookForTranslations();  // comfort_language.cpp

/** Called in every picture of the page with "Text language" on it. */
void portTranslationsLauncherDrawParts(float, int, float) { pce_LookForTranslations(); }
bool portTranslationsLauncherBusy() { return false; }
bool portTranslationsTakePicked(const char*) { return false; }
std::string portTranslationsCredits() { return ""; }
