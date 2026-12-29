/* Settings for this moment (port/include/port/settings_moment.h): the moments and their rows. The Settings home's
 * key and the results page that shows the rows: pause_settings_aurora.c (the search's page, its rows changed right
 * there). The setting itself: port/settings/features/settings_moment.cpp. */
#include "port/settings_moment.h"
#include "port/mode_leave.h"
#include "port/replay.h"
#include "port/world_now.h"
#include <string.h>

/* a row by its setting's key; label: its English label, for a row whose value is a choice made of other settings
 * (no key of its own to match) or as the key's fallback */
typedef struct MomentRow {
    const char* key;
    const char* label;
} MomentRow;

typedef struct Moment {
    const char* id;
    const char* key; /* the home's key: English, translated as drawn; "..." (it opens a page) */
    int (*now)(void);
    MomentRow rows[3];
} Moment;

static int inArea(const char* area) {
    return strncmp(portWorldRoom(), area, strlen(area)) == 0;
}

static int playing(int character) {
    return portWorldHero() == character;
}

static int parlor(void) {
    /* the Parlor's hall (gor_03, Rogueport's west side) and its four games' rooms */
    return playing(0) && (inArea("yuu_") || strcmp(portWorldRoom(), "gor_03") == 0);
}

static int glitzPit(void) {
    return playing(0) && inArea("tou_");
}

static int pit(void) {
    return playing(0) && inArea("jon_");
}

static int peach(void) {
    return playing(1);
}

static int bowser(void) {
    return playing(2);
}

/* the moments, the first that applies taken: a boss first (its rooms are in other moments' areas) */
static const Moment kMoments[] = {
    {"boss", "Right now: a boss is near...", portWorldBossNear,
     {{"battle_retry", "Retry this battle"}, {"gameover_retry", "Retry on Game Over"},
      {"ac_guard_assist", "Action commands: guards"}}},
    {"parlor", "Right now: Pianta Parlor...", parlor,
     {{"minigame_parlor_speed", "Pianta Parlor speed"}, {"parlor_league", "Parlor league"}, {NULL, NULL}}},
    {"glitz", "Right now: Glitz Pit...", glitzPit,
     {{"glitz_pit_kind", "Glitz Pit kindness"}, {"battle_retry", "Retry this battle"},
      {"pace_trims", "Shorter Glitz Pit and train trips"}}},
    {"pit", "Right now: Pit of 100 Trials...", pit,
     {{"pit_plus", "Pit of 100 Trials extras"}, {"battle_retry", "Retry this battle"},
      {"gameover_retry", "Retry on Game Over"}}},
    {"peach", "Right now: Peach...", peach,
     {{"minigame_dance_speed", "Peach's dance speed"}, {"skip_interludes", "Skip Peach's and Bowser's interludes"},
      {NULL, NULL}}},
    {"bowser", "Right now: Bowser...", bowser,
     {{"bowser_retry", "Retry in Bowser's stages"}, {"minigame_bowser_speed", "Bowser's stages speed"},
      {"skip_interludes", "Skip Peach's and Bowser's interludes"}}},
};
#define MOMENTS ((int)(sizeof(kMoments) / sizeof(kMoments[0])))

static const Moment* moment(void) {
    const int* on = portSettingsFind("settings_moment");
    int i;
    if ((on != NULL && *on == 0) || !portWorldPlaying() || portReplayActive() ||
        portModeLeaveLabel() != NULL) {
        return NULL; /* (a mode's rooms are the mode's: its own rules, not these) */
    }
    for (i = 0; i < MOMENTS; i++) {
        if (kMoments[i].now()) {
            return &kMoments[i];
        }
    }
    return NULL;
}

const char* portSettingsMomentKey(void) {
    const Moment* m = moment();
    return m != NULL ? m->key : NULL;
}

const char* portSettingsMomentId(void) {
    const Moment* m = moment();
    return m != NULL ? m->id : NULL;
}

int portSettingsMomentRows(PortSettingsPageRow* out, int max) {
    static PortSettingsPageRow page[1024];
    const char* tabs[32];
    const Moment* m = moment();
    const int nTabs = portSettingsTabOrder(tabs, 32);
    int n = 0, r;
    if (m == NULL) {
        return 0;
    }
    for (r = 0; r < 3 && m->rows[r].key != NULL && n < max; r++) {
        const int* value = portSettingsFind(m->rows[r].key);
        int t, found = 0;
        for (t = 0; t < nTabs && !found; t++) {
            int k;
            const int count = portSettingsTabKind(tabs[t]) != 0 ? portSettingsPageRows(tabs[t], page, 1024) : 0;
            for (k = 0; k < count && !found; k++) {
                const PortSettingsControl* c = &page[k].c;
                if (c->label == NULL || c->kind > 2) {
                    continue;
                }
                if ((value != NULL && c->value == value) || strcmp(c->label, m->rows[r].label) == 0) {
                    out[n] = page[k];
                    out[n].group = tabs[t]; /* (the page it is on: its heading on the results, where Go there goes) */
                    n++;
                    found = 1;
                }
            }
        }
    }
    return n;
}
