/* The Paper Tower's plan and its records (core/include/port/paper_tower_plan.h). */
#include "port/paper_tower_plan.h"
#include "port/date_seed.h"
#include "port/file_pc.h"
#include "port/file_write.h"
#include "port/record_file.h"
#include "port/settings.h"

#include <stdio.h>
#include <string.h>

/* Corridor rooms: a way in the west and one in the east ("w_bero",
 * "e_bero"), the room's own, each walked across both ways with only its
 * ground (TTYD_TOWER_TEST and the input scripts' walk_to). Some cross one
 * way only: a gate the story opens stands at one end (Mario walks in
 * through it but can't walk out), or a drop. Left out: rooms whose way
 * across needs the story's objects or scripts (hei_06, gon_06, gon_07,
 * gon_09, dou_01, las_02, gra_03), and the Excess Express's cars (rsh_02,
 * rsh_04: the train's room scripts must run, else the game crashes). */
const PortTowerRoom gPortTowerRooms[PORT_TOWER_ROOMS] = {
    {"hei_02", PORT_TOWER_BOTH_WAYS},    {"hei_03", PORT_TOWER_EAST_TO_WEST}, {"hei_04", PORT_TOWER_BOTH_WAYS},    {"hei_05", PORT_TOWER_EAST_TO_WEST},
    {"nok_00", PORT_TOWER_BOTH_WAYS},    {"gon_03", PORT_TOWER_BOTH_WAYS},    {"win_00", PORT_TOWER_BOTH_WAYS},    {"win_04", PORT_TOWER_BOTH_WAYS},
    {"mri_08", PORT_TOWER_EAST_TO_WEST}, {"mri_11", PORT_TOWER_WEST_TO_EAST}, {"usu_01", PORT_TOWER_EAST_TO_WEST}, {"muj_03", PORT_TOWER_EAST_TO_WEST},
    {"muj_05", PORT_TOWER_EAST_TO_WEST}, {"dou_00", PORT_TOWER_BOTH_WAYS},    {"bom_03", PORT_TOWER_BOTH_WAYS},    {"moo_00", PORT_TOWER_BOTH_WAYS},
    {"moo_01", PORT_TOWER_BOTH_WAYS},    {"moo_05", PORT_TOWER_BOTH_WAYS},    {"aji_00", PORT_TOWER_BOTH_WAYS},    {"aji_16", PORT_TOWER_BOTH_WAYS},
    {"las_00", PORT_TOWER_BOTH_WAYS},    {"las_01", PORT_TOWER_BOTH_WAYS},    {"las_04", PORT_TOWER_BOTH_WAYS},    {"gra_00", PORT_TOWER_BOTH_WAYS},
};

/* --- the plan ---------------------------------------------------------------- */

PortTowerFloor gPortTowerPlan[PORT_TOWER_FLOORS + 1];

