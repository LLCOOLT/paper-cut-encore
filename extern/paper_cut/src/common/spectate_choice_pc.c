/* Whom a watcher in an online room watches (port/spectate.h): the players there are to pick from, the pick, and the
 * moves asked of the free camera. Nothing here needs the game: its own half (Paper Cut's port/src/common/spectate_pc.c)
 * says when the choices are shown and moves the camera. */
#include "port/spectate.h"
#include "port/spectate_choice.h"
#include "port/statesync.h"
#include "port/tr.h"
#include <stdio.h>
#include <string.h>

void portCoopNoticeMade(const char* shown); /* a notice over the picture, already the game's text (keeps the pointer) */

PortSpectateChosen gPortSpectate = {1, -1, {0.0f, 0.0f, 0.0f, 1.0f, 0.0f, 0.0f, 0.0f}};

#define sChoice gPortSpectate.choice
#define sRequest gPortSpectate.request
#define sFree gPortSpectate.free

/* the players to choose from, by number (the host first), then the free camera (0) */
int portSpectateChoices(int out[PORT_SPECTATE_CHOICES]) {
    int n = 0, p;
    for (p = 1; p <= 4; p++) {
        if (portStateSyncSpectatable(p)) {
            out[n++] = p;
        }
    }
    out[n++] = 0;
    return n;
}

int portSpectateCount(void) {
    int c[PORT_SPECTATE_CHOICES];
    return portSpectateChoices(c);
}

int portSpectateCurrent(void) {
    int c[PORT_SPECTATE_CHOICES];
    const int n = portSpectateChoices(c);
    int i;
    for (i = 0; i < n; i++) {
        if (c[i] == sChoice) {
            return i;
        }
    }
    return 0;
}

/* a player's name as the overlay shows it (UTF-8), or "Player N" */
static void nameOf(int p, char* out, int cap) {
    const char* n = portStateSyncPlayerName(p);
    if (n != NULL && n[0] != '\0') {
        snprintf(out, (size_t)cap, "%s", n);
    } else {
        snprintf(out, (size_t)cap, portTr("Player %d"), p);
    }
}

int portSpectateChoice(int i, char* name, int cap) {
    int c[PORT_SPECTATE_CHOICES];
    const int n = portSpectateChoices(c);
    if (i < 0 || i >= n) {
        if (name != NULL && cap > 0) {
            name[0] = '\0';
        }
        return -1;
    }
    if (name != NULL && cap > 0) {
        if (c[i] == 0) {
            snprintf(name, (size_t)cap, "%s", portTr("Free camera"));
        } else {
            nameOf(c[i], name, cap);
        }
    }
    return c[i];
}

int portSpectateFollowed(void) {
    return sChoice;
}

void portSpectateFreeReset(void) {
    sFree.x = sFree.z = sFree.yaw = 0.0f;
    sFree.zoom = 1.0f;
    sFree.dragX = sFree.dragY = sFree.wheel = 0.0f;
}

/* the new choice said: over the picture (the game's font) and in the log */
void portSpectateChoose(int player) {
    static char sText[160];
    if (player == sChoice) {
        return;
    }
    sChoice = player;
    portSpectateFreeReset();
    if (player == 0) {
        printf("[spectate] free camera\n");
        /* (the name alone: the strip's hint under it says how it moves, and two at once said it twice) */
        snprintf(sText, sizeof(sText), "%s", portTrGame("Free camera"));
    } else {
        char name[SS_NAME * 2];
        portStateSyncPlayerNameShown(player, name, sizeof(name));
        if (name[0] == '\0') {
            snprintf(name, sizeof(name), portTrGame("Player %d"), player);
        }
        printf("[spectate] following player %d (%s)\n", player, portStateSyncPlayerName(player));
        snprintf(sText, sizeof(sText), portTrGame("Watching %s."), name);
    }
    fflush(stdout);
    portCoopNoticeMade(sText);
}

void portSpectatePick(int i) {
    sRequest = i;
}

void portSpectateStep(int dir) {
    int c[PORT_SPECTATE_CHOICES];
    const int n = portSpectateChoices(c);
    const int at = portSpectateCurrent();
    portSpectateChoose(c[((at + (dir < 0 ? -1 : 1)) % n + n) % n]);
}

void portSpectateDrag(float dx, float dy) {
    if (sChoice == 0 && portSpectateOn()) {
        sFree.dragX += dx;
        sFree.dragY += dy;
    }
}

void portSpectateZoom(float notches) {
    if (sChoice == 0 && portSpectateOn()) {
        sFree.wheel += notches;
    }
}
