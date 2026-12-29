#ifndef PORT_STATS_GAME_H
#define PORT_STATS_GAME_H

/* What the lifetime stats (core/src/common/stats_pc.c) ask of the game that is played, and what its side counts with. The
 * slot and the player's name are achievements_game.h's; the rest is stats.h. */

#ifdef __cplusplus
extern "C" {
#endif

/* --- the game's side answers --- */
/* What this frame counts for: 0 nothing (no game, a replay, a puzzle), 2 the device's totals alone (another player's
 * world), 3 the file's as well. */
int portStatsGameCounted(void);
/* The counts start afresh (a file was loaded): what the last frame had is of another one. */
void portStatsGameFresh(void);
/* The file's record is about to be read; 1 when a new game was begun in the slot (its record starts over). */
int portStatsGameFileLoaded(void);
/* Tests: a number of the game's own to start with; 0 for a key it doesn't know. */
int portStatsGameSeed(const char* key, int value);

/* --- the game's side calls --- */
/* n more of a counter (PORT_STAT_*; for a best, the one just made). */
void portStatsAdd(int key, long long n);
/* Frames played (sixty to the second), at that point of the story. */
void portStatsPlayed(int story, int frames);
/* Each game frame outside of battles: written when due, or now (a battle has just ended). */
void portStatsSaveDue(int now);
/* Tests: $TTYD_ACHIEVEMENT_FILE and $TTYD_STATS_SEED. */
void portStatsTestFile(void);

#ifdef __cplusplus
}
#endif

#endif
