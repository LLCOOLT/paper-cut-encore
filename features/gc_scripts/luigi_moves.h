/* What this game asks of the battle moves of Luigi's partners (luigi_host.c). */
#ifndef GC_SCRIPTS_LUIGI_MOVES_H
#define GC_SCRIPTS_LUIGI_MOVES_H
#ifdef __cplusplus
extern "C" {
#endif

/* The weapon of the partner's (1 Blooey ... 5 Screamy, 6 Patty) move `index` in the menu's order, as gc_scripts::GetWeapon takes it; NULL: he hasn't
 * so many. `tag`: its name's text; `rank`: the one it needs. */
const void* luigiMoveWeapon(int number, int index, const char** tag, int* rank);
/* The weapon with which he opens a battle his field move began, or NULL. */
const void* luigiFirstStrike(int number);
/* The kind of a pose (the GameCube game's number) that his script names; -1: one of an attack, -2: he shows off. */
int luigiPoseKind(int number, const char* name);

/* ---- answered by this game (features/paper_cut/luigi_moves.cpp) */

/* The unit may act once more in this turn. */
void luigiHostEncore(int unit);
/* Torque's spikes are on Mario until his next turn. */
void luigiHostSpikes(void);
/* Patty plays the motion of this name, until his next pose. */
void luigiHostPose(const char* name);
/* His ring of that colour (0: the bun) flies there, in the stage's lengths; -1: it has landed, -2: all are back on him. */
void luigiHostRing(int colour, const float at[3]);
/* The words in the player's language. */
const char* luigiHostTranslate(const char* english);

#ifdef __cplusplus
}
#endif
#endif
