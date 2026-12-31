/* The roguelike's run profile (docs/ROGUELIKE.md; core/include/port/rogue_meta.h, rogue_profile.h): roguelike_profile.txt,
 * apart from the story's saves. Medals earned by each run, spent on unlocks, and the encores open. */
#include "port/rogue_profile.h"
#include "port/achievements.h"
#include "port/file_pc.h"
#include "port/file_write.h"
#include "port/labs.h"
#include "port/net_sdl.h"
#include "port/playbill.h"
#include "port/rogue.h"
#include "port/rogue_meta.h"
#include "port/settings.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* --- the unlocks --- */

typedef struct Unlock {
    const char* key; /* the profile's */
    const char* name;
    const char* note;
    int cost;
    int needs;
} Unlock;

static const Unlock kUnlocks[ROGUE_UNLOCKS] = {
    {"coin_purse", "A coin purse", "Each run starts with 20 coins for the shops.", 10, -1},
    {"start_badge", "A badge to start", "Each run starts with a 1 BP badge, worn.", 15, -1},
    {"start_badge2", "A second badge to start", "Each run starts with another 1 BP badge, worn.", 35,
     ROGUE_UNLOCK_BADGE},
    {"start_partner", "A partner to start", "Each run starts with a partner beside Mario.", 25, -1},
    {"revive", "A revive",
     "Once a run, a battle lost is fought again with HP and FP full instead of ending the run.", 30, -1},
    {"revive2", "A second revive", "A second revive in each run.", 60, ROGUE_UNLOCK_REVIVE},
    {"fourth_choice", "A fourth choice", "Every pick offers four rewards instead of three.", 40, -1},
    {"new_events", "New events",
     "Event floors can also be a dojo (a partner's next rank for coins) or a bargain bin (an item swapped for a "
     "better one).",
     20, -1},
};

/* --- the profile (roguelike_profile.txt): the settings page's thread and the game's, under one lock --- */

static SDL_Mutex* sLock;
static int sRead;
static int sMedals, sEarned, sOwned; /* sOwned: bits of ROGUE_UNLOCK_* */
static int sEncoreOpen;               /* the highest encore open (a run won at the one below opens it) */
static int sConverted;                /* the medals and unlocks went to the Playbill (once) */
static int sLastMedals, sLastCount;  /* the last run's, for the page's card */

/* the next field of a list (s: where it goes on, cut at sep), or NULL at its end */
static char* field(char** s, char sep) {
    char* f = *s;
    char* at;
    if (f == NULL || *f == '\0') {
        return NULL;
    }
    at = strchr(f, sep);
    if (at != NULL) {
        *at = '\0';
        *s = at + 1;
    } else {
        *s = NULL;
    }
    return f;
}

static void lock(void) {
    if (sLock != NULL) {
        SDL_LockMutex(sLock);
    }
}

static void unlock(void) {
    if (sLock != NULL) {
        SDL_UnlockMutex(sLock);
    }
}

static void profilePath(char* out, size_t size) {
    snprintf(out, size, "%s/roguelike_profile.txt", portSettingsUserPath());
}

static void writeProfile(void);

/* (under the lock) (again: it couldn't be read before, and what was earned meanwhile is added to it) */
static void readProfile(void) {
    char p[1024], line[512];
    int again;
    FILE* f;
    if (sRead) {
        return;
    }
    sRead = 1;
    profilePath(p, sizeof(p));
    again = portKeptHeld(p);
    f = portKeptOpen(p, "r", &sRead);
    if (f == NULL) {
        return;
    }
    while (fgets(line, sizeof(line), f) != NULL) {
        char* v = strchr(line, '=');
        line[strcspn(line, "\r\n")] = '\0';
        if (line[0] == '#' || v == NULL) {
            continue;
        }
        *v++ = '\0';
        if (strcmp(line, "medals") == 0) {
            sMedals += atoi(v);
        } else if (strcmp(line, "earned") == 0) {
            sEarned += atoi(v);
        } else if (strcmp(line, "converted") == 0) {
            sConverted = atoi(v) != 0;
        } else if (strcmp(line, "encore") == 0) {
            const int open = atoi(v);
            sEncoreOpen = open > ROGUE_ENCORES ? ROGUE_ENCORES : open > sEncoreOpen ? open : sEncoreOpen;
        } else if (strcmp(line, "unlocks") == 0) {
            char* k;
            while ((k = field(&v, ',')) != NULL) {
                int i;
                for (i = 0; i < ROGUE_UNLOCKS; i++) {
                    if (strcmp(k, kUnlocks[i].key) == 0) {
                        sOwned |= 1 << i;
                    }
                }
            }
        }
    }
    fclose(f);
    sMedals = sMedals < 0 ? 0 : sMedals;
    if (again) {
        writeProfile();
    }
}

