/* Bingo (core/include/port/party.h, docs/MODES.md): a 5x5 card of goals from a seed, its marks, owners, lines and clock.
 * What a goal's item or partner is called, and whether the file in play meets a goal, is the game's side's
 * (core/include/port/bingo_card.h; Paper Cut's: port/src/aurora/bingo_aurora.c).
 *
 * The card: each goal has a difficulty from 1 to 5; five of each are drawn (no two of a kind: one coin goal, one level
 * goal...), and laid out on a pandiagonal Latin square ((2 row + column) mod 5), so every row, column and diagonal holds
 * one goal of each difficulty. The same seed makes the same card on every computer (our own generator:
 * core/include/port/party_rand.h). The card, its marks and its clock are kept in <user>/bingo.txt. */
#include "port/bingo_card.h"
#include "port/file_pc.h"
#include "port/file_write.h"
#include "port/gc_numbers.h"
#include "port/party.h"
#include "port/mode_lending.h"
#include "port/playmodes.h"
#include "port/settings.h"
#include "port/statesync.h"
#include "port/tr.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

int portTitleTempFile(void); /* title_menu_aurora.c: the title's file for the modes, never saved */

const PortBingoGoal kGoals[] = {
    /* 1: the prologue and chapter 1 */
    {PORT_BINGO_PARTNER, 1, GC_PARTNER_KOOPS},
    {PORT_BINGO_COINS, 1, 100},
    {PORT_BINGO_LEVEL, 1, 3},
    {PORT_BINGO_STARPIECE, 1, 5},
    {PORT_BINGO_SHINE, 1, 1},
    {PORT_BINGO_BADGES, 1, 5},
    {PORT_BINGO_TATTLES, 1, 10},
    {PORT_BINGO_ITEM, 1, GC_ITEM_SUN_STONE},
    {PORT_BINGO_ITEM, 1, GC_ITEM_MOON_STONE},
    {PORT_BINGO_ITEM, 1, GC_ITEM_FIRE_FLOWER},
    {PORT_BINGO_ITEM, 1, GC_ITEM_HONEY_SYRUP},
    {PORT_BINGO_ITEM, 1, GC_ITEM_MYSTERY},
    {PORT_BINGO_EQUIPPED, 1, 3},
    {PORT_BINGO_MAXBP, 1, 6},
    /* 2: chapters 1 and 2 */
    {PORT_BINGO_PARTNER, 2, GC_PARTNER_FLURRIE},
    {PORT_BINGO_ITEM, 2, GC_ITEM_DIAMOND_STAR},
    {PORT_BINGO_ITEM, 2, GC_ITEM_PAPER_CURSE},
    {PORT_BINGO_ITEM, 2, GC_ITEM_PLANE_CURSE},
    {PORT_BINGO_ITEM, 2, GC_ITEM_PUNI_ORB},
    {PORT_BINGO_ITEM, 2, GC_ITEM_CONTACT_LENS},
    {PORT_BINGO_ITEM, 2, GC_ITEM_LIFE_SHROOM},
    {PORT_BINGO_ITEM, 2, GC_ITEM_THUNDER_RAGE},
    {PORT_BINGO_ITEM, 2, GC_ITEM_BOOS_SHEET},
    {PORT_BINGO_ITEM, 2, GC_ITEM_COCONUT},
    {PORT_BINGO_BOOTS, 2, 2},
    {PORT_BINGO_LEVEL, 2, 6},
    {PORT_BINGO_TATTLES, 2, 25},
    {PORT_BINGO_RECIPES, 2, 3},
    {PORT_BINGO_TROUBLES, 2, 3},
    {PORT_BINGO_MAXHP, 2, 20},
    {PORT_BINGO_RANK, 2, 1},
    {PORT_BINGO_BADGES, 2, 12},
    /* 3: chapters 2 to 4 */
    {PORT_BINGO_PARTNER, 3, GC_PARTNER_YOSHI},
    {PORT_BINGO_PARTNER, 3, GC_PARTNER_VIVIAN},
    {PORT_BINGO_ITEM, 3, GC_ITEM_EMERALD_STAR},
    {PORT_BINGO_ITEM, 3, GC_ITEM_GOLD_STAR},
    {PORT_BINGO_ITEM, 3, GC_ITEM_TUBE_CURSE},
    {PORT_BINGO_ITEM, 3, GC_ITEM_CHAMPS_BELT},
    {PORT_BINGO_ITEM, 3, GC_ITEM_ULTRA_SHROOM},
    {PORT_BINGO_ITEM, 3, GC_ITEM_JAMMIN_JELLY},
    {PORT_BINGO_ITEM, 3, GC_ITEM_SHOOTING_STAR},
    {PORT_BINGO_ITEM, 3, GC_ITEM_MOUSSE_CAKE},
    {PORT_BINGO_ITEM, 3, GC_ITEM_KEEL_MANGO},
    {PORT_BINGO_HAMMER, 3, 2},
    {PORT_BINGO_COINS, 3, 300},
    {PORT_BINGO_LEVEL, 3, 10},
    {PORT_BINGO_STARPIECE, 3, 15},
    {PORT_BINGO_TATTLES, 3, 50},
    {PORT_BINGO_TROUBLES, 3, 8},
    {PORT_BINGO_PIT, 3, 10},
    {PORT_BINGO_CRYSTALS, 3, 3},
    {PORT_BINGO_EQUIPPED, 3, 8},
    /* 4: chapters 4 to 6 */
    {PORT_BINGO_PARTNER, 4, GC_PARTNER_BOBBERY},
    {PORT_BINGO_PARTNER, 4, GC_PARTNER_MSMOWZ},
    {PORT_BINGO_ITEM, 4, GC_ITEM_RUBY_STAR},
    {PORT_BINGO_ITEM, 4, GC_ITEM_SAPPHIRE_STAR},
    {PORT_BINGO_ITEM, 4, GC_ITEM_BOAT_CURSE},
    {PORT_BINGO_ITEM, 4, GC_ITEM_CHUCKOLA_COLA},
    {PORT_BINGO_ITEM, 4, GC_ITEM_TRAIN_TICKET},
    {PORT_BINGO_ITEM, 4, GC_ITEM_ZESS_DYNAMITE},
    {PORT_BINGO_ITEM, 4, GC_ITEM_COURAGE_MEAL},
    {PORT_BINGO_BOOTS, 4, 3},
    {PORT_BINGO_COINS, 4, 500},
    {PORT_BINGO_LEVEL, 4, 15},
    {PORT_BINGO_SHINE, 4, 5},
    {PORT_BINGO_BADGES, 4, 30},
    {PORT_BINGO_TATTLES, 4, 75},
    {PORT_BINGO_RECIPES, 4, 10},
    {PORT_BINGO_MAXHP, 4, 35},
    {PORT_BINGO_MAXBP, 4, 18},
    {PORT_BINGO_RANK, 4, 2},
    {PORT_BINGO_PIT, 4, 30},
    /* 5: chapters 6 to 8, and the long way round */
    {PORT_BINGO_ITEM, 5, GC_ITEM_GARNET_STAR},
    {PORT_BINGO_ITEM, 5, GC_ITEM_BLIMP_TICKET},
    {PORT_BINGO_ITEM, 5, GC_ITEM_SPACE_FOOD},
    {PORT_BINGO_HAMMER, 5, 3},
    {PORT_BINGO_COINS, 5, 999},
    {PORT_BINGO_LEVEL, 5, 20},
    {PORT_BINGO_STARPIECE, 5, 30},
    {PORT_BINGO_BADGES, 5, 45},
    {PORT_BINGO_TATTLES, 5, 100},
    {PORT_BINGO_RECIPES, 5, 20},
    {PORT_BINGO_TROUBLES, 5, 20},
    {PORT_BINGO_PIT, 5, 50},
    {PORT_BINGO_CRYSTALS, 5, 6},
    {PORT_BINGO_EQUIPPED, 5, 15},
};

