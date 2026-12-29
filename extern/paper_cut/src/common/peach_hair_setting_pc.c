/* Peach's hairstyle, the setting (core/include/port/peach_hair.h). The ponytail itself is put on her model by the game's
 * half (Paper Cut's: port/src/common/peach_hair_pc.c). */
#include <stddef.h>
#include <stdio.h>
#include <dolphin/types.h>
#include "port/peach_hair.h"
#include "port/settings.h"

static int* setting(void) {
    static int* sOn;
    if (sOn == NULL) {
        sOn = portSettingsDeclare("peach_ponytail", 0, 0, 1);
    }
    return sOn;
}

int portPeachPonytailOn(void) {
    int* on = setting();
    return on != NULL && *on != 0;
}

void portPeachPonytailSet(int on) {
    int* s = setting();
    if (s == NULL) {
        return;
    }
    *s = on != 0;
    portSettingsSave();
    printf("[peach_hair] hairstyle %s\n", on ? "Ponytail" : "Original");
    fflush(stdout);
}
