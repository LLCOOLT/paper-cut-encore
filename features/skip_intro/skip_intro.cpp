#include "skip_intro.h"

#include "port/settings.h"

int pce_GetBootFile();  // features/paper_cut/launcher_saves.cpp
extern "C" int portSettingsPeek(const char* userPath, const char* key, int def);

bool pce_SkipsIntro() {
    // (from the file: the logos come before anything else has asked for the settings)
    static const bool s_IsOn = portSettingsPeek(nullptr, "skip_intro", 0) != 0;
    return s_IsOn || pce_GetBootFile() >= 0;  // (chosen in the launcher: straight to the file)
}
