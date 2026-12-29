#ifndef PORT_MODE_LEAVE_GAME_H
#define PORT_MODE_LEAVE_GAME_H

/* What leaving a mode (core/include/port/mode_leave.h, core/src/aurora/mode_leave_ask_aurora.c) asks of the game it runs
 * in. The GameCube game's answers: port/src/aurora/mode_leave_aurora.c. */

#ifdef __cplusplus
extern "C" {
#endif

int portModeLeaveGameInBattle(void);
/* a leave asked for can be done now: in a battle, or Mario free in the field; no menu, no way to another room */
int portModeLeaveGameReady(void);
/* Mario is free in the field, for the next mode's start */
int portModeLeaveGameFree(void);
/* the battle ends as run away, wherever it is; 0: not yet, it is still beginning (asked again next frame) */
int portModeLeaveGameEscape(void);
/* player 1's Start went down this frame; the mouse's right clicks so far; 1 and the place of a click or a tap this frame
   (the UI kit's units) */
int portModeLeaveGameStart(void);
int portModeLeaveGameRightClicks(void);
int portModeLeaveGameClick(float* x, float* y);
/* where the game is, for the log */
void portModeLeaveGameWhere(char* out, int size);

#ifdef __cplusplus
}
#endif

#endif
