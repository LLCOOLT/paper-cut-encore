/* Tattle cards (core/include/port/party.h, core/include/port/cards_deck.h): what a card is worth, whose it is, and the
 * deck kept on this device (<user>/cards.txt). The duel itself is each game's own. */
#include "port/cards_deck.h"

#include "port/cards_journey.h"
#include "port/file_pc.h"
#include "port/file_write.h"
#include "port/pm64.h"
#include "port/pm64_enemy.h"
#include "port/settings.h"
#include "port/spm_foes.h"
#include "port/statesync.h"
#include "port/tr.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define MAX_CARDS PORT_CARDS_DECK

static int sDeck[MAX_CARDS], sDeckCount = -1;
static int sWins[PORT_DUEL_NPCS];
static int sRead;

static const char* const kOpponents[] = {"Westside rookie", "Westside regular", "Westside champion"};

const char* portCardsOpponent(int opponent) {
    if (opponent >= 0 && opponent < PORT_DUEL_NPCS && portCardsJourneyCurrent() >= 0) {
        return portCardsJourneyName(); /* (a card player of the journey: cards_journey_list_aurora.c) */
    }
    if (opponent >= 0 && opponent < PORT_DUEL_NPCS) {
        return kOpponents[opponent];
    }
    return "Second player";
}

/* --- the cards ---------------------------------------------------------------- */

/* Paper Mario 64's enemies as cards (PORT_CARDS_PM64 + i, with a linked ROM):
 * their host's numbers with PM64's HP and the table's attack and defence on
 * top; owned once met in battle (portPm64EnemySeen). Online only when every
 * player has the ROM (the hello's pm64: portPm64PartnersActive). */
int portCardsPm64(int unit) {
    const int i = unit - PORT_CARDS_PM64;
    if (i < 0 || i >= portPm64EnemyCount() || portPm64Linked() == PM64_NONE) {
        return -1;
    }
    if (portStateSyncOn() && !portPm64PartnersActive()) {
        return -1;
    }
    return i;
}

/* Super Paper Mario's enemies as cards (PORT_CARDS_SPM + i, with Super Paper Mario linked: core/include/port/
 * spm_foes.h): the Thousand-Year Door enemy they fight as, its numbers with Paper Cut's twist; owned once met in
 * battle (portSpmFoeSeen). Offline only: the other player may have no disc linked. */
static int spmCard(int unit) {
    const int i = portSpmFoeOfCard(unit);
    if (i < 0 || !portSpmFoesOn()) {
        return -1;
    }
    return i;
}

static const PortCardStats* rawStats(int unit) {
    static PortCardStats sPm64;
    const int i = portCardsPm64(unit);
    const Pm64EnemyInfo* e;
    const PortCardStats* host;
    if (portCardsJourneyIndex(unit) >= 0) {
        /* a card player's signature card: its host kind's numbers and its own bonus (cards_journey.h) */
        static PortCardStats sSig;
        short hp, atk, def;
        if ((host = portPartyStats(portCardsHost(unit))) == NULL) {
            return NULL;
        }
        portCardsJourneyBonus(unit, &hp, &atk, &def);
        sSig = *host;
        sSig.unit = (short)unit;
        sSig.hp = (short)(host->hp + hp);
        sSig.atk = (short)(host->atk + atk);
        sSig.def = (short)(host->def + def);
        return &sSig;
    }
    if (spmCard(unit) >= 0) {
        static PortCardStats sSpm;
        int atk, def;
        if ((host = portPartyStats(portSpmFoeHost(spmCard(unit)))) == NULL) {
            return NULL;
        }
        portSpmFoeTwist(spmCard(unit), &atk, &def);
        sSpm = *host;
        sSpm.unit = (short)unit;
        sSpm.atk = (short)(host->atk + atk);
        sSpm.def = (short)(host->def + def);
        return &sSpm;
    }
    if (i < 0) {
        return portPartyStats(unit);
    }
    e = portPm64EnemyInfo(i);
    if ((host = portPartyStats(e->host)) == NULL) {
        return NULL;
    }
    sPm64 = *host;
    sPm64.unit = (short)unit;
    sPm64.hp = (short)e->hp;
    sPm64.atk = (short)(host->atk + e->attack);
    sPm64.def = (short)(host->def + e->defense);
    return &sPm64;
}

