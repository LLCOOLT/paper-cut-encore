#ifndef PORT_PAPER_TOWER_PLAN_H
#define PORT_PAPER_TOWER_PLAN_H

/* The Paper Tower's plan and its records (core/include/port/postgame.h): which room each of a seed's 30 floors is, what
 * stands on it, its par, and the bests by seed. The climb itself is each game's own (the GameCube game's:
 * port/src/aurora/paper_tower_aurora.c). */

#include "port/postgame.h"

#ifdef __cplusplus
extern "C" {
#endif

enum { PORT_TOWER_BOTH_WAYS, PORT_TOWER_WEST_TO_EAST, PORT_TOWER_EAST_TO_WEST };
typedef struct PortTowerRoom {
    const char* map;
    int way;
} PortTowerRoom;
#define PORT_TOWER_ROOMS 24
extern const PortTowerRoom gPortTowerRooms[PORT_TOWER_ROOMS];

#define PORT_TOWER_GATES 4

typedef struct PortTowerGate {
    int kind;      /* PORT_TOWER_PAPER, _TUBE, _WIND (and the playbill's _HAMMER ... _CURTAIN) */
    float at;      /* where on the way across, 0-1 */
    int jump;      /* a tall flat with no level run-up for its springboard: the Spring Jump's (settleGates) */
} PortTowerGate;

typedef struct PortTowerFloor {
    int room;      /* gPortTowerRooms index; -1 a battle */
    int reverse;   /* in by the east way, out by the west */
    int challenge; /* PORT_TOWER_* (MIXED: more than one kind) */
    int gateCount;
    PortTowerGate gates[PORT_TOWER_GATES];
    int battle;    /* a battle floor's btlsetup_jon_tbl entry */
    /* the playbill's (sV2) */
    int act, scene;   /* 1-6, 1-5 */
    int teach;        /* the act's overture: the title card's hint */
    int heart;        /* a Heart Block at the way in */
    int coins;        /* coins along the way */
    int starBlock;    /* a hidden block with a Star Piece (the encore's) */
    int stand;        /* a springboard before each tall flat */
    int switchSide;   /* the curtain's switch: off the way to this side (1 or -1) */
    int cue;          /* a battle's bonus cue (PORT_TOWER_CUE_*) */
    int set;          /* a set piece: kSets index + 1 (its room instead of kRooms'), 0 none */
} PortTowerFloor;

/* the climb's floors, 1-30, once planned */
extern PortTowerFloor gPortTowerPlan[PORT_TOWER_FLOORS + 1];
/* the first tower's plan for the seed */
void portTowerPlan(unsigned seed);
/* the playbill's (six acts of five scenes); springJump: Mario can do the Spring Jump, so the rehearsal has no springboard */
void portTowerPlan2(unsigned seed, int springJump);
/* floor f's gates in this order, evenly along the way */
void portTowerFloorGates(PortTowerFloor* f, const int* kinds, int n, int springJump);
/* a planned floor's par (ms; 0 a battle), and the stamp a time earns: 0 none, 1 bronze, 2 silver, 3 gold */
unsigned portTowerPar(int floor);
int portTowerStampOf(int floor, unsigned long long ms);

/* the highest floor and the best time to the top (<user>/paper_tower.txt), read by the first portTowerReadBest */
extern int gPortTowerBestFloor;
extern unsigned long long gPortTowerBestMs;
void portTowerReadBest(void);
void portTowerWriteBest(void);

/* The playbill's bests, by seed (<user>/paper_tower2.txt): the act reached (a start from it), the best whole
 * climb (ms, falls) and each floor's best time (the splits' deltas, sum-of-best style). The newest seeds kept. */
typedef struct PortTowerSeedBest {
    unsigned seed;
    int act;                                   /* the highest act reached */
    unsigned long long total;                  /* the best whole climb from Act I (0 none) */
    int falls;                                 /* its falls */
    unsigned long long seg[PORT_TOWER_FLOORS + 1];
} PortTowerSeedBest;
/* the seed's, made when make and there is none; NULL without */
PortTowerSeedBest* portTowerSeedBest(unsigned seed, int make);
void portTowerReadSeeds(void);
/* what was given before could be read (0: another program has the file, so nothing is given until it lets go) */
int portTowerSeedsKnown(void);
void portTowerWriteSeeds(void);
/* the rewards given once (bits 0-5 each act's Star Piece, 8-13 each act's cue's, 16 the Shine Sprite), whatever
   the seed: a new seed is a new climb to time, not a new store of power */
extern unsigned gPortTowerGiven;

#ifdef __cplusplus
}
#endif

#endif
