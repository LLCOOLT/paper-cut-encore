#ifndef PORT_CROWD_QUEUE_H
#define PORT_CROWD_QUEUE_H

/* The crowd's commands waiting for the battle (core/src/common/crowd_queue_pc.c), for a game's own half, which does them. */

#ifdef __cplusplus
extern "C" {
#endif

/* each frame of a battle with an audience: counted (portCrowdBattleFrames) */
void portCrowdFrameCount(void);
/* the next command to do now (PORT_CROWD_*), taken from the queue; -1 none. bingoOk: the Bingo slot is idle (a Bingo
   waits for it, the others go past it) */
int portCrowdTake(int bingoOk);

#ifdef __cplusplus
}
#endif

#endif
