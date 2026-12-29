/* Gold, the Journal's reward look: the setting (core/include/port/gold_look.h). Whether the file in play has earned it
 * (portGoldLookUnlocked) and how it is put on are the game's half (Paper Cut's: port/src/common/gold_look_pc.c). */
#include <stdio.h>
#include "port/gold_look.h"
#include "port/settings.h"

static int* setting(void) {
    static int* sOn;
    if (sOn == NULL) {
        sOn = portSettingsDeclare("gold_look", 0, 0, 1);
    }
    return sOn;
}

int portGoldLookChosen(void) {
    int* on = setting();
    return on != NULL && *on != 0;
}

int portGoldLookOn(void) {
    return portGoldLookChosen() && portGoldLookUnlocked();
}

void portGoldLookSet(int on) {
    int* s = setting();
    if (s == NULL) {
        return;
    }
    *s = on != 0;
    portSettingsSave();
    printf("[gold] look %s%s\n", on ? "on" : "off", on && !portGoldLookUnlocked() ? " (locked on this file)" : "");
    fflush(stdout);
}
