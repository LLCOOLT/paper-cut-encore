#ifndef PORT_PUZZLE_LIST_H
#define PORT_PUZZLE_LIST_H

/* The battle puzzles' list and state (core/src/aurora/puzzle_list_aurora.c) for the game's side, which plays and judges
 * them: Paper Cut's port/src/aurora/puzzles_aurora.c, another game's own. */
#include "port/battle_maker.h"
#include "port/battlex.h"

#ifdef __cplusplus
extern "C" {
#endif

/* The areas: the puzzle map, the map whose files it reads */
typedef struct PortPuzzleArea {
    const char* map;
    const char* files;
} PortPuzzleArea;

enum { A_TIK, A_HEI, A_GON, A_GOR, A_JIN, A_MRI, A_DOU, A_MUJ, A_EKI, A_RSH, A_BOM, A_MOO, A_AJI, A_GRA, A_PIK, A_LAS, A_COUNT };

typedef struct PortPuzzleTier {
    short level, hp, fp;
    signed char jump, hammer, rank;
    unsigned short starPowers;
    short sp;
} PortPuzzleTier;

typedef struct PortPuzzleMaster {
    signed char maxTurns;
    unsigned char flags;     /* added */
    short hp, fp;   /* Mario's */
    short sp;       /* -1: none */
    short goalArg;
    signed char superguards;
    signed char partnerHp; /* the partner's HP (0: full) */
} PortPuzzleMaster;

#define PZ_BADGES 6
#define PZ_ITEMS 6

typedef struct PortPuzzle {
    PortPuzzleInfo info;
    signed char area;
    signed char battle; /* the area battle table's entry */
    signed char tier;
    signed char partner; /* PartyId; 0 Mario alone */
    short badges[PZ_BADGES];
    short items[PZ_ITEMS];
    /* v2 (0: as the tier has it) */
    signed char wave2, wave3; /* more battles after the first, back to back: the entry + 1 (0: none) */
    short hp, fp;      /* Mario's HP and FP */
    short sp;          /* Star Power (hundredths of a bar; -1: none) */
    signed char partnerHp;    /* the partner's HP (0: full) */
    unsigned char starPowers;   /* the Star Powers known (0: the tier's) */
    PortPuzzleMaster master;
} PortPuzzle;

#define PORT_PZ_COUNT 88
#define PORT_PZ_TIERS 6
#define PZ_MAX 128
/* The battle maker's battle (port/battle_maker.h): played as one more puzzle, in the last slot, never kept in
   puzzles.txt, the Playbill or the results hook */
#define PZ_MADE (PZ_MAX - 1)

extern const PortPuzzleArea gPortPzAreas[A_COUNT];
extern const PortPuzzleTier gPortPzTiers[PORT_PZ_TIERS];
extern const PortPuzzle gPortPzPuzzles[PORT_PZ_COUNT];
const PortPuzzle* portPuzzleAt(int i); /* PZ_MADE: the made battle */
extern PortPuzzle gPortPzMade;
extern int gPortPzMadeOn;
extern char gPortPzMadeName[PORT_MADE_NAME];

/* the info with par and waves filled, once portPuzzleMakeInfo ran */
extern PortPuzzleInfo gPortPzInfo[PZ_MAX];
void portPuzzleMakeInfo(void);
/* another game's side: what differs there in a puzzle's goal and hints, told once each as the info is made (NULL: nothing) */
extern void (*gPortPzTune)(PortPuzzleInfo* info, int puzzle);
/* Mario's HP, FP and Star Power at the start (the Master's when master) */
void portPuzzleSetupNumbers(const PortPuzzle* z, int master, int* hp, int* fp, int* sp);

/* the one being played (-1 none), today's, its turn, its Master variant; the wave fought (0 the first), the turns before
   it; the goal's records so far: the game's side sets them */
extern int gPortPzActive, gPortPzDaily, gPortPzTurn, gPortPzMaster;
extern int gPortPzWave, gPortPzTurnBase, gPortPzSpGained, gPortPzSuperguards;
/* its goal (the Master's when it's that), NULL none */
const PortPuzzleInfo* portPuzzleActiveInfo(void);

/* fewest turns solved in (0: never), the Master's; a solved one kept when it is better, with the file written */
extern int gPortPzBest[PZ_MAX], gPortPzMasterBest[PZ_MAX];
void portPuzzleKeepBest(int i, int master, int turns);

/* asked for from the page's thread (__atomic), taken by the game's side in its frame: a puzzle to start (-1 none), as
   today's, as the Master; to give up */
extern int gPortPzStartAsk, gPortPzStartDaily, gPortPzStartMaster, gPortPzStopAsk;
int portPuzzleStartAsk(int i, int daily, int master, const char** why);
/* the game's side, once the puzzle being played (gPortPzActive) is over and before it forgets it: the best kept, the
   Playbill and the results screen (core/src/aurora/puzzle_results_aurora.c); backTo: the map it goes back to, logged */
void portPuzzleFinished(int solved, int turns, int gaveUp, const char* backTo);
/* the game's side: why none can be started now (English), NULL when one can */
const char* portPuzzleStartRefusal(void);

#ifdef __cplusplus
}
#endif

#endif
