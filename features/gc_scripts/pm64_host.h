/* What pm64_moves.c asks of this game (features/paper_cut/pm64_moves.cpp), and what this game asks of it. */
#ifndef GC_SCRIPTS_PM64_HOST_H
#define GC_SCRIPTS_PM64_HOST_H
#include "gc.h"
#ifdef __cplusplus
extern "C" {
#endif

/* ---- answered by this game */

/* The rank (0 to 2) of the partner of this place (1 Goombella ... 7 Ms. Mowz). */
int pm64HostRank(int place);
/* This game's weapon of that name (without PARTY_WEAPON_), as its table has it. False: there is none. */
int pm64HostGetWeapon(const char* name, GcWeapon* out);
void pm64HostSetText(const char* tag, const char* text);
/* An effect of this game's, by its name, at a place of the battle; its number, 0: none could be made. */
int pm64HostEffect(const char* name, float x, float y, float z, float scale);
void pm64HostEffectMove(int effect, float x, float y, float z);
void pm64HostEffectStop(int effect);
/* A sound by its name in the scripts: "SOUND_X|SFX_Y" is the linked game's, else the GameCube game's. */
void pm64HostSound(const char* name);
/* The buttons held, as the GameCube game's battles number them. */
int pm64HostIsHeld(unsigned buttons);
/* The command that runs: how hard it is, its time, and how much a press adds (percent) and a frame takes away (percent). */
int pm64HostGetDifficulty(void);
void pm64HostSetCommandTime(int frames);
void pm64HostSetMeter(int frames, float press);
/* The battle's turns so far. */
int pm64HostGetTurn(void);
/* The press of a Stylish move: it counts from the frame `start` to `end`; one before that, and up to `early` frames, fails. */
void pm64HostStylishStart(int unit, int start, int end, int frames, int early);
int pm64HostIsStylishDecided(void);
/* The place on the unit's part that hits are aimed at. */
void pm64HostGetHitPosition(int unit, int part, float* place);
/* What a foe's weapon does beyond the damage, without a hit. */
void pm64HostSetStatuses(int attacker, int target, int part, const void* weapon);

/* ---- answered by pm64_moves.c */

/* The weapon of the partner's (1 Goombario ... 8 Bow) move `index` in the menu's order, as gc_scripts::GetWeapon takes it; NULL: he hasn't
 * so many. `tag`: its name's text. */
const void* pm64MoveWeapon(int partner, int index, const char** tag);
/* Once a frame. */
void pm64MovesStep(void);
/* A hit on the unit has cut its move short. */
void pm64MoveCut(int unit);
/* The row of his battle sprite that a move has the unit in, -1: none; `over`: the row drawn over it (-1: none), and how far from him. */
int pm64MoveRow(int unit, int* over, float offset[3]);
/* The things in flight that a move has thrown: how many; `row` is the one of his battle sprite. */
#define PM64_THROWN 24
int pm64MoveThrown(float (*places)[3], int* row);
/* How dark it is behind the fighters, 0 to 255. */
float pm64MoveDark(void);

#ifdef __cplusplus
}
#endif
#endif