#define GOAL_COUNT ((int)(sizeof(kGoals) / sizeof(kGoals[0])))

static char sSeed[PORT_BINGO_SEED_MAX + 1];
static short sCell[PORT_BINGO_CELLS]; /* kGoals index, -1 none */
static unsigned sDone;                /* bit per cell */
static unsigned char sOwner[PORT_BINGO_CELLS];
static long long sStartedAt;          /* time(): the card's start */
static unsigned long long sFirstLine; /* ms after the start, 0 not yet */
static int sChanges, sRead, sLockout;
static int sTeam; /* one card for everyone in the host's adventure (portBingoSetTeam) */
static int sMine; /* a card made, or put away, while the file couldn't be read: that one counts, not the file's */

static void path(char* out, size_t size) {
    snprintf(out, size, "%s/bingo.txt", portSettingsUserPath());
}

static void save(void) {
    char p[1024];
    FILE* f;
    path(p, sizeof(p));
    f = portFileWriteOpen(p, "w");
    if (f == NULL) {
        return;
    }
    fprintf(f, "seed %s\nstart %lld\nfirst %llu\ndone %x\n", sSeed[0] != '\0' ? sSeed : "-", sStartedAt, sFirstLine,
            sDone);
    if (sTeam) {
        fprintf(f, "team 1\n"); /* (1.0; an older game reads up to the marks) */
    }
    portFileWriteClose(f, p);
}