void portTowerPlan(unsigned seed) {
    PortSeedRand r;
    int order[PORT_TOWER_ROOMS], i, k = 0;
    portSeedRandInit(&r, seed);
    for (i = 0; i < PORT_TOWER_ROOMS; i++) {
        order[i] = i;
    }
    for (i = PORT_TOWER_ROOMS - 1; i > 0; i--) {
        const int j = (int)portSeedRandNext(&r, (unsigned)(i + 1));
        const int t = order[i];
        order[i] = order[j];
        order[j] = t;
    }
    memset(gPortTowerPlan, 0, sizeof(gPortTowerPlan));
    for (i = 1; i <= PORT_TOWER_FLOORS; i++) {
        PortTowerFloor* f = &gPortTowerPlan[i];
        if (i % 5 == 0) {
            /* the Pit's sets of five (BTLNO_JON_x1..x5 at 1 + 5x): a deeper set each
             * time, from the Pit's 20s (Spiky Gloombas, Bandits, Lakitus, Bob-ombs,
             * Boos) up to its 80s at the top (Arantulas, Dark Bristles, Piranha
             * Plants, Spunias): tough but fair for a climb without the Pit's
             * rests. The 90s (five Elite Wizzerds, five Amazy Dayzees) are the
             * Pit's own last test, not the tower's. */
            static const int kSet[6] = {2, 3, 4, 6, 7, 8};
            f->room = -1;
            f->challenge = PORT_TOWER_BATTLE;
            f->battle = 1 + 5 * kSet[i / 5 - 1] + (int)portSeedRandNext(&r, 5);
            continue;
        }
        f->room = order[k++ % PORT_TOWER_ROOMS];
        f->reverse = (int)portSeedRandNext(&r, 2);
        if (gPortTowerRooms[f->room].way != PORT_TOWER_BOTH_WAYS) {
            f->reverse = gPortTowerRooms[f->room].way == PORT_TOWER_EAST_TO_WEST;
        }
        /* the first floors one gate, then two, then three; the kinds mixed from the tenth */
        f->gateCount = i < 5 ? 1 : i < 15 ? 2 : 3;
        {
            const int base = PORT_TOWER_PAPER + (int)portSeedRandNext(&r, 3);
            int g, mixed = 0;
            for (g = 0; g < f->gateCount; g++) {
                f->gates[g].kind = i < 10 ? base : PORT_TOWER_PAPER + (int)portSeedRandNext(&r, 3);
                f->gates[g].at = (float)(g + 1) / (float)(f->gateCount + 1);
                mixed |= f->gates[g].kind != f->gates[0].kind;
            }
            f->challenge = mixed ? PORT_TOWER_MIXED : f->gates[0].kind;
        }
    }
}

/* The playbill: six acts of five scenes, each act one mechanic taught
 * (its overture, with a Heart Block from Act II and the hint on the title card), tested (twice, tighter),
 * twisted (with another act's), turned into a puzzle (a curtain only the scene's blue switch lifts, and a
 * hidden Star-block) and closed by a battle with a bonus cue. Act VI remixes them all. */
static const int kActStar[5] = {PORT_TOWER_PAPER, PORT_TOWER_TUBE, PORT_TOWER_HAMMER, PORT_TOWER_SPRING,
                                PORT_TOWER_SPOT};
static const int kActTwist[5] = {PORT_TOWER_WIND, PORT_TOWER_TRAP, PORT_TOWER_TUBE, PORT_TOWER_TRAP,
                                 PORT_TOWER_PAPER};

void portTowerFloorGates(PortTowerFloor* f, const int* kinds, int n, int springJump) {
    int g, mixed = 0;
    f->gateCount = n;
    for (g = 0; g < n; g++) {
        f->gates[g].kind = kinds[g];
        f->gates[g].at = (float)(g + 1) / (float)(n + 1);
        mixed |= kinds[g] != kinds[0];
        /* (the rehearsal: the Spring Jump, for a Mario with the Ultra Boots; without them a springboard there too,
           or the floor can't be crossed: mm_tower stuck on floor 17 with a file before chapter 6) */
        f->stand |= kinds[g] == PORT_TOWER_SPRING && (f->scene != 2 || !springJump);
    }
    f->challenge = n == 0 ? PORT_TOWER_WALK : mixed ? PORT_TOWER_MIXED : kinds[0];
}

