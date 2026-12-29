/* Crowd Control's commands on their way to the battle (port/crowd.h, port/crowd_queue.h): the chat's thread leaves them
 * in a few slots, and a game's battle frame takes one a frame. Nothing here needs the game. */
#include "port/crowd.h"
#include "port/crowd_queue.h"
#include "port/replay.h"

/* the commands waiting, -1 a free slot (__atomic: the chat thread fills them). One slot dropped every command heard
   while one waited (a Bingo held for the slot's spin, a boss's entrance): taken from the chat, counted, never done */
#define WAIT_SLOTS 16
static int sWaiting[WAIT_SLOTS] = {-1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1};

/* into the first free slot (0: all full, the command dropped) */
static int waitPut(int command) {
    int i;
    for (i = 0; i < WAIT_SLOTS; i++) {
        int none = -1;
        if (__atomic_compare_exchange_n(&sWaiting[i], &none, command, 0, __ATOMIC_SEQ_CST, __ATOMIC_SEQ_CST)) {
            return 1;
        }
    }
    return 0;
}
static unsigned sBattleFrames;
static unsigned sChatTaken; /* the chat's commands taken so far (__atomic: the chat thread counts) */

void portCrowdPush(int command) {
    if (command >= 0 && command < PORT_CROWD_COUNT && !portReplayActive()) {
        waitPut(command);
        __atomic_add_fetch(&sChatTaken, 1u, __ATOMIC_SEQ_CST);
    }
}

unsigned portCrowdChatTaken(void) {
    return __atomic_load_n(&sChatTaken, __ATOMIC_SEQ_CST);
}

void portCrowdPushGame(int command) {
    if (command >= 0 && command < PORT_CROWD_COUNT && !portReplayActive()) {
        waitPut(command);
    }
}

void portCrowdFrameCount(void) {
    __atomic_add_fetch(&sBattleFrames, 1, __ATOMIC_RELAXED);
}

unsigned portCrowdBattleFrames(void) {
    return __atomic_load_n(&sBattleFrames, __ATOMIC_RELAXED);
}

/* the first command waiting that can be done now (a Bingo waits for the slot's spin, the others go past it); -1
   none */
int portCrowdTake(int bingoOk) {
    int i;
    for (i = 0; i < WAIT_SLOTS; i++) {
        int c = __atomic_load_n(&sWaiting[i], __ATOMIC_SEQ_CST);
        const int was = c;
        if (c < 0 || (c == PORT_CROWD_BINGO && !bingoOk)) {
            continue;
        }
        if (__atomic_compare_exchange_n(&sWaiting[i], &c, -1, 0, __ATOMIC_SEQ_CST, __ATOMIC_SEQ_CST)) {
            return was;
        }
    }
    return -1;
}
