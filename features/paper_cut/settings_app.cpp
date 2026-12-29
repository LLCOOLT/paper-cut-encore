// iPhone and iPad: some settings also stand in the system's Settings app (port/ios/Settings.bundle), as Paper Cut's do. What the player
// changes there counts here at the start and when the game comes back to the front; what they change in the game stands there soon after.
#if defined(__APPLE__)
#include <TargetConditionals.h>
#endif
#if defined(TARGET_OS_IPHONE) && TARGET_OS_IPHONE
#include <string.h>

#include <string>

#include "encore/features.h"
#include "framework/kit.h"
#include "port/settings.h"

extern "C" bool pce_ios_settings_app_get(const char* key, int* value);
extern "C" void pce_ios_settings_app_set(const char* key, int value);

namespace {

/** The keys of Settings.bundle/Root.plist. */
const char* const KEYS[] = {
    "pictures_a_second", "fps", "text_speed", "ff_toggle", "rumble", "rumble_strength", "touch_haptics", "touch_opacity",
    "touch_size", "auto_run", "volume", "music_volume", "sfx_volume",
};
const int COUNT = sizeof(KEYS) / sizeof(KEYS[0]);

bool GetHere(const char* key, int* value) {
    if (const int* const own = portSettingsFind(key)) {
        *value = *own;
        return true;
    }
    int number = 0;
    for (int i = 0; const char* const name = portSettingsFieldAt(i, &number); i++) {
        if (strcmp(name, key) == 0) {
            *value = number;
            return true;
        }
    }
    return false;
}

void Compare() {
    static int s_Told[COUNT];  // what stood in both at the last look
    static bool s_IsKnown[COUNT];
    bool isChanged = false;
    for (int i = 0; i < COUNT; i++) {
        // (kept from one start to the next: only a value that isn't the last one told is a change of the player's over there)
        const std::string toldKey = std::string("told.") + KEYS[i];
        int here = 0, there = 0;
        if (!GetHere(KEYS[i], &here)) {
            continue;
        }
        if (!s_IsKnown[i]) {
            s_IsKnown[i] = pce_ios_settings_app_get(toldKey.c_str(), &s_Told[i]);
        }
        const bool isThere = pce_ios_settings_app_get(KEYS[i], &there);
        if (isThere && there != here && (!s_IsKnown[i] || there != s_Told[i])) {
            isChanged = portSettingsSetKey(KEYS[i], std::to_string(there).c_str()) != 0 || isChanged;
            GetHere(KEYS[i], &here);  // (a value it doesn't take stays as it was)
        }
        if (!isThere || there != here) {
            pce_ios_settings_app_set(KEYS[i], here);
        }
        if (!s_IsKnown[i] || s_Told[i] != here) {
            pce_ios_settings_app_set(toldKey.c_str(), here);
            s_Told[i] = here;
            s_IsKnown[i] = true;
        }
    }
    if (isChanged) {
        portSettingsApply();
        portSettingsSaveSoon();
    }
}

pce::features::EachFrame s_Compare([] {
    static int s_Frames = 0;
    if (s_Frames++ % 30 == 0) {  // once a second; nothing is drawn, so nothing runs, while the app is away
        Compare();
    }
});

}  // namespace
#endif