void portTowerPlan2(unsigned seed, int springJump) {
    static const int kPool[7] = {PORT_TOWER_PAPER, PORT_TOWER_TUBE,  PORT_TOWER_WIND, PORT_TOWER_HAMMER,
                                 PORT_TOWER_SPRING, PORT_TOWER_TRAP, PORT_TOWER_SPOT};
    static const int kSet[6] = {2, 3, 4, 6, 7, 8};
    PortSeedRand r;
    int order[PORT_TOWER_ROOMS], i, k = 0;
    portSeedRandInit(&r, seed ^ 0x9A9E2u);
    for (i = 0; i < PORT_TOWER_ROOMS; i++) {
        order[i] = i;
    }
    for (i = PORT_TOWER_ROOMS - 1; i > 0; i--) {
        const int j = (int)portSeedRandNext(&r, (unsigned)(i + 1));
        const int t = order[i];
        order[i] = order[j];
        order[j] = t;
    }
    memset(gPortTowerPlan, 0, sizeof(gPortTowerPlan));
    for (i = 1; i <= PORT_TOWER_FLOORS; i++) {
        PortTowerFloor* f = &gPortTowerPlan[i];
        const int a = (i - 1) / 5; /* 0-5 */
        int kinds[PORT_TOWER_GATES], n = 0;
        f->act = a + 1;
        f->scene = (i - 1) % 5 + 1;
        if (f->scene == 5) {
            f->room = -1;
            f->challenge = PORT_TOWER_BATTLE;
            f->battle = 1 + 5 * kSet[a] + (int)portSeedRandNext(&r, 5);
            f->cue = PORT_TOWER_CUE_NO_ITEMS + (int)portSeedRandNext(&r, 2);
            continue;
        }
        f->room = order[k++ % PORT_TOWER_ROOMS];
        f->reverse = (int)portSeedRandNext(&r, 2);
        if (gPortTowerRooms[f->room].way != PORT_TOWER_BOTH_WAYS) {
            f->reverse = gPortTowerRooms[f->room].way == PORT_TOWER_EAST_TO_WEST;
        }
        f->heart = f->scene == 1 && a > 0;
        f->teach = f->scene == 1 && a < 5;
        if (a < 5) {
            const int star = kActStar[a], twist = kActTwist[a];
            switch (f->scene) {
                case 1:
                    kinds[n++] = star;
                    f->coins = 3;
                    break;
                case 2:
                    kinds[n++] = star;
                    kinds[n++] = star;
                    if (a >= 2) {
                        kinds[n++] = star; /* (from Act III, three: the acts' baseline rises) */
                    }
                    f->coins = 5;
                    break;
                case 3:
                    if (portSeedRandNext(&r, 2)) {
                        kinds[n++] = twist;
                        kinds[n++] = star;
                    } else {
                        kinds[n++] = star;
                        kinds[n++] = twist;
                    }
                    if (a >= 3) {
                        kinds[n++] = star;
                    }
                    f->coins = 5;
                    break;
                default:
                    kinds[n++] = star;
                    kinds[n++] = PORT_TOWER_CURTAIN;
                    f->coins = 6;
                    f->starBlock = 1;
                    break;
            }
        } else {
            /* the finale: different obstacles from every act, more each scene, the curtain last */
            int pool[7], m = 7, want = f->scene == 1 ? 2 : 3, g;
            memcpy(pool, kPool, sizeof(pool));
            for (g = 0; g < want; g++) {
                const int j = (int)portSeedRandNext(&r, (unsigned)m);
                kinds[n++] = pool[j];
                pool[j] = pool[--m];
            }
            if (f->scene == 4) {
                kinds[n++] = PORT_TOWER_CURTAIN;
                f->starBlock = 1;
            }
            f->coins = 6;
        }
        f->switchSide = portSeedRandNext(&r, 2) ? 1 : -1;
        portTowerFloorGates(f, kinds, n, springJump);
        if (a == 5) {
            f->stand = 1; /* (the finale's tall flats: a springboard each, the Spring Jump still works) */
        }
    }
}

/* --- the bests --------------------------------------------------------------- */

int gPortTowerBestFloor;
unsigned long long gPortTowerBestMs;
static int sBestRead;

static void bestPath(char* out, size_t size) {
    snprintf(out, size, "%s/paper_tower.txt", portSettingsUserPath());
}

/* (again: it couldn't be read before, and what was reached meanwhile stands beside it: the better of the two) */
void portTowerReadBest(void) {
    char p[1024];
    unsigned long long ms;
    int floor, again;
    FILE* f;
    if (sBestRead) {
        return;
    }
    sBestRead = 1;
    bestPath(p, sizeof(p));
    again = portKeptHeld(p);
    f = portKeptOpen(p, "r", &sBestRead);
    if (f != NULL) {
        if (fscanf(f, "floor %d ms %llu", &floor, &ms) == 2) {
            gPortTowerBestFloor = floor > gPortTowerBestFloor ? floor : gPortTowerBestFloor;
            gPortTowerBestMs = gPortTowerBestMs == 0 || (ms != 0 && ms < gPortTowerBestMs) ? ms : gPortTowerBestMs;
        }
        fclose(f);
        if (again) {
            portTowerWriteBest();
        }
    }
}