static int cardListed(int unit) {
    const int i = portCardsPm64(unit);
    if (portCardsJourneyIndex(unit) >= 0) {
        return portPartyEnemyListed(portCardsHost(unit));
    }
    if (spmCard(unit) >= 0) {
        return portPartyStats(portSpmFoeHost(spmCard(unit))) != NULL;
    }
    return i >= 0 ? portPartyStats(portPm64EnemyInfo(i)->host) != NULL : portPartyEnemyListed(unit);
}

static int cardTattled(int unit) {
    const int i = portCardsPm64(unit);
    if (portCardsJourneyIndex(unit) >= 0) {
        return cardListed(unit) && portCardsJourneyOwned(unit); /* (won from its player) */
    }
    if (spmCard(unit) >= 0) {
        return cardListed(unit) && portSpmFoeSeen(spmCard(unit));
    }
    return i >= 0 ? cardListed(unit) && portPm64EnemySeen(i) : portPartyEnemyTattled(unit);
}

/* (a PM64 card's name is told from its TTYD cousin's: "Goomba (64)") */
const char* portCardsName(int unit) {
    static char sNames[64][48];
    const int i = portCardsPm64(unit);
    char n[40];
    if (portCardsJourneyIndex(unit) >= 0) {
        return portTrGame(portCardsJourneyCardName(unit));
    }
    if (spmCard(unit) >= 0) {
        /* (a cousin told from its TTYD self as Paper Mario 64's are: "Goomba (SPM)"; its own by its name) */
        static char sSpmNames[64][48];
        const int k = spmCard(unit) % 64;
        portSpmFoeName(spmCard(unit), n, (int)sizeof(n));
        snprintf(sSpmNames[k], sizeof(sSpmNames[k]), portSpmFoeCousin(spmCard(unit)) ? "%s (SPM)" : "%s", n);
        return sSpmNames[k];
    }
    if (i < 0 || i >= 64) {
        return i < 0 ? portPartyEnemyName(unit) : "";
    }
    portPm64EnemyName(i, n, (int)sizeof(n));
    {
        char drawn[48];
        portTextForGame(n, drawn, sizeof(drawn));
        snprintf(sNames[i], sizeof(sNames[i]), "%s (64)", drawn);
    }
    return sNames[i];
}

/* every card id there may be now: the kinds, then PM64's, then Super Paper Mario's */
int portCardIds(int* out) {
    int n = 0, i;
    for (i = 1; i < PORT_PARTY_UNITS; i++) {
        out[n++] = i;
    }
    for (i = 0; i < portPm64EnemyCount() && i < 64; i++) {
        if (portCardsPm64(PORT_CARDS_PM64 + i) >= 0) {
            out[n++] = PORT_CARDS_PM64 + i;
        }
    }
    for (i = 0; i < portSpmFoeCount() && i < 64; i++) {
        if (spmCard(PORT_CARDS_SPM + i) >= 0) {
            out[n++] = PORT_CARDS_SPM + i;
        }
    }
    for (i = 0; i < portCardsJourneyCards() && i < PORT_CARDS_JOURNEY_MAX; i++) {
        out[n++] = PORT_CARDS_JOURNEY + i; /* (the card players' signature cards: owned once won) */
    }
    return n;
}

/* a card the computer may be dealt: any listed one but the card players' signature cards */
int portCardsDealable(int unit) {
    return portCardsJourneyIndex(unit) < 0 && cardListed(unit);
}

static int power(const PortCardStats* s) {
    return s->hp + 3 * s->atk + 4 * s->def;
}

