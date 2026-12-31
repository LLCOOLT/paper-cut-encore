/* Finding features (core/include/port/discover.h): the ready notice, and what is ready from the start. No game here: when
 * the rest is ready and when a notice may come are the game's own (discover_list.h). The list and its marks:
 * discover_list.c. */
#include "port/mode_lending.h"
#include "port/discover.h"
#include "port/discover_list.h"
#include "port/replay.h"
#include "port/settings.h"
#include "port/statesync.h"
#include "port/tr.h"
#include "port/ui_kit.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define NOTICE_FRAMES 360 /* six seconds up, the window's own close after */
#define QUIET_FRAMES 90   /* the quiet moment held this long first: a scene's last line or a door's fade passed */
#define POLL_FRAMES 60

#define COUNT portDiscoverCount()

static int sShown = -1; /* -1 none; else how many the notice up tells */
static char sText[320];
static int sAge, sQuiet, sPollAt, sFrame, sNotices;
static const char* sWhy; /* why the ready ones wait (the log, once each change) */

int portDiscoverShowing(void) {
    return sShown >= 0;
}

/* the notices may show: the setting on, not online or in a replay, and the tests' rule */
static int allowed(void) {
    static int sRule = -1; /* 1 tests that warp to a map: none, unless $TTYD_DISCOVER=1 */
    static int* sOn;
    if (sRule < 0) {
        const char* force = getenv("TTYD_DISCOVER");
        /* (as What's new: tests, $TTYD_FAST or $TTYD_MAP, see none unless they ask; every test run has TTYD_FAST,
           and another feature's row reaching Rogueport would see the polled ones' notice over its pictures) */
        sRule = force != NULL ? atoi(force) == 0 : getenv("TTYD_MAP") != NULL || getenv("TTYD_FAST") != NULL;
        sOn = portSettingsDeclare("discover_notices", 1, 0, 1);
    }
    return !sRule && (sOn == NULL || *sOn) && !portStateSyncOn() && !portReplayActive();
}

/* what every game has from the start */
static const char* const kInTown[] = {
    "your_games",
    "play_as",
    "luigi_friends", /* (off by default, a pack of the presets: told once, whether or not a friend could join) */
    "battle_maker", /* (battle_maker.cpp: from the field, like the puzzles) */
    "brothers",
    "item_wheel",
    "spin_dash",
    "photo_mode",
    "item_editor",
    "changed_settings",
    "try_changes",
    "special_places",
    "scrapbook",
    "challenge_seals",
    "partner_permadeath",
    "more_rules",
    "luigi_challenge",
    "shine_hunt",
    "title_follows",
    "inn_chats",
    "legend_rank",
    "badge_builder",
    "badge_draft",
    "remix",
    "echoes",
    "randomizer",
    "archipelago",
    "accessibility",
    "mods",
    "shop_qty",
    "full_bag_store",
    "relay_play",
    "send_resume",
    "mod_sets",
    "loop_finder",
    "weekend_goal",
    "rando_plan",
    "rando_moves",
    "ap_yaml",
};

void portDiscoverReadyInTown(void) {
    int i;
    for (i = 0; i < (int)(sizeof(kInTown) / sizeof(kInTown[0])); i++) {
        portDiscoverReady(kInTown[i]);
    }
}

/* the game's own checks, then the settings' */
static void pollReady(void) {
    if (portGameLends(PORT_LEND_WORDS | PORT_LEND_POUCH)) {
        return; /* (a lent story, hammer or partners: asked again once the file's own are back) */
    }
    portDiscoverPollGame();
    { /* (one turned on from its own row: used, out of Things to try) */
        int i;
        for (i = 0; i < COUNT; i++) {
            const int* v = portDiscoverAt(i)->key != NULL ? portSettingsFind(portDiscoverAt(i)->key) : NULL;
            if (v != NULL && *v != 0 && !portDiscoverIsUsed(i)) {
                portDiscoverUsed(portDiscoverAt(i)->id);
            }
        }
    }
    portDiscoverPoll();
}