/* (a replay's or a race's climb changes none of them, but one owed from before is written during it all the same) */
void portTowerWriteBest(void) {
    char p[1024];
    FILE* f;
    bestPath(p, sizeof(p));
    f = portFileWriteOpen(p, "w");
    if (f != NULL) {
        fprintf(f, "floor %d ms %llu\n", gPortTowerBestFloor, gPortTowerBestMs);
    }
    if (f == NULL || !portFileWriteClose(f, p)) {
        portRecordOwedDevice(portTowerWriteBest);
    }
}

#define SEEDS_KEPT 24
static PortTowerSeedBest sSeeds[SEEDS_KEPT];
static int sSeedCount, sSeedsRead;
unsigned gPortTowerGiven;

static void seedsPath(char* out, size_t size) {
    snprintf(out, size, "%s/paper_tower2.txt", portSettingsUserPath());
}

PortTowerSeedBest* portTowerSeedBest(unsigned seed, int make) {
    int i;
    for (i = 0; i < sSeedCount; i++) {
        if (sSeeds[i].seed == seed) {
            return &sSeeds[i];
        }
    }
    if (!make) {
        return NULL;
    }
    if (sSeedCount == SEEDS_KEPT) {
        memmove(&sSeeds[0], &sSeeds[1], sizeof(PortTowerSeedBest) * (SEEDS_KEPT - 1)); /* (the oldest goes) */
        sSeedCount--;
    }
    memset(&sSeeds[sSeedCount], 0, sizeof(PortTowerSeedBest));
    sSeeds[sSeedCount].seed = seed;
    return &sSeeds[sSeedCount++];
}

/* (again: as portTowerReadBest) */
void portTowerReadSeeds(void) {
    char p[1024], line[256];
    int again;
    FILE* f;
    if (sSeedsRead) {
        return;
    }
    sSeedsRead = 1;
    seedsPath(p, sizeof(p));
    again = portKeptHeld(p);
    f = portKeptOpen(p, "r", &sSeedsRead);
    if (f == NULL) {
        return;
    }
    while (fgets(line, sizeof(line), f) != NULL) {
        unsigned seed;
        int act, falls, floor;
        unsigned long long ms;
        if (sscanf(line, "given %u", &seed) == 1) {
            gPortTowerGiven |= seed;
        } else if (sscanf(line, "seed %u act %d total %llu falls %d", &seed, &act, &ms, &falls) == 4) {
            PortTowerSeedBest* b = portTowerSeedBest(seed, 1);
            act = act < 1 ? 1 : act > PORT_TOWER_ACTS ? PORT_TOWER_ACTS : act;
            b->act = act > b->act ? act : b->act;
            if (b->total == 0 || (ms != 0 && ms < b->total)) {
                b->total = ms;
                b->falls = falls;
            }
        } else if (sscanf(line, "seg %u %d %llu", &seed, &floor, &ms) == 3 && floor >= 1 &&
                   floor <= PORT_TOWER_FLOORS) {
            PortTowerSeedBest* b = portTowerSeedBest(seed, 0);
            if (b != NULL && (b->seg[floor] == 0 || (ms != 0 && ms < b->seg[floor]))) {
                b->seg[floor] = ms;
            }
        }
    }
    fclose(f);
    if (again) {
        portTowerWriteSeeds();
    }
}

int portTowerSeedsKnown(void) {
    portTowerReadSeeds();
    return sSeedsRead;
}

