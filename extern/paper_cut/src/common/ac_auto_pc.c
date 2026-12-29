/* The "Automatic action commands (on, off)" binding (core/include/port/ac_auto.h, gameplus.h): both assists' settings put
 * to automatic and back to what they were, and its notice. */
#include "port/ac_auto.h"
#include "port/dojo.h"
#include "port/gameplus.h"
#include "port/menu_tap.h"
#include "port/one_switch.h"
#include "port/replay.h"
#include "port/settings.h"
#include "port/statesync.h"
#include "port/toggles.h"
#include "port/ui_kit.h"

#include <stdio.h>

#define AC_AUTO_NOTICE_FRAMES 120 /* two seconds */
static const char* sAcAutoNotice; /* English (portTrGame'd by the kit), NULL: none */
static int sAcAutoNoticeLeft;

static void acAutoNotice(const char* english) {
    sAcAutoNotice = english;
    sAcAutoNoticeLeft = AC_AUTO_NOTICE_FRAMES;
    printf("[ac auto] %s\n", english);
    fflush(stdout);
}

#define AC_DOJO_NOTICE "Automatic action commands are off in the Dojo."

void portAcAssistsDojoNotice(void) {
    const int* a = portSettingsFind("ac_attack_assist");
    const int* g = portSettingsFind("ac_guard_assist");
    /* (only when an assist would have been on: the dojo's battles have none, portGameplus) */
    if ((a != NULL && *a != 0) || (g != NULL && *g != 0) || portAcAutoMode()) {
        acAutoNotice(AC_DOJO_NOTICE);
    }
}

int portAcAutoToggle(void) {
    static int* sPrev; /* what the two were before the last "on": attack + 4 * guard + 1; 0 none */
    char text[8];
    int attack, guard;
    if (portAcAutoPlace() == 0) {
        return 0; /* (the title, a load: nothing to show it on) */
    }
    if (sPrev == NULL) {
        sPrev = portSettingsDeclare("ac_auto_toggle_prev", 0, 0, 16);
    }
    if (portStateSyncOn()) {
        acAutoNotice("Not online: action command assists stay as the room set them.");
        return 1;
    }
    if (portReplayActive()) {
        acAutoNotice("Not while a replay records or plays.");
        return 1;
    }
    if (portConsoleAccurate()) {
        acAutoNotice("Console-accurate mode is on: action commands are up to you.");
        return 1;
    }
    if (portDojoRunning()) {
        acAutoNotice(AC_DOJO_NOTICE); /* (the setting left alone: the dojo's battles have no assist anyway) */
        return 1;
    }
    if (portAcAutoMode()) {
        acAutoNotice("Action commands are automatic in this mode.");
        return 1;
    }
    {
        const int* a = portSettingsFind("ac_attack_assist");
        const int* g = portSettingsFind("ac_guard_assist");
        attack = a != NULL ? *a : 0;
        guard = g != NULL ? *g : 0;
    }
    if (attack == 2 && guard == 2) {
        /* off: what they were before (both off when nothing was kept, or it was automatic already) */
        int pa = 0, pg = 0;
        if (sPrev != NULL && *sPrev > 0) {
            pa = (*sPrev - 1) & 3;
            pg = ((*sPrev - 1) >> 2) & 3;
        }
        if (pa == 2 && pg == 2) {
            pa = pg = 0;
        }
        snprintf(text, sizeof(text), "%d", pa);
        portSettingsSetKey("ac_attack_assist", text);
        snprintf(text, sizeof(text), "%d", pg);
        portSettingsSetKey("ac_guard_assist", text);
        acAutoNotice("Automatic action commands: off");
    } else {
        if (sPrev != NULL) {
            *sPrev = attack + 4 * guard + 1;
        }
        portSettingsSetKey("ac_attack_assist", "2");
        portSettingsSetKey("ac_guard_assist", "2");
        acAutoNotice("Automatic action commands: on");
    }
    portSettingsSave();
    return 1;
}

int portAcAutoOn(void) {
    const int* a = portSettingsFind("ac_attack_assist");
    const int* g = portSettingsFind("ac_guard_assist");
    return a != NULL && g != NULL && *a == 2 && *g == 2;
}

void portAcAutoFrame(void) {
    if (sAcAutoNoticeLeft > 0) {
        sAcAutoNoticeLeft--;
        /* (not over the Start menu or Settings: their own rows show the assists; in battle the command menu counts
           as a menu, and the key is pressed at it, so the notice shows there, at the top) */
        if (sAcAutoNotice != NULL && (!portMenuOpen() || portAcAutoPlace() == 2)) {
            portUiPostNotice("ac-auto", PORT_UI_AT_TOP, PORT_UI_ENGLISH, sAcAutoNotice);
        }
    }
}
