/* The fun toggles' switches (core/include/port/toggles.h): their settings and what chaos mode turns on for a while. What
 * each does to the game's drawing and to Mario is the game's half (Paper Cut's: port/src/common/fun_pc.c). */
#include "port/toggles.h"
#include "port/settings.h"
#include <stddef.h>

/* (NULL: chaos mode's only, no setting) */
static const char* const kKeys[PORT_FUN_COUNT] = {"fun_big_heads", "fun_moon_gravity", NULL, "fun_spin",
                                                  "fun_cool"};
static int* sOn[PORT_FUN_COUNT];
static int sNever; /* a toggle with no setting: never on by itself */
static unsigned sChaos; /* chaos mode's effects running now (chaos_pc.c), a bit per toggle */

void portFunDeclare(void) {
    int i;
    if (sOn[0] != NULL) {
        return;
    }
    for (i = 0; i < PORT_FUN_COUNT; i++) {
        sOn[i] = kKeys[i] != NULL ? portSettingsDeclare(kKeys[i], 0, 0, 1) : &sNever;
    }
}

int portFunOn(int which) {
    if (which < 0 || which >= PORT_FUN_COUNT) {
        return 0;
    }
    portFunDeclare();
    return (*sOn[which] || (sChaos & (1u << which))) && !portConsoleAccurate();
}

void portFunChaosSet(int which, int on) {
    if (which >= 0 && which < PORT_FUN_COUNT) {
        sChaos = on ? sChaos | (1u << which) : sChaos & ~(1u << which);
    }
}