/* The most a card's numbers weigh (power): the top of the five-star band.
 * The strongest kinds (the bosses: the Shadow Queen's 150 HP, Bonetail's
 * 200; an Amazy Dayzee's 20 Attack) are brought down to it, so a five-star
 * card is one of a kind but no card wins every round: their HP first (to a
 * third of it at least), so they keep their Attack, then if need be their
 * Attack and Defense alike. Whole numbers only: an online duel plays out
 * the same. */
#define CARD_POWER_MAX 60

/* A card's numbers as it plays (and shows) them */
PortCardStats portCardStats(int unit) {
    const PortCardStats* raw = rawStats(unit);
    PortCardStats c = {0};
    if (raw == NULL) {
        return c;
    }
    c = *raw;
    if (power(&c) > CARD_POWER_MAX) {
        const int hits = 3 * c.atk + 4 * c.def;
        int hp = CARD_POWER_MAX - hits;
        hp = hp < CARD_POWER_MAX / 3 ? CARD_POWER_MAX / 3 : hp;
        c.hp = (short)(hp < c.hp ? hp : c.hp);
        if (c.hp + hits > CARD_POWER_MAX) {
            const int room = CARD_POWER_MAX - c.hp;
            c.atk = (short)(c.atk * room / hits);
            c.def = (short)(c.def * room / hits);
            c.atk = c.atk < 1 ? 1 : c.atk;
        }
    }
    return c;
}

int portCardPower(int unit) {
    const PortCardStats c = portCardStats(unit);
    return power(&c);
}

int portCardStars(int unit) {
    const PortCardStats* s;
    int p;
    if (!cardListed(unit)) {
        return 0;
    }
    s = rawStats(unit);
    if (s == NULL || s->hp <= 0) {
        return 0;
    }
    p = portCardPower(unit);
    return p < 10 ? 1 : p < 18 ? 2 : p < 30 ? 3 : p < 50 ? 4 : 5;
}

int portCardsOwned(int unit) {
    return portCardStars(unit) > 0 && cardTattled(unit);
}

static void path(char* out, size_t size) {
    snprintf(out, size, "%s/cards.txt", portSettingsUserPath());
}

static void save(void) {
    char p[1024];
    FILE* f;
    int i;
    path(p, sizeof(p));
    f = portFileWriteOpen(p, "w");
    if (f == NULL) {
        return;
    }
    fprintf(f, "deck");
    for (i = 0; i < sDeckCount; i++) {
        fprintf(f, " %d", sDeck[i]);
    }
    fprintf(f, "\nwins %d %d %d\n", sWins[0], sWins[1], sWins[2]);
    portFileWriteClose(f, p);
}

/* (again: it couldn't be read before; the duels won meanwhile are added, a deck chosen meanwhile stays) */
static void readSaved(void) {
    char p[1024], line[256];
    int again, own;
    FILE* f;
    if (sRead) {
        return;
    }
    sRead = 1;
    own = sDeckCount > 0;
    sDeckCount = own ? sDeckCount : 0;
    path(p, sizeof(p));
    again = portKeptHeld(p);
    f = portKeptOpen(p, "r", &sRead);
    if (f == NULL) {
        return;
    }
    while (fgets(line, sizeof(line), f) != NULL) {
        if (strncmp(line, "deck", 4) == 0 && !own) {
            const char* q = line + 4;
            int n, at;
            while (sDeckCount < MAX_CARDS && sscanf(q, "%d%n", &n, &at) == 1) {
                sDeck[sDeckCount++] = n;
                q += at;
            }
        } else if (strncmp(line, "wins", 4) == 0) {
            int won[3] = {0, 0, 0}, i;
            sscanf(line + 4, "%d %d %d", &won[0], &won[1], &won[2]);
            for (i = 0; i < 3; i++) {
                sWins[i] += won[i];
            }
        }
    }
    fclose(f);
    if (again) {
        save();
    }
}