/* (under the lock) */
static void writeProfile(void) {
    char p[1024], text[1024];
    int n, i, first = 1;
    n = snprintf(text, sizeof(text),
                 "# Paper Cut's roguelike profile: medals to spend, medals earned in all, the highest encore open, "
                 "the unlocks bought\n"
                 "medals=%d\nearned=%d\nencore=%d\nconverted=%d\nunlocks=",
                 sMedals, sEarned, sEncoreOpen, sConverted);
    for (i = 0; i < ROGUE_UNLOCKS && n > 0 && n < (int)sizeof(text) - 32; i++) {
        if (sOwned & (1 << i)) {
            n += snprintf(text + n, sizeof(text) - (size_t)n, "%s%s", first ? "" : ",", kUnlocks[i].key);
            first = 0;
        }
    }
    if (n > 0 && n < (int)sizeof(text) - 2) {
        text[n++] = '\n';
        text[n] = '\0';
    }
    profilePath(p, sizeof(p));
    if (!portFileWriteAll(p, text, strlen(text))) {
        printf("[rogue] the profile couldn't be written\n");
        fflush(stdout);
    }
}

int portRogueMedals(void) {
    int n;
    lock();
    readProfile();
    n = sMedals;
    unlock();
    return n;
}

int portRogueMedalsEarned(void) {
    int n;
    lock();
    readProfile();
    n = sEarned;
    unlock();
    return n;
}

/* One currency (the Playbill's tickets): the unlocks are its rows "rogue.<key>" (playbill_unlocks.inc), bought
   here or at the Box Office; the medals are the runs' score only. A profile's medals and the unlocks they bought
   before are the Playbill's once (convertMedals). */
static const char* unlockId(int u) {
    static char ids[ROGUE_UNLOCKS][32];
    if (ids[u][0] == '\0') {
        snprintf(ids[u], sizeof(ids[u]), "rogue.%s", kUnlocks[u].key);
    }
    return ids[u];
}

/* the Playbill's tickets are the currency while its Lab is on; else the medals as before */
int portRogueTickets(void) {
    return portLabOn("playbill");
}

int portRogueUnlockOwned(int u) {
    int n;
    if (u < 0 || u >= ROGUE_UNLOCKS) {
        return 0;
    }
    if (portRogueTickets()) {
        return portUnlockOwned(unlockId(u));
    }
    lock();
    readProfile();
    n = (sOwned >> u) & 1;
    unlock();
    return n;
}

int portRogueUnlockCost(int u) {
    if (u < 0 || u >= ROGUE_UNLOCKS) {
        return 0;
    }
    return portRogueTickets() ? portUnlockCost(portUnlockIndex(unlockId(u))) : kUnlocks[u].cost;
}

int portRogueWallet(void) {
    return portRogueTickets() ? portPlaybillTickets() : portRogueMedals();
}

int portRogueUnlockNeeds(int u) {
    return u >= 0 && u < ROGUE_UNLOCKS ? kUnlocks[u].needs : -1;
}

const char* portRogueUnlockName(int u) {
    return u >= 0 && u < ROGUE_UNLOCKS ? kUnlocks[u].name : "";
}

const char* portRogueUnlockNote(int u) {
    return u >= 0 && u < ROGUE_UNLOCKS ? kUnlocks[u].note : "";
}

int portRogueUnlockBuy(int u, const char** why) {
    *why = NULL;
    if (u < 0 || u >= ROGUE_UNLOCKS) {
        *why = "No such unlock.";
        return 0;
    }
    if (portRogueUnlockOwned(u)) {
        *why = "Already unlocked.";
    } else if (kUnlocks[u].needs >= 0 && !portRogueUnlockOwned(kUnlocks[u].needs)) {
        *why = "Unlock the one before it first.";
    } else if (!portRogueTickets()) {
        lock();
        readProfile();
        if (sMedals < kUnlocks[u].cost) {
            *why = "Not enough medals: runs earn them.";
        } else {
            sMedals -= kUnlocks[u].cost;
            sOwned |= 1 << u;
            writeProfile();
            printf("[rogue] unlocked %s for %d medals (%d left)\n", kUnlocks[u].key, kUnlocks[u].cost, sMedals);
            fflush(stdout);
        }
        unlock();
    } else if (portUnlockBuy(unlockId(u), why)) {
        printf("[rogue] unlocked %s for %d tickets (%d left)\n", kUnlocks[u].key, portRogueUnlockCost(u),
               portPlaybillTickets());
        fflush(stdout);
    }
    return *why == NULL;
}

