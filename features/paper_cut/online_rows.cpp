// Rows of Paper Cut's Multiplayer page that can do nothing in this game, and aren't shown.
#if defined(__APPLE__)
#include <TargetConditionals.h>
#endif

#include "framework/kit.h"
#include "port/settings.h"

namespace {

const char* const NOT_HERE[] = {
    "",  // (so that the list is never empty)
#if defined(__ANDROID__) || (defined(__APPLE__) && TARGET_OS_IPHONE)
    "p2_window",  // one window is all there is
#endif
};

void HideRows() {
    static bool s_IsDone = false;
    if (!s_IsDone) {
        s_IsDone = true;
        for (const char* const key : NOT_HERE) {
            if (key[0] == '\0') {
                continue;
            }
            portSettingsSetShown(key, [] { return 0; });
        }
    }
}
pce::features::EachFrame s_Frame(HideRows);

}  // namespace