int portCardsBuilt(int* units) {
    readSaved();
    memcpy(units, sDeck, sizeof(int) * (size_t)sDeckCount);
    return sDeckCount;
}

void portCardsSetDeck(const int* units, int n) {
    readSaved();
    sDeckCount = n < 0 ? 0 : n > MAX_CARDS ? MAX_CARDS : n;
    memcpy(sDeck, units, sizeof(int) * (size_t)sDeckCount);
    save();
}

void portCardsCountWin(int opponent) {
    readSaved();
    if (opponent >= 0 && opponent < PORT_DUEL_NPCS) {
        sWins[opponent]++;
        save();
    }
}

int portCardsWins(int opponent) {
    readSaved();
    return opponent >= 0 && opponent < PORT_DUEL_NPCS ? sWins[opponent] : 0;
}

/* a dealt deck's cards in share percent of PM64 cards (the order they're taken in: one in four, two, three or all
 * first); under 0, as they were shuffled */
static void mixPm64(int* cand, int n, int share) {
    int pm[PORT_CARD_IDS], other[PORT_CARD_IDS], np = 0, no = 0, ip = 0, io = 0, k;
    if (share < 0) {
        return;
    }
    for (k = 0; k < n; k++) {
        if (portCardsPm64(cand[k]) >= 0) {
            pm[np++] = cand[k];
        } else {
            other[no++] = cand[k];
        }
    }
    for (k = 0; k < n; k++) {
        /* a PM64 card while they're under their share of those taken so far */
        if (ip < np && (io >= no || ip * 100 < share * (k + 1))) {
            cand[k] = pm[ip++];
        } else {
            cand[k] = other[io++];
        }
    }
}

/* the strongest cards that fit, then the cheapest to fill it */
int portCardsAutoDeck(int* out, int (*can)(int unit), int stars, int maxStars, PortPartyRand* shuffle, int share) {
    int ids[PORT_CARD_IDS], cand[PORT_CARD_IDS], n = 0, i, j, count = 0, used = 0;
    const int all = portCardIds(ids);
    for (i = 0; i < all; i++) {
        if (can(ids[i]) && portCardStars(ids[i]) <= maxStars) {
            cand[n++] = ids[i];
        }
    }
    if (shuffle != NULL) {
        for (i = n - 1; i > 0; i--) {
            const int k = portPartyRandBelow(shuffle, i + 1);
            const int t = cand[i];
            cand[i] = cand[k];
            cand[k] = t;
        }
        mixPm64(cand, n, share);
    } else {
        for (i = 0; i < n; i++) {
            for (j = i + 1; j < n; j++) {
                if (portCardPower(cand[j]) > portCardPower(cand[i])) {
                    const int t = cand[i];
                    cand[i] = cand[j];
                    cand[j] = t;
                }
            }
        }
    }
    for (i = 0; i < n && count < MAX_CARDS; i++) {
        const int s = portCardStars(cand[i]);
        int dup = 0;
        for (j = 0; j < count; j++) {
            dup |= strcmp(portCardsName(out[j]), portCardsName(cand[i])) == 0;
        }
        /* room left for the rest at one star each */
        if (!dup && used + s + (MAX_CARDS - count - 1) <= stars) {
            out[count++] = cand[i];
            used += s;
        }
    }
    return count;
}

static int deckValid(const int* units, int n) {
    int i, stars = 0;
    if (n <= 0) {
        return 0;
    }
    for (i = 0; i < n; i++) {
        if (!portCardsOwned(units[i])) {
            return 0;
        }
        stars += portCardStars(units[i]);
    }
    return stars <= PORT_CARDS_STARS;
}

/* Tattle cards 2.0's decks: a cost curve (Star Power grows a star a turn, so a deck of five-star cards plays
 * nothing for four turns): for each slot's cost the strongest card of that cost (shuffle NULL) or a random one,
 * a cheaper one when there is none; no two of a name */