/* once: the medals a profile has to spend become tickets (two medals a ticket, the unlocks' prices halved alike),
   the unlocks it bought the Playbill's (game thread, the first frame) */
void rogueProfileConvert(void) {
    int u, medals, owned, paid = 0;
    if (!portRogueTickets()) {
        return; /* (the Playbill off: the medals stay the currency) */
    }
    lock();
    readProfile();
    medals = sMedals;
    owned = sOwned;
    if (sConverted || !sRead) { /* (not to be read now: at the next start) */
        unlock();
        return;
    }
    sConverted = 1;
    sMedals = 0;
    writeProfile();
    unlock();
    for (u = 0; u < ROGUE_UNLOCKS; u++) {
        if (owned & (1 << u)) {
            portUnlockGrant(unlockId(u));
        }
    }
    if (medals / 2 > 0) {
        paid = portModeReward(PB_ROGUE, PB_REWARD_BONUS, medals / 2, "rogue.medals");
    }
    printf("[rogue] medals converted once: %d medals -> %d tickets, unlocks %#x now the Playbill's\n", medals, paid,
           owned);
    fflush(stdout);
}

int portRogueLastMedals(int* medals, int* total) {
    int n;
    lock();
    readProfile();
    *medals = sLastMedals;
    *total = sMedals;
    n = sLastCount;
    unlock();
    return n;
}

int portRogueEncoreOpen(void) {
    int n;
    lock();
    readProfile();
    n = sEncoreOpen;
    unlock();
    return n;
}

void rogueProfileInit(void) {
    if (sLock == NULL) {
        sLock = SDL_CreateMutex();
    }
}

void rogueProfileSetMedals(int medals) {
    lock();
    readProfile();
    sMedals = medals;
    writeProfile();
    unlock();
}

const char* rogueProfileUnlockKey(int unlock) {
    return unlock >= 0 && unlock < ROGUE_UNLOCKS ? kUnlocks[unlock].key : "";
}

void rogueProfileEnded(int result, int cleared, int floors, int bosses, int difficulty, int encore, int daily) {
    int m;
    cleared = cleared < 0 ? 0 : cleared;
    m = cleared + 3 * bosses + (result == ROGUE_WON ? 5 + floors / 5 : 0);
    if (difficulty == ROGUE_EASY) {
        m = (m + 1) / 2;
    } else if (difficulty == ROGUE_HARD) {
        m += m / 2;
    }
    lock();
    readProfile();
    sEarned += m; /* (with the Playbill on, a score: the tickets are the currency, paid below and on the results) */
    if (!portRogueTickets()) {
        sMedals += m;
    }
    /* a run won at the highest encore open (not on Easy) opens the next */
    if (result == ROGUE_WON && difficulty != ROGUE_EASY && encore >= sEncoreOpen && sEncoreOpen < ROGUE_ENCORES) {
        sEncoreOpen = encore + 1;
        printf("[rogue] encore %d open\n", sEncoreOpen);
    }
    sLastMedals = m;
    sLastCount++;
    writeProfile();
    printf("[rogue] medals: +%d (%d now, %d earned in all)\n", m, sMedals, sEarned);
    fflush(stdout);
    {
        const int open = sEncoreOpen;
        unlock();
        /* the Playbill (port/include/port/playbill.h): a run played, its goals, the rank by the encores won (1 a
           win, 2 encore 2, 3 encore 4, 4 encore 7, 5 encore 10) */
        portModePlayed(PB_ROGUE);
        portModeGoal(PB_ROGUE, "first_run");
        if (daily) {
            portModeGoal(PB_ROGUE, "daily");
        }
        if (result == ROGUE_WON) {
            /* (the highest encore won: this run's, or the one below the highest open) */
            const int won = encore > open - 1 ? encore : open - 1;
            portModeGoal(PB_ROGUE, "win");
            portAchievementCounterMax("rogue_won", 1);              /* (Rave Reviews) */
            portAchievementCounterMax("rogue_encore", encore); /* (Encore!: encore 3 or higher) */
            if (encore >= 3) {
                portModeGoal(PB_ROGUE, "encore3");
            }
            portModeRank(PB_ROGUE, won >= 10 ? 5 : won >= 7 ? 4 : won >= 4 ? 3 : won >= 2 ? 2 : 1);
        }
    }
}
