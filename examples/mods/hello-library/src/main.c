/* A mod in C (docs/MOD_LIBRARIES.md). Everything it can call is in features/code_mods/papercut_mod_api.h. */
#include "papercut_mod_api.h"

#include <stdio.h>

static const PcModHost* host;

/* On every picture, in 640 by 480. */
static void renderOverlay(void* user) {
    char text[64];
    (void)user;
    if (!host->game->ready(host)) {
        return;
    }
    snprintf(text, sizeof(text), "Coins %d, story %d", host->game->stat(host, PCMOD_STAT_COINS), host->game->story(host));
    host->draw->text(host, 20.0f, 440.0f, 18.0f, 0xFFE070FFu, text);
}

/* After the game has worked out a hit; 0 is Mario's side. */
static int damage(void* user, int amount, int attackerSide, int targetSide) {
    (void)user;
    (void)targetSide;
    return attackerSide == 0 ? amount * host->settings->get(host, "damage", 2) : amount;
}

PCMOD_ENTRY(given) {
    PcModEvents events = {sizeof(PcModEvents)};
    host = given;
    events.renderOverlay = renderOverlay;
    events.damage = damage;
    host->core->setEvents(host, &events);
    host->core->log(host, "started");
    return 0;
}
