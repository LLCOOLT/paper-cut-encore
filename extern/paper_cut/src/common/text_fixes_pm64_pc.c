/* Text fixes (core/include/port/text_fixes.h), a linked Paper Mario 64's English: the ones that need nothing of the
 * game. The disc's own are text_fixes_pc.c's. */
#include "port/text_fixes.h"

#include <stdio.h>
#include <string.h>

#include "port/settings.h"

/* the switch, declared as text_fixes_pc.c does (whichever of the two asks first) */
static int on(void) {
    static const int* sOn;
    if (sOn == NULL) {
        sOn = portSettingsDeclare(PORT_TEXT_FIXES_KEY, 1, 0, 1);
    }
    return *sOn != 0;
}

/* a linked Paper Mario 64's own English (core/src/common/pm64_pc.c's decode): Bow's partner menu description, which
 * Goombella's Tattle of Bow standing in Creepy Steeple and the Party tab read, has her home in Forever Forest a
 * "castle"; it's Boo's Mansion (her own game's map and Tattles call it a mansion). The ROM's English has no other
 * castle in Forever Forest (Tubba Blubba's, in Gusty Gulch, is a real one). Playtest 12-16 */
static const struct {
    const char* what;
    const char* from;
    const char* to;
} kPm64Fixes[] = {
    {"Bow's description", "has a castle in Forever", "has a mansion in Forever"},
};
#define PM64_FIX_COUNT (sizeof(kPm64Fixes) / sizeof(kPm64Fixes[0]))

size_t portTextFixesPm64(char* text, size_t size, size_t len) {
    static unsigned sPm64Logged;
    size_t i;
    if (text == NULL || size == 0) {
        return len;
    }
    for (i = 0; i < PM64_FIX_COUNT; i++) {
        char* at = strstr(text, kPm64Fixes[i].from);
        const size_t from = strlen(kPm64Fixes[i].from), to = strlen(kPm64Fixes[i].to);
        if (at == NULL) {
            continue;
        }
        if (!on()) {
            if (!(sPm64Logged & (1u << (i * 2 + 1)))) {
                sPm64Logged |= 1u << (i * 2 + 1);
                printf("[text-fix] pm64 %s: switched off\n", kPm64Fixes[i].what);
                fflush(stdout);
            }
            continue;
        }
        if (len + to - from + 1 > size) {
            continue; /* (no room: the line as the ROM has it) */
        }
        memmove(at + to, at + from, strlen(at + from) + 1);
        memcpy(at, kPm64Fixes[i].to, to);
        len = len + to - from;
        if (!(sPm64Logged & (1u << (i * 2)))) {
            sPm64Logged |= 1u << (i * 2);
            printf("[text-fix] pm64 %s: fixed\n", kPm64Fixes[i].what);
            fflush(stdout);
        }
    }
    return len;
}
