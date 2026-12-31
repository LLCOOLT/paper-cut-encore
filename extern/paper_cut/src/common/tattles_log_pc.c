/* The Tattle Log's Paper Cut page (core/include/port/tattles_plus.h): every foe Paper Cut adds with a Tattle, each its own
 * entry once Goombella has tattled it, kept in <user>/pc_tattles.txt. The entries come from the modes; the fights that
 * tattle them are the game's side (port/src/aurora/tattles_plus_aurora.c). */
#include "port/tattles_plus.h"
#include "port/tattles_log.h"
#include "port/file_pc.h"
#include "port/file_write.h"
#include "port/labs.h"
#include "port/registry_full.h"
#include "port/settings.h"
#include "port/tr.h"

#include <stdio.h>
#include <string.h>

int portTattlesPlusOn(void) {
    return portLabOn("tattles_plus");
}

/* the raid's bosses (raid_aurora.c's kBosses, by name): who they are, then the raid's rules */
static const struct {
    const char* english;
    const char* intro;
} kRaid[] = {
    {"Bonetail", "It's Bonetail, raid style! The bony old dragon from the very bottom of the Pit is back, and "
                 "tougher than ever."},
    {"Hooktail", "It's Hooktail, raid style! She's still got that huge appetite, and now she wants the whole "
                 "party for lunch."},
    {"Magnus von Grapple 2.0", "It's Magnus von Grapple 2.0, raid style! The X-Nauts must have bolted every spare "
                               "part they had onto it."},
    {"Gloomtail", "It's Gloomtail, raid style! His breath is as nasty as ever, and he isn't sharing this room with "
                  "anybody."},
    {"Macho Grubba", "It's Macho Grubba, raid style! He found yet another way to pump himself up. So much for fair "
                     "fights!"},
    {"Smorg", "It's Smorg, raid style! A whole swarm of it, squished together into one big, angry cloud."},
};
#define RAID_INTROS ((int)(sizeof(kRaid) / sizeof(kRaid[0])))
/* in the Tattle Log: for two players, the borrowed attacks as they go week by week */
static const char kRaidLog[] =
    "In a raid, {BOSS} has {HP} max HP for two players, and a quarter more for each player past two.<p>Every week "
    "the raid borrows two other bosses' attacks. Phase 2 brings a shell, and phase 3 a fury only Superguards from "
    "everyone can stop.<k>";

const char* (*gPortTattlesGameText)(const char* english);

/* a text in the menu language: 0 the settings page (UTF-8), 1 the game's font, 2 a game message */
static const char* tr(const char* english, int game) {
    return game == 0 ? portTr(english)
           : game == 1 || gPortTattlesGameText == NULL ? portTrGame(english)
                                                       : gPortTattlesGameText(english);
}

/* the {...} tokens filled in */
void portTattlesFillTokens(char* out, int size, const char* in, const char* boss, int hp, int atk, int def,
                       const char* move1, const char* move2, int floor) {
    int at = 0;
    if (size <= 0) {
        return;
    }
    while (*in != '\0' && at < size - 1) {
        char num[16];
        const char* put = NULL;
        int skip = 0;
        if (*in == '{') {
            static const char* const kTok[] = {"{HP}", "{ATK}", "{DEF}", "{BOSS}", "{MOVE1}", "{MOVE2}", "{FLOOR}"};
            int t;
            for (t = 0; t < 7; t++) {
                const size_t n = strlen(kTok[t]);
                if (strncmp(in, kTok[t], n) == 0) {
                    skip = (int)n;
                    switch (t) {
                    case 0: snprintf(num, sizeof(num), "%d", hp); put = num; break;
                    case 1: snprintf(num, sizeof(num), "%d", atk); put = num; break;
                    case 2: snprintf(num, sizeof(num), "%d", def); put = num; break;
                    case 3: put = boss; break;
                    case 4: put = move1; break;
                    case 5: put = move2; break;
                    default: snprintf(num, sizeof(num), "%d", floor); put = num; break;
                    }
                    break;
                }
            }
        }
        if (skip > 0) {
            at += snprintf(out + at, (size_t)(size - at), "%s", put != NULL ? put : "");
            at = at > size - 1 ? size - 1 : at;
            in += skip;
        } else {
            out[at++] = *in++;
        }
    }
    out[at] = '\0';
}

static int (*sRaidHp)(const char* english, int players);

/* --- the Tattle Log's Paper Cut page ---------------------------------------------------------------------- */

#define ENTRIES 48
typedef struct {
    char key[48];
    const char* english;
    const char* tattle;
    const char* lab;
    int raid; /* the raid's boss i + 1 (its Tattle made from kRaidLog) */
} Entry;
static Entry sEntry[ENTRIES];
static int sEntries;

#define KEYS 64
static char sKey[KEYS][48];
static int sKeys = -1;

static void keysPath(char* out, size_t size) {
    snprintf(out, size, "%s/pc_tattles.txt", portSettingsUserPath());
}

static int sKeysRead;

static int keysWrite(void) {
    char path[1024];
    FILE* f;
    int i;
    keysPath(path, sizeof(path));
    if ((f = portFileWriteOpen(path, "w")) == NULL) {
        return 0;
    }
    fprintf(f, "# Paper Cut's own foes tattled (the Tattle Log's Paper Cut page)\n");
    for (i = 0; i < sKeys; i++) {
        fprintf(f, "%s\n", sKey[i]);
    }
    return portFileWriteClose(f, path);
}

