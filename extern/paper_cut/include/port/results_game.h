#ifndef PORT_RESULTS_GAME_H
#define PORT_RESULTS_GAME_H

/* What the results screen (core/include/port/results.h, core/src/aurora/results_screen_aurora.c) asks of the game it runs
 * in. The GameCube game's answers: port/src/aurora/results_aurora.c. Places are the UI kit's: x from the picture's
 * middle, y up. */

#ifdef __cplusplus
extern "C" {
#endif

/* the shared side: draws the screen; the game calls it once per picture after portResultsGameQueue asked for it */
void portResultsDraw(void);
void portResultsGameQueue(void);

/* the field is free for it: no battle, no way to another room, no fade, no menu, nothing holding the picture black */
int portResultsGameIdle(void);
/* no file is played any more: the title, or a game over */
int portResultsGameGone(void);
/* on 1: the field stands still under the screen and its status bar goes; 1 when it does (not in a battle, nor when
   something else holds it already). on 0: it goes on */
int portResultsGameHold(int on);
/* the sound of an outcome (PORT_RESULTS_WON, _LOST; none for _LEFT), and a page's turn */
void portResultsGameJingle(int outcome);
void portResultsGamePageTurn(void);
/* one of the game's icons */
void portResultsGameIcon(float x, float y, int icon, float scale, unsigned char alpha);

/* the pointer this frame: 0 not there, 1 a click or a tap, else it moved; a key's place, for the touch controls */
int portResultsGamePoint(float* x, float* y);
void portResultsGameKeyZone(float x0, float y0, float x1, float y1);
/* portResultsPad is about to read the pads as a menu does */
void portResultsGameMenuPads(void);

/* the made-up run of the tests: its rewards (portResultsRewardMade) and the Playbill's pays */
void portResultsGameDemoRewards(void);
void portResultsGameDemoPays(void);

#ifdef __cplusplus
}
#endif

#endif