static void make(const char* seed) {
    PortPartyRand r;
    int picked[5][5];
    int count[5] = {0, 0, 0, 0, 0};
    unsigned groups = 0; /* the kinds already on the card (but items and partners) */
    int order[GOAL_COUNT];
    int i, t;
    snprintf(sSeed, sizeof(sSeed), "%s", seed);
    r.s = portPartyRandHash(sSeed);
    for (i = 0; i < GOAL_COUNT; i++) {
        order[i] = i;
    }
    for (i = GOAL_COUNT - 1; i > 0; i--) { /* shuffled, then taken in turn */
        const int j = portPartyRandBelow(&r, i + 1);
        const int k = order[i];
        order[i] = order[j];
        order[j] = k;
    }
    for (i = 0; i < GOAL_COUNT; i++) {
        const PortBingoGoal* g = &kGoals[order[i]];
        const int tier = g->tier - 1;
        const unsigned bit = 1u << g->kind;
        if (count[tier] >= 5) {
            continue;
        }
        if (g->kind != PORT_BINGO_ITEM && g->kind != PORT_BINGO_PARTNER) {
            if (groups & bit) {
                continue;
            }
            groups |= bit;
        }
        picked[tier][count[tier]++] = order[i];
    }
    for (t = 0; t < 5; t++) {
        int n = 0;
        for (i = 0; i < PORT_BINGO_CELLS; i++) {
            const int row = i / 5, col = i % 5;
            if ((2 * row + col) % 5 == t) {
                sCell[i] = (short)(n < count[t] ? picked[t][n] : -1);
                n++;
            }
        }
    }
}

static void readSaved(void) {
    char p[1024], seed[64];
    long long start = 0;
    unsigned long long first = 0;
    unsigned done = 0;
    FILE* f;
    if (sRead) {
        return;
    }
    sRead = 1;
    if (!sMine) {
        memset(sCell, 0xFF, sizeof(sCell));
    }
    path(p, sizeof(p));
    f = portKeptOpen(p, "r", &sRead);
    if (sMine && sRead) { /* (to be read again, or gone: nothing of the card in play was written until now) */
        if (f != NULL) {
            fclose(f);
        }
        sMine = 0;
        save();
        return;
    }
    if (f == NULL) {
        return;
    }
    if (fscanf(f, "seed %63s start %lld first %llu done %x", seed, &start, &first, &done) == 4 &&
        strcmp(seed, "-") != 0) {
        make(seed);
        sStartedAt = start;
        sFirstLine = first;
        sDone = done & ((1u << PORT_BINGO_CELLS) - 1);
        sTeam = fscanf(f, " team %d", &sTeam) == 1 && sTeam != 0;
        printf("[bingo] card %s from bingo.txt\n", sSeed); /* (the field tracker is drawn by ImGui) */
        fflush(stdout);
    }
    fclose(f);
}

