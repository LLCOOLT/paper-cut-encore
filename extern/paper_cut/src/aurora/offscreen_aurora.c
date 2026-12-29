/* $TTYD_OFFSCREEN (core/include/port/offscreen.h). Cut out of main_aurora.c. */
#include <stdlib.h>

#include "port/offscreen.h"

int portOffscreen(void) {
    static int sOffscreen = -1;
    if (sOffscreen < 0) {
#if defined(__ANDROID__) || (defined(TARGET_OS_IOS) && TARGET_OS_IOS) || defined(__EMSCRIPTEN__)
        sOffscreen = 0;
#else
        const char* v = getenv("TTYD_OFFSCREEN");
        sOffscreen = v != NULL && v[0] != '\0' && v[0] != '0';
#endif
    }
    return sOffscreen;
}
