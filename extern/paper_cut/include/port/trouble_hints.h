#ifndef PORT_TROUBLE_HINTS_H
#define PORT_TROUBLE_HINTS_H

/* What the Troubles' hints (core/src/common/trouble_hints_pc.c; troubles_more.h has their functions) ask of the game. */

#ifdef __cplusplus
extern "C" {
#endif

/* the steps portTroubleHintStep gives beside the numbered ones: the client isn't met yet; only the client is left */
#define PORT_TROUBLE_HINT_FIRST 8
#define PORT_TROUBLE_HINT_BACK 9

enum {
    PORT_TROUBLE_GAME_IN_FIELD,       /* Mario is in the field of a game */
    PORT_TROUBLE_GAME_COINS,          /* his coins */
    PORT_TROUBLE_GAME_COOKBOOK_BACK,  /* #18 is solved: Zess T. has her cookbook back */
    PORT_TROUBLE_GAME_TRAIN_GOODS,    /* #22: bit 0 the Golden Leaf brought, bit 1 the Mystic Egg, bit 2 the Keel Mango */
    PORT_TROUBLE_GAME_RING_ON_CRATES, /* #19's ring lies where the GameCube game's first release has it */
    PORT_TROUBLE_GAME_TEST,           /* tests: a chance to print every hint */
};
int portTroubleGame(int what);
void portTroublePay(int coins);

#ifdef __cplusplus
}
#endif

#endif