void portTowerWriteSeeds(void) {
    char p[1024];
    FILE* f;
    int i, k;
    seedsPath(p, sizeof(p));
    f = portFileWriteOpen(p, "w");
    if (f == NULL) {
        portRecordOwedDevice(portTowerWriteSeeds);
        return;
    }
    fprintf(f, "given %u\n", gPortTowerGiven);
    for (i = 0; i < sSeedCount; i++) {
        const PortTowerSeedBest* b = &sSeeds[i];
        fprintf(f, "seed %u act %d total %llu falls %d\n", b->seed, b->act, b->total, b->falls);
        for (k = 1; k <= PORT_TOWER_FLOORS; k++) {
            if (b->seg[k] > 0) {
                fprintf(f, "seg %u %d %llu\n", b->seed, k, b->seg[k]);
            }
        }
    }
    if (!portFileWriteClose(f, p)) {
        portRecordOwedDevice(portTowerWriteSeeds);
    }
}

/* a floor's par (ms): a walk across and a few seconds an obstacle */
unsigned portTowerPar(int floor) {
    const PortTowerFloor* f = &gPortTowerPlan[floor];
    unsigned ms = 9000;
    int g;
    if (f->room < 0) {
        return 0;
    }
    for (g = 0; g < f->gateCount; g++) {
        const int k = f->gates[g].kind;
        /* (the set pieces: the walk to the panel, taking off or setting sail and the crossing; a wave row's wait
           for its gap) */
        ms += k == PORT_TOWER_TUBE      ? 7000
              : k == PORT_TOWER_CURTAIN ? 8000
              : k == PORT_TOWER_SPRING  ? 6000
              : k == PORT_TOWER_PLANE   ? 9000
              : k == PORT_TOWER_BOAT    ? 14000
              : k == PORT_TOWER_WAVES   ? 3000
                                        : 4000;
    }
    return ms;
}

int portTowerStampOf(int floor, unsigned long long ms) {
    const unsigned par = portTowerPar(floor);
    if (par == 0 || ms == 0) {
        return 0;
    }
    return ms <= par ? 3 : ms * 2 <= (unsigned long long)par * 3 ? 2 : 1;
}

/* --- the obstacles' names ---------------------------------------------------- */

const char* portTowerKindName(int kind) {
    switch (kind) {
        case PORT_TOWER_PAPER:
            return "Paper flats";
        case PORT_TOWER_TUBE:
            return "Low flats";
        case PORT_TOWER_WIND:
            return "Wind machines";
        case PORT_TOWER_HAMMER:
            return "Painted banners";
        case PORT_TOWER_SPRING:
            return "Tall flats";
        case PORT_TOWER_TRAP:
            return "Trapdoors";
        case PORT_TOWER_SPOT:
            return "Spotlights";
        case PORT_TOWER_CURTAIN:
            return "The curtain";
        case PORT_TOWER_PLANE:
            return "The paper plane";
        case PORT_TOWER_BOAT:
            return "The paper boat";
        case PORT_TOWER_WAVES:
            return "Wave flats";
        case PORT_TOWER_BATTLE:
            return "Curtain call";
        default:
            return "";
    }
}

const char* portTowerKindHint(int kind) {
    switch (kind) {
        case PORT_TOWER_PAPER:
            return "Hold {R} to turn side-on and slip between the slats.";
        case PORT_TOWER_TUBE:
            return "Hold {R} and spin the stick to roll up, then roll under.";
        case PORT_TOWER_WIND:
            return "Turn side-on with {R} and the wind can't push you.";
        case PORT_TOWER_HAMMER:
            return "Tear the banner down with the hammer ({B}).";
        case PORT_TOWER_SPRING:
            return "Jump on the springboard, or hold {A} and spin the stick for a Spring Jump.";
        case PORT_TOWER_TRAP:
            return "Jump over the trapdoor, or it drops you back to the last mark.";
        case PORT_TOWER_SPOT:
            return "Cross between the sweeps, or hide with Vivian.";
        case PORT_TOWER_CURTAIN:
            return "Find the blue switch to raise the curtain.";
        case PORT_TOWER_PLANE:
            return "Stand on the glowing panel and press {Y} to fly. Wait for the spotlight to sweep past first.";
        case PORT_TOWER_BOAT:
            return "Stand on the dock panel and press {Y} to sail. At the far dock, press {Y} again.";
        case PORT_TOWER_WAVES:
            return "Steer the boat through the gap between the gold posts.";
        default:
            return "";
    }
}