/* (it couldn't be read before: those tattled meanwhile stay, the file's others after them) */
static void keysRead(void) {
    char path[1024], line[64];
    int met, i;
    FILE* f;
    if (sKeysRead) {
        return;
    }
    met = sKeys = sKeys < 0 ? 0 : sKeys;
    keysPath(path, sizeof(path));
    if ((f = portKeptOpen(path, "r", &sKeysRead)) == NULL) {
        return;
    }
    while (sKeys < KEYS && fgets(line, sizeof(line), f) != NULL) {
        const size_t n = strcspn(line, "\r\n");
        int c = n == sizeof(line) - 1 ? 0 : '\n';
        /* (a line longer than this, as the file's heading is: its end is no key. Read as one, ")", it was written back and
           one more came each time, until the last foes tattled had no room) */
        while (c != '\n' && c != EOF) {
            c = fgetc(f);
        }
        if (n == 1 && line[0] == ')') {
            line[0] = '#'; /* (one an older version wrote: not taken, so the next write leaves it out) */
        }
        line[n] = '\0';
        for (i = 0; i < met && strcmp(sKey[i], line) != 0; i++) {
        }
        if (n > 0 && line[0] != '#' && i == met) {
            snprintf(sKey[sKeys++], sizeof(sKey[0]), "%s", line);
        }
    }
    fclose(f);
    if (met > 0) {
        keysWrite();
    }
}

static int keyTattled(const char* key) {
    int i;
    keysRead();
    for (i = 0; key != NULL && i < sKeys; i++) {
        if (strcmp(sKey[i], key) == 0) {
            return 1;
        }
    }
    return 0;
}

/* 1 when it was new */
int portTattlesPlusKeyMark(const char* key) {
    if (key == NULL || key[0] == '\0' || keyTattled(key) || sKeys >= KEYS) {
        return 0;
    }
    snprintf(sKey[sKeys++], sizeof(sKey[0]), "%s", key);
    (void)keysWrite();
    return 1;
}

int portTattlesPlusEntryOf(const char* key) {
    int i;
    for (i = 0; key != NULL && i < sEntries; i++) {
        if (strcmp(sEntry[i].key, key) == 0) {
            return i;
        }
    }
    return -1;
}

void portTattlesPlusAddEntry(const char* key, const char* english, const char* tattle, const char* lab) {
    Entry* e;
    if (key == NULL || portTattlesPlusEntryOf(key) >= 0) {
        return;
    }
    if (sEntries >= ENTRIES) {
        portRegistryFull("Tattle log entries", ENTRIES);
        return;
    }
    e = &sEntry[sEntries++];
    snprintf(e->key, sizeof(e->key), "%s", key);
    e->english = english;
    e->tattle = tattle;
    e->lab = lab;
    e->raid = 0;
}

int portTattlesPlusLogCount(void) {
    return sEntries;
}

int portTattlesPlusLogShown(int i) {
    return i >= 0 && i < sEntries && portTattlesPlusOn() && (sEntry[i].lab == NULL || portLabOn(sEntry[i].lab));
}

int portTattlesPlusKeyTattled(const char* key) {
    return keyTattled(key);
}

int portTattlesPlusLogTattled(int i) {
    return i >= 0 && i < sEntries && keyTattled(sEntry[i].key);
}

const char* portTattlesPlusLogName(int i) {
    return i >= 0 && i < sEntries ? sEntry[i].english : "";
}

int portTattlesPlusLogRaid(int i) {
    return i >= 0 && i < sEntries && sEntry[i].raid > 0;
}

const char* portTattlesPlusLogTattle(int i, int game, char* out, int size) {
    if (size <= 0) {
        return out;
    }
    out[0] = '\0';
    if (i < 0 || i >= sEntries) {
        return out;
    }
    if (sEntry[i].raid > 0) {
        const int r = sEntry[i].raid - 1;
        char rules[900], tmpl[900], boss[64];
        /* (each translation copied: a translation may come back in a buffer the next one reuses) */
        snprintf(tmpl, sizeof(tmpl), "%s", tr(kRaidLog, game));
        snprintf(boss, sizeof(boss), "%s", tr(kRaid[r].english, game));
        portTattlesFillTokens(rules, (int)sizeof(rules), tmpl, boss, sRaidHp != NULL ? sRaidHp(kRaid[r].english, 2) : 0, 0, 0, NULL,
                   NULL, 0);
        snprintf(out, (size_t)size, "%s<p>%s", tr(kRaid[r].intro, game), rules);
    } else {
        snprintf(out, (size_t)size, "%s", tr(sEntry[i].tattle, game));
    }
    if (game != 2) { /* (a page, not the game's message: its page and end marks as breaks) */
        char* p;
        while ((p = strstr(out, "<p>")) != NULL) {
            p[0] = '\n';
            memmove(p + 1, p + 3, strlen(p + 3) + 1);
        }
        if ((p = strstr(out, "<k>")) != NULL) {
            *p = '\0';
        }
    }
    return out;
}

const char* portTattlesPlusRaidIntro(const char* english) {
    int r;
    for (r = 0; r < RAID_INTROS; r++) {
        if (strcmp(kRaid[r].english, english) == 0) {
            return kRaid[r].intro;
        }
    }
    return NULL;
}

void portTattlesPlusAddRaids(int (*hp)(const char* english, int players)) {
    int i;
    sRaidHp = hp;
    for (i = 0; i < RAID_INTROS; i++) {
        char key[48];
        snprintf(key, sizeof(key), "raid %s", kRaid[i].english);
        portTattlesPlusAddEntry(key, kRaid[i].english, NULL, NULL);
        if (sEntries > 0 && strcmp(sEntry[sEntries - 1].key, key) == 0) {
            sEntry[sEntries - 1].raid = i + 1;
        }
    }
}

const char* portTattlesPlusEntryKey(int i) {
    return i >= 0 && i < sEntries ? sEntry[i].key : "";
}