static int curveDeck(int* out, int (*can)(int unit), const int* costs, PortPartyRand* shuffle) {
    int ids[PORT_CARD_IDS], n = 0, i, k, count = 0;
    const int all = portCardIds(ids);
    for (i = 0; i < all; i++) {
        if (can(ids[i]) && portCardStars(ids[i]) > 0) {
            ids[n++] = ids[i];
        }
    }
    for (k = 0; k < MAX_CARDS && n > 0; k++) {
        int want, best = -1, seen = 0;
        for (want = costs[k]; want >= 1 && best < 0; want--) {
            for (i = 0; i < n; i++) {
                int j, dup = 0;
                if (portCardStars(ids[i]) != want) {
                    continue;
                }
                for (j = 0; j < count; j++) {
                    dup |= strcmp(portCardsName(out[j]), portCardsName(ids[i])) == 0;
                }
                if (dup) {
                    continue;
                }
                seen++;
                if (shuffle != NULL ? portPartyRandBelow(shuffle, seen) == 0
                                    : best < 0 || portCardPower(ids[i]) > portCardPower(best)) {
                    best = ids[i];
                }
            }
        }
        if (best >= 0) {
            out[count++] = best;
        }
    }
    return count;
}

/* the player's deck on the stage: the one built when it is valid, else a curve of the file's strongest */
int portCardsStageDeck(int* out) {
    static const int kCurve[MAX_CARDS] = {1, 1, 2, 2, 3, 3, 4, 4};
    const char* force = getenv("TTYD_CARDS_DECK");
    if (force != NULL && force[0] != '\0') {
        /* (tests: the player's deck by card ids, "513,514,..." (PM64's from 512 with a linked ROM); the ones with
           no numbers here dropped, never the file's deck) */
        int n = 0;
        char* end;
        while (*force != '\0' && n < MAX_CARDS) {
            const long id = strtol(force, &end, 0);
            if (end == force) {
                break;
            }
            if (id > 0 && rawStats((int)id) != NULL) {
                out[n++] = (int)id;
            }
            force = *end == ',' ? end + 1 : end;
        }
        printf("[cards2] TTYD_CARDS_DECK: %d cards\n", n);
        fflush(stdout);
        if (n > 0) {
            return n;
        }
    }
    readSaved();
    if (deckValid(sDeck, sDeckCount)) {
        memcpy(out, sDeck, sizeof(int) * (size_t)sDeckCount);
        return sDeckCount;
    }
    return curveDeck(out, portCardsOwned, kCurve, NULL);
}

/* a Westside card player's deck on the stage: dealt on a curve from the whole Tattle Log, dearer each */
int portCardsDealt(int opponent, int* out, unsigned long long seed) {
    static const int kCurves[PORT_DUEL_NPCS][MAX_CARDS] = {
        {1, 1, 1, 1, 2, 2, 2, 2}, {1, 1, 2, 2, 3, 3, 4, 4}, {1, 2, 2, 3, 3, 4, 5, 5}};
    PortPartyRand deal;
    if (opponent < 0 || opponent >= PORT_DUEL_NPCS) {
        return 0;
    }
    if (portCardsJourneyCurrent() >= 0) {
        return portCardsJourneyDeal(out, seed); /* (a card player of the journey: their own deck) */
    }
    deal.s = seed ^ 0xC0FFEEull * (unsigned long long)(opponent + 1);
    return curveDeck(out, portCardsDealable, kCurves[opponent], &deal);
}

int portCardsDeck(int* units) {
    const int* deck = sDeck;
    int count;
    readSaved();
    count = sDeckCount;
    if (deckValid(deck, count)) {
        memcpy(units, deck, sizeof(int) * (size_t)count);
        return count;
    }
    return portCardsAutoDeck(units, portCardsOwned, PORT_CARDS_STARS, 5, NULL, -1);
}
