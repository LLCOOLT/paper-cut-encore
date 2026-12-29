/* What team_host.c, the engine of the Bros. Attacks and the duo moves, asks of this game (features/duo_moves/duo_moves.cpp), and what this
 * game asks of it. */
#ifndef GC_SCRIPTS_TEAM_HOST_H
#define GC_SCRIPTS_TEAM_HOST_H
#include "gc.h"
#ifdef __cplusplus
extern "C" {
#endif
/* the partners' moves have a job each: Labs > "Duo moves with a job each" (duo_moves.cpp) */
int teamHostHasJobs(void);

/* The Bros. Attacks come first, in the order of port/bros_moves.h, then the partners' moves. */
#define TEAM_BROS 7
#define TEAM_DUOS 14
#define TEAM_MOVES (TEAM_BROS + TEAM_DUOS)

/* ---- answered by this game */

/* The weapon of that name in this game's table. False: there is none. */
int gcHostGetWeapon(const char* name, GcWeapon* out);
/* The two of the move `move` as unit `actor` begins it: the first slot is Mario's, the second his brother's or partner's. False: it can't be. */
int teamHostGetPair(int move, int actor, int pair[2]);
/* The move is on: `isOne`: one player has both buttons. It is over: the other's move of this turn is spent. */
void teamHostBegin(int move, int actor, int other, int* isOne);
void teamHostFinish(int move, int actor, int other, int isAllGood);
/* The slot's button: whether it went down since the last question, and whether it is held (or the stick, for a charge). */
int teamHostTakePress(int slot);
int teamHostIsHeld(int slot);
/* 0, 1: twice the time, 2: the presses play themselves. */
int teamHostGetAssist(void);
int teamHostIsFast(void);
/* 0 to 3: how much wider "By command type" has the times of team attacks. */
int teamHostGetTeamLevel(void);
/* The slot's press was judged: at frame `press` of the `window` ones that counted (-99: none came), or, not timed, only how it went. */
void teamHostJudged(int slot, int isTimed, int window, int press, int result);
/* In a battle that several games play together each half is judged in the game of its own player, and the result of the leader's game
 * counts in all of them (features/online/battle.cpp). 0: this isn't one; 1: it is, and the slot's player is here; 2: he is elsewhere. */
int teamHostWhose(int slot);
/* This game's own part of the beat `key` of the move: how it went, and for a mash how many presses. */
void teamHostTellBeat(int key, int result, int presses);
/* 1: the beat's result is known. A mash (`slot` -1) is of both players' presses together: from `good` and `perfect` ones on. */
int teamHostTakeBeat(int key, int slot, int good, int perfect, int* result);
/* What the unit wears: how many frames the times grow by, and what its jumps and hammers gain. */
int teamHostGetSimplifier(int unit);
int teamHostGetJumpman(int unit);
int teamHostGetHammerman(int unit);
int teamHostGetBoots(void);
int teamHostGetHammer(void);
int teamHostGetRank(int unit);
int teamHostCanAct(int unit);
void teamHostPose(int unit, const char* name, int type);
void teamHostAlpha(int unit, int alpha);
void teamHostFreeze(int unit, int part, int isOn);
/* The hit would hurt the one who makes it. */
int teamHostWouldCounter(int attacker, int target, int part, const void* weapon);
/* The crowd sees a Stylish move of the unit; `rate`: how many times the Star Power. `isShown`: with the word over him. */
void teamHostStylish(int unit, int rate, int isShown);
/* "Nice" (0) to "Excellent" (6) at the place, or, when `slot` isn't below 0, at the top of the picture: 0 its middle, 1 right, 2 left. */
void teamHostRating(int level, float x, float y, float z, int slot);
int teamHostIsInView(float x, float y, float z);
/* The event `id`, just started, is what the battle waits for as the attack of `unit`. */
void teamHostWaitFor(int unit, int id);
void teamHostFlame(float x, float y, float z, float scale);

/* ---- answered by team_host.c */

/* The weapon that the menus list for the move. */
const void* teamMoveWeapon(int move);
const char* teamMoveKey(int move);
/* What it needs of the one who begins it and of the other: 0 nothing, 1 boots, 2 a hammer. */
int teamMoveNeed(int move, int isOther);
int teamMoveStars(int move);
/* The partner (1 Goombella ... 7 Ms. Mowz) of a duo move and the rank he needs. */
int teamMoveParty(int move, int* rank);
int teamMoveCost(int move);
/* Which move has this for its menu's weapon, -1: none. */
int teamMoveOf(const void* weapon);
/* The move that plays now, -1: none. */
int teamMoveNow(void);
/* A hit has cut the unit's move short, or the battle is over (-1). */
void teamMoveCut(int unit);

/* What is to be seen over the slot's fighter. */
typedef struct TeamCue {
    int unit;
    int kind; /* TEAM_CUE_* */
    int isDue, isHeld, isJudged, result;
    float lead; /* 1 far from its time, 0 there */
    float fill; /* of a charge or of the mashing */
} TeamCue;
#define TEAM_CUE_PRESS 0
#define TEAM_CUE_HOLD 1
#define TEAM_CUE_MASH 2
/* False: nothing. The mashing is the first slot's, for both. */
int teamGetCue(int slot, TeamCue* cue);
/* Both hold up a Fire Flower. */
int teamHasFlower(void);
float teamGetDark(void);
void teamSetDark(int isOn);

#ifdef __cplusplus
}
#endif
#endif
