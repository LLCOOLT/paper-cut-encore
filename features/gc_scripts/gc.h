/* The battle scripts that Paper Cut's own moves are written in, run in this game: those of the Pixls, of Paper Mario 64's partners and of
 * Luigi's. Such a script is a list of commands, most of which call one of the GameCube game's functions for scripts. This game's own scripts
 * have the same functions under other names, so a script runs as it is: events.c steps through its commands, and features/paper_cut/gc_scripts.as makes each call
 * with this game's function. This header is what both sides know of each other: it names no type of either game. */
#ifndef GC_SCRIPTS_GC_H
#define GC_SCRIPTS_GC_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* ---- events.c: the running scripts */

/* What gcEventStep answers when it isn't a call that this game makes (a number of natives.inc, from 1 on). */
#define GC_STEP_WAIT 0  /* it waits for the next frame */
#define GC_STEP_END (-1) /* it is over, or was stopped */

/* Starts `script` for the unit `unit`; its number. `isOwn`: its caller steps it, else gcHostRun is asked to. */
int gcEventStart(const void* script, int unit, int isOwn);
/* Runs the event until it needs this game or the next frame. */
int gcEventStep(int id);
/* A number that the event keeps for its commands (LW). */
void gcEventSetWork(int id, int index, intptr_t value);
void gcEventStop(int id);
void gcEventStopAll(void);
int gcEventIsRunning(int id);
/* The unit that it runs for (-1: none). */
int gcEventGetUnit(int id);

/* The arguments of the call that gcEventStep named: numbers, texts and what is written back. `index` 0 is the first. */
int gcArgCount(int id);
int gcArgInt(int id, int index);
float gcArgFloat(int id, int index);
const void* gcArgPointer(int id, int index);
void gcArgSetInt(int id, int index, int value);
void gcArgSetFloat(int id, int index, float value);
void gcArgSetPointer(int id, int index, const void* value);

/* ---- what the scripts are given by this game (features/paper_cut/gc_scripts.cpp) */

/* Has the event stepped every frame, until it is over. */
void gcHostRun(int id);
/* 60 a second, whatever the screen's rate; stands still while the game does. */
double gcHostTime(void);
/* A user function of a script has run: what it changed in the units is given to the game. */
void gcUnitsWriteBack(void);

/* ---- units.c: the units as Paper Cut's code sees them */

typedef struct GcUnit {
    int id, kind, party, side; /* kind: GC_UNIT_*; party: the partner's place (1 Goombella ... 7 Ms. Mowz) */
    int hp, maxHp, fp, maxFp, level;
    float position[3], home[3], displayOffset[3], rotation[3], rotationOffset[3], baseRotation[3], scale[3], baseScale[3];
    float width, height;
    unsigned attributes, statusFlags, tokens;
    int damagePattern, damageCode, isDamageRunning, swallowRate, faceDirection;
    int hpDamageTaken, totalHpDamage;
    int work[16]; /* the unit's own numbers (a partner's veil and the like), as the scripts' GetUnitWork gives them */
    int moves; /* how often it may still act in this turn */
    float faceHit[3]; /* where a slap meets it, from its place */
    int partCount;
    int partIds[8];
    unsigned partAttributes[8], partCounterAttributes[8];
    int partDefence[8]; /* against a plain hit */
} GcUnit;
#define GC_UNIT_MARIO 0
#define GC_UNIT_PARTNER 1
#define GC_UNIT_FOE 2
#define GC_UNIT_OTHER 3

/* The units as they are now, for a function of a script (units.c). */
void gcUnitsRead(void);

/* False: there is no such unit. */
int gcHostGetUnit(int index, GcUnit* unit);
/* What differs between the two is given to the game. */
void gcHostSetUnit(int index, const GcUnit* before, const GcUnit* after);
void gcHostStopDamageEvent(int index);
/* The statuses have the same numbers in both games. */
void gcHostGetStatus(int index, int status, int* turns, int* strength);
void gcHostSetStatus(int index, int status, int turns, int strength);
/* The foe's number among the GameCube game's units, 0: it isn't one of them. */
int gcHostGetFoeKind(int index);
int gcHostIsInBattle(void);
/* The action command as it stands: 1 while it runs, how it went (0 not well, 2 well), its numbers for the scripts, how full the
 * gauge that is filled by pressing is (0 to 1), the lights answered so far. */
typedef struct {
    int isRunning, result, outputs[8], lights;
    float fill;
} GcCommand;
void gcHostGetCommand(GcCommand* command);
void gcHostDamageDirect(int attacker, int target, int part, int damage, int fpDamage, unsigned result);
/* The unit and the part of each of the targets that the weapon in use may have, the first one first; how many. */
int gcHostGetTargets(int (*targets)[2], int room);
/* Which of them is the one now. */
int gcHostGetTargetNow(void);
void gcHostSetTargetNow(int number);
/* The unit's own event for being blown away: it has one. */
int gcHostHasBlowEvent(int index);

/* A hit on the unit has cut its move short (pixl_host.c). */
void gcMoveCut(int unit);
/* A foe begins its act: a Pixl who fights may stop it (pixl_host.c). True: it is stopped; what he does instead runs already. */
int gcFoeActs(int unit);
/* Runs the scripts that were started outside of a script's step (events.c); the last one's number, 0: none. */
int gcRunNew(void);

/* ---- the weapons */

/* The numbers of a weapon of the scripts (units.c). */
typedef struct GcWeapon {
    const char *name, *description, *help;
    int icon, accuracy, fp, sp, superguards, bingo, stylish, element, pattern, level;
    int hasPower, hasFpPower, isPartyPower;
    int power[8], fpPower[8];
    unsigned targets, reach, special, resists, choice;
    int stage[12];
    int sleep[2], stop[2], dizzy[2], poison[3], confuse[2], electric[2], dodgy[2], burn[2], freeze[2], size[3], attack[3], defense[3],
        allergic[2], ohko, charge, fast[2], slow[2], fright, gale, payback, holdFast, invisible[2], hpRegen[2], fpRegen[2];
    const void* script;
} GcWeapon;
void gcGetWeapon(const void* weapon, GcWeapon* out);

#ifdef __cplusplus
}
#endif
#endif