const char* portBingoSeed(void) {
    readSaved();
    return sSeed;
}

void portBingoNew(const char* seed) {
    char made[PORT_BINGO_SEED_MAX + 1];
    readSaved();
    if (seed == NULL || seed[0] == '\0') {
        static const char kChars[] = "23456789ABCDEFGHJKMNPQRSTUVWXYZ";
        PortPartyRand r;
        int i;
        r.s = (unsigned long long)time(NULL) * 2654435761ull ^ (unsigned long long)(size_t)&r;
        for (i = 0; i < 6; i++) {
            made[i] = kChars[portPartyRandBelow(&r, (int)sizeof(kChars) - 1)];
        }
        made[6] = '\0';
        seed = made;
    } else {
        /* one word of printable letters, so the file and the room take it as it is */
        int i, n = 0;
        for (i = 0; seed[i] != '\0' && n < PORT_BINGO_SEED_MAX; i++) {
            const char c = seed[i];
            if ((c >= '0' && c <= '9') || (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || c == '-' || c == '_') {
                made[n++] = c >= 'a' && c <= 'z' ? (char)(c - 32) : c;
            }
        }
        made[n] = '\0';
        if (n == 0) {
            snprintf(made, sizeof(made), "BINGO");
        }
        seed = made;
    }
    make(seed);
    sDone = 0;
    memset(sOwner, 0, sizeof(sOwner));
    sStartedAt = (long long)time(NULL);
    sFirstLine = 0;
    sTeam = 0;
    sMine = !sRead;
    sChanges++;
    save();
    printf("[bingo] card %s\n", sSeed);
    fflush(stdout);
}

void portBingoSetTeam(void) {
    readSaved();
    sTeam = 1;
    save();
}

void portBingoClear(void) {
    readSaved();
    sSeed[0] = '\0';
    memset(sCell, 0xFF, sizeof(sCell));
    sDone = 0;
    sTeam = 0;
    memset(sOwner, 0, sizeof(sOwner));
    sChanges++;
    save();
}

static const char* templateOf(const PortBingoGoal* g) {
    switch (g->kind) {
    case PORT_BINGO_ITEM:
        return "Get %s";
    case PORT_BINGO_PARTNER:
        return "%s joins the party";
    case PORT_BINGO_COINS:
        return "%d coins at once";
    case PORT_BINGO_LEVEL:
        return "Level %d";
    case PORT_BINGO_STARPIECE:
        return "%d Star Pieces at once";
    case PORT_BINGO_SHINE:
        return "%d Shine Sprites at once";
    case PORT_BINGO_BADGES:
        return "%d badges found";
    case PORT_BINGO_TATTLES:
        return "%d Tattle Log entries";
    case PORT_BINGO_RECIPES:
        return "%d recipes cooked";
    case PORT_BINGO_TROUBLES:
        return "%d troubles solved";
    case PORT_BINGO_MAXHP:
        return "%d max HP";
    case PORT_BINGO_MAXBP:
        return "%d max BP";
    case PORT_BINGO_PIT:
        return "Pit of 100 Trials: floor %d";
    case PORT_BINGO_RANK:
        return g->a >= 2 ? "A partner at Ultra Rank" : "A partner at Super Rank";
    case PORT_BINGO_BOOTS:
        return g->a >= 3 ? "The Ultra Boots" : "The Super Boots";
    case PORT_BINGO_HAMMER:
        return g->a >= 3 ? "The Ultra Hammer" : "The Super Hammer";
    case PORT_BINGO_CRYSTALS:
        return "%d Crystal Stars";
    case PORT_BINGO_EQUIPPED:
        return "%d badges worn at once";
    }
    return "?";
}

void portBingoCellText(int i, int game, char* out, size_t size) {
    const PortBingoGoal* g;
    const char* t;
    readSaved();
    if (size == 0) {
        return;
    }
    out[0] = '\0';
    if (i < 0 || i >= PORT_BINGO_CELLS || sCell[i] < 0) {
        return;
    }
    g = &kGoals[sCell[i]];
    t = game ? portTrGame(templateOf(g)) : portTr(templateOf(g));
    if (g->kind == PORT_BINGO_ITEM || g->kind == PORT_BINGO_PARTNER) {
        char name[128];
        portBingoGoalName(g, game, name, sizeof(name));
        snprintf(out, size, t, name);
    } else if (strstr(t, "%d") != NULL) {
        snprintf(out, size, t, g->a);
    } else {
        snprintf(out, size, "%s", t);
    }
}

int portBingoDone(int i) {
    readSaved();
    return i >= 0 && i < PORT_BINGO_CELLS && (sDone >> i & 1u) != 0;
}

int portBingoOwner(int i) {
    return i >= 0 && i < PORT_BINGO_CELLS ? sOwner[i] : 0;
}

void portBingoSetOwner(int i, int owner) {
    if (i >= 0 && i < PORT_BINGO_CELLS && sOwner[i] != (unsigned char)owner) {
        sOwner[i] = (unsigned char)owner;
        sChanges++;
    }
}

void portBingoSetLockout(int on) {
    if (sLockout != (on != 0)) {
        sLockout = on != 0;
        if (!sLockout) {
            memset(sOwner, 0, sizeof(sOwner));
        } else if (sTeam) {
            sTeam = 0; /* (that card taken into a room: each player's own from here) */
            save();
        }
        sChanges++;
    }
}

int portBingoLockout(void) {
    return sLockout;
}

/* the squares that count: done, and in lockout this player's own */
static unsigned counted(void) {
    unsigned m = sDone;
    int i;
    if (sLockout) {
        for (i = 0; i < PORT_BINGO_CELLS; i++) {
            if (sOwner[i] != 1) {
                m &= ~(1u << i);
            }
        }
    }
    return m;
}

static unsigned lineMask(int line) {
    unsigned m = 0;
    int k;
    for (k = 0; k < 5; k++) {
        const int cell = line < 5 ? line * 5 + k          /* rows */
                         : line < 10 ? k * 5 + (line - 5) /* columns */
                         : line == 10 ? k * 6             /* the diagonal */
                                      : k * 4 + 4;        /* the other */
        m |= 1u << cell;
    }
    return m;
}

int portBingoLines(void) {
    int line, n = 0;
    readSaved();
    for (line = 0; line < 12; line++) {
        const unsigned m = lineMask(line);
        if ((counted() & m) == m) {
            n++;
        }
    }
    return n;
}

int portBingoCount(void) {
    unsigned d;
    int n = 0;
    readSaved();
    for (d = counted(); d != 0; d &= d - 1) {
        n++;
    }
    return n;
}

int portBingoChanges(void) {
    return sChanges;
}

unsigned long long portBingoElapsed(void) {
    readSaved();
    if (sSeed[0] == '\0' || sStartedAt == 0) {
        return 0;
    }
    return (unsigned long long)((long long)time(NULL) - sStartedAt) * 1000ull;
}

unsigned long long portBingoFirstLine(void) {
    return sFirstLine;
}

int portBingoCheck(int (*met)(const PortBingoGoal* goal, void* user), void* user) {
    unsigned newly = 0;
    int i;
    readSaved();
    for (i = 0; i < PORT_BINGO_CELLS; i++) {
        if (sCell[i] >= 0 && !(sDone >> i & 1u) && met(&kGoals[sCell[i]], user)) {
            newly |= 1u << i;
        }
    }
    if (newly == 0) {
        return 0;
    }
    sDone |= newly;
    sChanges++;
    if (sFirstLine == 0 && portBingoLines() > 0) {
        sFirstLine = portBingoElapsed();
        if (sFirstLine == 0) {
            sFirstLine = 1;
        }
    }
    save();
    for (i = 0; i < PORT_BINGO_CELLS; i++) {
        if (newly >> i & 1u) {
            char text[160];
            portBingoCellText(i, 0, text, sizeof(text));
            printf("[bingo] square %d done: %s\n", i + 1, text);
        }
    }
    fflush(stdout);
    return 1;
}
