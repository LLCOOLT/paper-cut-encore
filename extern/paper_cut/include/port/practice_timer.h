#ifndef PORT_PRACTICE_TIMER_H
#define PORT_PRACTICE_TIMER_H

/* The practice tools' shared part (core/src/common/practice_timer_pc.c) and what it asks of the game that runs it. The rest
 * of its functions are in core/include/port/practice.h. */

#ifdef __cplusplus
extern "C" {
#endif

/* --- the game's side answers --- */
/* The story's value now, as portStoryNames numbers it (GSW 0 of the GameCube game); -1 with no game. */
int portTimerStory(void);
/* How many of the game's frames make a second: portTimerFrame is called once in each. */
int portTimerRate(void);

/* --- the game's side calls --- */
/* Each game frame, first: LiveSplit's connection kept up. */
void portTimerConnect(void);
/* Each game frame: story as above; loading, this frame is spent loading; newFile, a new game began in this frame (its
 * story not begun yet); atTitle, the title screen is up. */
void portTimerFrame(int story, int loading, int newFile, int atTitle);
/* Between frames, while held: 0 goes on (not held, or a step asked for is used up), 1 stays held. */
int portFrameAdvanceTake(void);
/* A file was loaded: counted (portPracticeFileLoads), and what practice did to the one before it over. */
void portPracticeFileCounted(void);
void portPracticeTaintEnd(void);

#ifdef __cplusplus
}
#endif

#endif
