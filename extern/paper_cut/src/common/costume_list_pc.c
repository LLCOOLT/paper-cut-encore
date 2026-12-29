/* The Wardrobe's costumes as a list (core/include/port/costume.h, docs/COSTUMES.md): their names, the one chosen,
 * stepping it, and the notice of a new one. Which are unlocked and whom each fits is the game's to answer
 * (portCostumeUnlocked, portCostumeFits), as is drawing them. */
#include <stdio.h>
#include "port/costume.h"
#include "port/lua_mods.h"
#include "port/replay.h"
#include "port/settings.h"
#include "port/tr.h"

/* (their order is the setting's: new ones only ever go at the end) */
static const char* const kNames[PORT_COSTUMES] = {
    "Koopa shell", "Paratroopa wings", "Spiky Goomba helmet", "Paragoomba wings", "Boo sheet",
    "X-Naut hood", "Bob-omb key",      "Buzzy Beetle shell",  "Spiny shell",
};

static int* costumeSetting(void) {
    static int* sOn;
    if (sOn == NULL) {
        sOn = portSettingsDeclare("costume", 0, 0, PORT_COSTUMES);
    }
    return sOn;
}

int portCostumeCount(void) {
    return PORT_COSTUMES;
}

const char* portCostumeName(int i) {
    return i >= 0 && i < PORT_COSTUMES ? kNames[i] : "?";
}

int portCostumeCurrent(void) {
    int* on = costumeSetting();
    /* a Lua mod's choice wins while it runs (looks.set_costume); not online or in replays,
     * where a HUD mod runs per machine and the costume's pose is in the game's pool */
    const int lua = portReplayActive() ? -1 : portLuaCostumeChoice();
    if (lua >= 0) {
        return lua <= PORT_COSTUMES ? lua : 0;
    }
    return on != NULL ? *on : 0;
}

void portCostumeSet(int costume) {
    int* on = costumeSetting();
    if (on != NULL && costume >= 0 && costume <= PORT_COSTUMES) {
        *on = costume;
    }
}

int portCostumeUnlockedCount(void) {
    int i, n = 0;
    for (i = 0; i < PORT_COSTUMES; i++) {
        n += portCostumeUnlocked(i) != 0;
    }
    return n;
}

void portCostumeStep(int dir) {
    int* on = costumeSetting();
    int i, c;
    if (on == NULL) {
        return;
    }
    c = *on;
    for (i = 0; i <= PORT_COSTUMES; i++) {
        c = ((c + dir) % (PORT_COSTUMES + 1) + PORT_COSTUMES + 1) % (PORT_COSTUMES + 1);
        if (c == 0 || (portCostumeUnlocked(c - 1) && portCostumeFits(c - 1))) {
            break;
        }
    }
    *on = c;
    portSettingsSave();
}

void portSaveStateNotice(const char* text); /* (savestate_aurora.c; gameplus_pc.c's weak stub) */

void portCostumeNews(PortCostumeNews* n, int playing, int field, int loads) {
    unsigned now = 0;
    int i;
    if (!playing) {
        n->settled = 0; /* (the title, a load: the next file's costumes noted afresh) */
        return;
    }
    if (!field) {
        return; /* (a Tattle in battle: said back in the field, after the room change too) */
    }
    for (i = 0; i < PORT_COSTUMES; i++) {
        now |= (unsigned)(portCostumeUnlocked(i) != 0) << i;
    }
    if (!n->settled || n->loads != loads) {
        n->had = now;
        n->loads = loads;
        n->settled = 1;
        return;
    }
    for (i = 0; i < PORT_COSTUMES; i++) {
        if ((now & ~n->had) & (1u << i)) {
            char text[160];
            snprintf(text, sizeof(text), "%s %s", portTr("New costume in the Wardrobe:"), portTr(kNames[i]));
            portSaveStateNotice(text);
            printf("[costume] unlocked: %s\n", kNames[i]);
            fflush(stdout);
            n->had |= 1u << i; /* (one a frame: the next one next frame) */
            return;
        }
    }
    n->had = now;
}
