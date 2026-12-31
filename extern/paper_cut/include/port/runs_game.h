#ifndef PORT_RUNS_GAME_H
#define PORT_RUNS_GAME_H

/* What the shared halves of the runs ask of the game they run in: the leaderboard run's clock
 * (core/src/aurora/board_run_aurora.c), the Pit of 100 Trials in co-op (core/src/aurora/pit_coop_core_aurora.c) and the
 * daily file (core/src/aurora/daily_core_aurora.c). Paper Cut's answers: port/src/aurora/runs_game_aurora.c. */

#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Where the game is */
enum {
    PORT_RUN_AT_NONE,  /* no game yet */
    PORT_RUN_AT_FIELD, /* a room (a battle on it too, where the game counts it so) */
    PORT_RUN_AT_OVER,  /* a Game Over */
    PORT_RUN_AT_TITLE,
    PORT_RUN_AT_ELSE   /* a room change, a battle, the file select... */
};
typedef struct PortRunPlace {
    int at;       /* PORT_RUN_AT_* */
    int changing; /* a room change is on its way */
    int inBattle;
    int inPit;    /* on one of the Pit of 100 Trials' floors */
    int pitFloor; /* the floor less one (0..99), as the game counts it */
    int pitBeaten; /* the last floor's boss is gone: beaten now, or by this file before */
    int frames;   /* how many 60ths of a second (50ths at 50 Hz) the game goes on by in a frame: a run's time is in them */
} PortRunPlace;
void portRunPlace(PortRunPlace* out);
/* Mario stands in a room and can be moved (no battle, no room change) */
int portRunMarioFree(void);
/* a run's clock in ms: the game's lockstep clock */
unsigned long long portRunClock(void);

/* --- the Pit in co-op --- */

/* the file has found the Pit (or is past chapter 2) */
int portPitCoopGameUnlocked(void);
/* why no mode may start now (English), or NULL */
const char* portPitCoopGameRefusal(void);
/* 1: no menu is up and nothing holds a start that was asked for */
int portPitCoopGameReady(void);
/* the start: the room noted for the way back, the second player on the partner (not online), the Pit's floor 1 */
void portPitCoopGameBegin(int online);
/* a run that got to the Pit is over: its card (port/results.h). bottom: floor 100 reached; lost: a Game Over or the
 * title */
void portPitCoopGameResults(int floor, unsigned long long ms, int bottom, int lost, int online);
/* the end: the second player as it was; goHome: Mario back in the room noted, unless he is by the Pit already */
void portPitCoopGameEnd(int goHome);
/* the game's word that the file in play is gone (another loaded): a run ends without a way home */
void portPitCoopFileGone(void);
/* each frame, before the run's own (tests) */
void portPitCoopGameFrame(void);

/* --- the daily file --- */

/* The file's daily seed's date (YYYYMMDD), 0 none; *same: it is that day's game, begun with its choices; *logic: the
 * logic its places were made with */
int portDailyGameFile(int* same, int* logic);
/* 1 while the day's clock runs (the field, a battle, a room change, a Game Over) */
int portDailyGameCounts(void);
/* the Crystal Stars Mario holds, of any chapter */
int portDailyGameStars(void);

#ifdef __cplusplus
}
#endif

#endif