/* tests: $TTYD_DISCOVER_READY="id,id@frames,..." each ready at its frame of the field (1 by default); and
   $TTYD_DISCOVER_POLL=0 keeps the registry's own checks out (only the listed ones ready) */
static void testReady(void) {
    static const char* sList;
    static int sRead;
    char id[64];
    const char* p;
    if (!sRead) {
        sRead = 1;
        sList = getenv("TTYD_DISCOVER_READY");
    }
    for (p = sList; p != NULL && *p != '\0';) {
        const char* end = strchr(p, ',');
        const size_t n = end != NULL ? (size_t)(end - p) : strlen(p);
        const char* at;
        int when = 1;
        snprintf(id, sizeof(id), "%.*s", (int)(n < sizeof(id) ? n : sizeof(id) - 1), p);
        at = strchr(id, '@');
        if (at != NULL) {
            when = atoi(at + 1);
            id[at - id] = '\0';
        }
        if (sFrame == when) {
            portDiscoverReadyInTest(id);
        }
        p = end != NULL ? end + 1 : p + n;
    }
}

void portDiscoverFrame(void) {
    static int sPollOn = -1;
    const char* why;
    int i, waiting = 0, first = -1;
    portDiscoverIsReady(0); /* (discover.txt is read here, on the first frame: never first in the field) */
    if (portDiscoverOpening()) {
        return; /* (the opening: no feature is ready or used yet) */
    }
    if (portDiscoverField()) {
        sFrame++;
        testReady();
    }
    if (sPollOn < 0) {
        const char* e = getenv("TTYD_DISCOVER_POLL");
        sPollOn = e == NULL || atoi(e) != 0;
    }
    if (sPollOn && --sPollAt <= 0) {
        sPollAt = POLL_FRAMES;
        pollReady();
    }
    if (sShown >= 0) {
        if (++sAge >= NOTICE_FRAMES || portDiscoverBusy() != NULL || !allowed()) {
            printf("[discover] notice gone after %d frames%s\n", sAge, sAge >= NOTICE_FRAMES ? "" : " (its moment over)");
            fflush(stdout);
            sShown = -1;
        } else {
            /* at the top, by the screen and its safe area alone (PORT_UI_FIXED, the rule: never moved or
               rewrapped for touch controls); one window, its text made already in the menu language */
            portUiPostNotice("discover", PORT_UI_AT_TOP, PORT_UI_FIXED | (sAge == 1 ? PORT_UI_SOUND : 0), sText);
        }
        return;
    }
    for (i = 0; i < COUNT; i++) {
        if (portDiscoverWaits(i)) {
            if (first < 0) {
                first = i;
            }
            waiting++;
        }
    }
    if (waiting == 0 || !allowed()) {
        sQuiet = 0;
        return;
    }
    why = portDiscoverBusy();
    if (why != NULL) {
        if (why != sWhy) {
            printf("[discover] %d waiting: %s\n", waiting, why);
            fflush(stdout);
        }
        sWhy = why;
        sQuiet = 0;
        return;
    }
    sWhy = NULL;
    if (++sQuiet < QUIET_FRAMES) {
        return;
    }
    /* one window for all that wait: one says its own line, several say how many and where they are */
    if (waiting == 1) {
        snprintf(sText, sizeof(sText), "%s", portTrGame(portDiscoverAt(first)->line));
    } else {
        snprintf(sText, sizeof(sText), portTrGame("%d new things to try: Settings > General > Things to try."), waiting);
    }
    for (i = 0; i < COUNT; i++) {
        if (portDiscoverWaits(i)) {
            portDiscoverTold(i);
            printf("[discover] told %s\n", portDiscoverAt(i)->id);
        }
    }
    portDiscoverSave(); /* (once: a crash or a closed window doesn't bring it back) */
    sNotices++;
    printf("[discover] notice #%d (%d): %s\n", sNotices, waiting,
           waiting == 1 ? portDiscoverAt(first)->line : "%d new things to try: Settings > General > Things to try.");
    fflush(stdout);
    sShown = waiting;
    sAge = 0;
    sQuiet = 0;
}
