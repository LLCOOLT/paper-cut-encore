#ifndef PORT_PLAYBILL_GAME_H
#define PORT_PLAYBILL_GAME_H

/* What the Playbill (port/playbill.h; core/src/aurora/playbill_core_aurora.c) asks of the game it runs in. Paper Cut's
 * answers: port/src/aurora/playbill_aurora.c. */

#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

/* The gifts' items by the GameCube game's numbers (ItemType; playbill_unlocks.inc). A game whose items have other names
 * finds its own by these. */
enum {
    PB_ITEM_LIFE_SHROOM = 0x97,
    PB_ITEM_TIMING_TUTOR = 0x136,
    PB_ITEM_ATTACK_FX_B = 0x13C,
    PB_ITEM_ATTACK_FX_G = 0x13D,
    PB_ITEM_ATTACK_FX_Y = 0x13E,
    PB_ITEM_ATTACK_FX_P = 0x13F
};

/* the Start menu is up (playbill.cpp's notice waits) */
int portPlaybillMenuUp(void);
/* the practice tools changed the game: nothing is earned */
int portPlaybillGameTainted(void);
/* item's name in the game's own text, or NULL */
const char* portPlaybillGameItemName(int item);
/* the save file loaded now, as the gifts know it: "game:slot:name", "" none */
void portPlaybillGameFile(char* out, size_t size);
/* Mario is in the field: a gift can go into the bag */
int portPlaybillGameInField(void);
/* a gift put into the bag: 0 no room */
int portPlaybillGameItemGive(int item);
void portPlaybillGameCoinsGive(int coins);
/* an achievement's count raised to at least value */
void portPlaybillGameCounterMax(const char* key, int value);
/* the story, for the adventure's own goals: the ends past, a bit each (0 chapter 1's, 1 chapter 4's, 2 the last battle);
 * -1 while no file is played. *loads changes with each file loaded. */
int portPlaybillGameStory(int* loads);

/* The Playbill's side of what the game tells it (portPlaybillHooks gives them to the game once) */
typedef struct PortPlaybillHooks {
    void (*trouble)(int ev, unsigned hash); /* port/player_trouble.h's PORT_TROUBLE_EV_* */
    void (*badgeMade)(void);                /* the badge builder made a badge */
    const char* (*titleOwn)(void);          /* the title worn online: its id */
    const char* (*titleNameOf)(const char* id);
} PortPlaybillHooks;
void portPlaybillGameHooks(const PortPlaybillHooks* hooks);

#ifdef __cplusplus
}
#endif

#endif
