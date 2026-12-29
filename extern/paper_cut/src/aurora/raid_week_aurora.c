/* The raid boss (core/include/port/raid.h, docs/RAID.md): the bosses of the rotation, the attacks a phase can borrow, the
 * week's raid and the bosses' HP. The fight and the lobbies: port/src/aurora/raid_aurora.c. */
#include "port/raid.h"

#include "port/date_seed.h"
#include "port/labs.h"
#include "port/raid_week.h"
#include "port/tr.h"

#include <stdio.h>
#include <stdlib.h>

/* the bosses, in the order of port/src/aurora/raid_aurora.c's kBosses: the raid HP for two players, its own borrow (never
 * borrowed from itself); Raid 2.0: its HP for one player (sized for the lent loadout: about 12-14 turns) */
static const struct {
    const char* name;
    int hp, self, soloHp;
} kBosses[] = {
    {"Bonetail", 260, 2, 150},
    {"Hooktail", 160, 0, 100},
    {"Magnus von Grapple 2.0", 220, 5, 130},
    {"Gloomtail", 240, 1, 140},
    {"Macho Grubba", 180, 3, 110},
    {"Smorg", 200, 4, 120},
};
#define BOSSES PORT_RAID_BOSSES
_Static_assert(sizeof(kBosses) / sizeof(kBosses[0]) == PORT_RAID_BOSSES, "the bosses");

/* the attacks a phase can borrow, in the order of raid_aurora.c's kBorrows */
static const char* const kBorrows[] = {
    "Hooktail's flame",
    "Gloomtail's poison breath",
    "Bonetail's sleepy breath",
    "Macho Grubba's Power Lift",
    "Smorg's miasma",
    "Magnus 2.0's lasers",
    "Beldam's Ice Blast",
    "Doopliss's tricks",
    "Sir Grodus's staff",
    "the Shadow Queen's curse",
};
#define BORROWS PORT_RAID_BORROWS
_Static_assert(sizeof(kBorrows) / sizeof(kBorrows[0]) == PORT_RAID_BORROWS, "the borrows");

int portRaidBossCount(void) {
    return BOSSES;
}

const char* portRaidBossName(int boss) {
    return boss >= 0 && boss < BOSSES ? kBosses[boss].name : "";
}

int portRaidBorrowCount(void) {
    return BORROWS;
}

const char* portRaidBorrowName(int borrow) {
    return borrow >= 0 && borrow < BORROWS ? kBorrows[borrow] : "";
}

/* --- the week ----------------------------------------------------------------------- */

/* days since 1970-01-01 (UTC): the lockstep clock's (date_seed.h), read without moving it (a game
 * clock read moves it 1 us: the page and the menu's rows ask too) */
static unsigned dayNow(void) {
    return portDateDay();
}

int portRaidWeek(void) {
    return (int)((dayNow() + 3u) / 7u); /* 1970-01-01 was a Thursday: weeks from Monday */
}

void portRaidWeekText(int week, char* out, int size) {
    const int monday = week * 7 - 3;
    if (size <= 0) {
        return;
    }
    if (monday < 0) {
        snprintf(out, (size_t)size, "-");
        return;
    }
    {
        char iso[16];
        portDateText((unsigned)monday, iso, sizeof(iso));
        portDateShown(iso, out, (size_t)size); /* (shown: the language's date order) */
    }
}

/* The boss goes round the list week by week; the two borrows are drawn from the week's seed. */
int portRaidOfWeek(int week, int* borrowA, int* borrowB) {
    const int boss = (int)((unsigned)week % (unsigned)BOSSES);
    PortSeedRand r;
    int a, b;
    portSeedRandInit(&r, (unsigned)week * 7u + 0x5241u);
    do {
        a = (int)portSeedRandNext(&r, BORROWS);
    } while (a == kBosses[boss].self);
    do {
        b = (int)portSeedRandNext(&r, BORROWS);
    } while (b == kBosses[boss].self || b == a);
    if (borrowA != NULL) {
        *borrowA = a;
    }
    if (borrowB != NULL) {
        *borrowB = b;
    }
    return boss;
}

int portRaidHp(int boss, int players) {
    if (boss < 0 || boss >= BOSSES) {
        return 0;
    }
    players = players < 2 ? 2 : players > 4 ? 4 : players;
    return kBosses[boss].hp * (4 + players - 2) / 4; /* 2 players 100 %, 3 125 %, 4 150 % */
}

#define V2_PAR PORT_RAID_V2_PAR

int portRaidV2On(void) {
    return portLabOn("raid_v2");
}

/* HP grows less than the party: more heroes also means more openings (Monster Hunter's curves) */
int portRaidHpV2(int boss, int players) {
    static const int kPct[4] = {100, 135, 165, 190};
    const char* tune = getenv("TTYD_RAID_HP_PCT"); /* tests and tuning: a share of it */
    int hp;
    if (boss < 0 || boss >= BOSSES) {
        return 0;
    }
    players = players < 1 ? 1 : players > 4 ? 4 : players;
    hp = kBosses[boss].soloHp * kPct[players - 1] / 100;
    if (tune != NULL && atoi(tune) > 0) {
        hp = hp * atoi(tune) / 100;
    }
    return hp < 1 ? 1 : hp > 999 ? 999 : hp;
}

int portRaidParV2(void) {
    return V2_PAR;
}

int portRaidStarsV2(int turns, int par) {
    return turns <= par ? 3 : turns <= par + 6 ? 2 : 1;
}
