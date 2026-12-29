#ifndef PORT_BINGO_CARD_H
#define PORT_BINGO_CARD_H

/* The bingo card (core/src/aurora/bingo_card_aurora.c) and the game's side of it (Paper Cut's
 * port/src/aurora/bingo_aurora.c, another game's own). */
#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

/* a goal's kinds */
enum {
    PORT_BINGO_ITEM,      /* a: the item (key item, item or badge) in the pouch */
    PORT_BINGO_PARTNER,   /* a: PartyId joined */
    PORT_BINGO_COINS,     /* coins held >= a */
    PORT_BINGO_LEVEL,     /* Mario's level >= a */
    PORT_BINGO_STARPIECE, /* Star Pieces held >= a */
    PORT_BINGO_SHINE,     /* Shine Sprites held >= a */
    PORT_BINGO_BADGES,    /* badges found (the Badge Log) >= a */
    PORT_BINGO_TATTLES,   /* Tattle Log entries >= a */
    PORT_BINGO_RECIPES,   /* recipes cooked >= a */
    PORT_BINGO_TROUBLES,  /* Trouble Center jobs >= a */
    PORT_BINGO_MAXHP,     /* Mario's max HP >= a */
    PORT_BINGO_MAXBP,     /* max BP >= a */
    PORT_BINGO_PIT,       /* the Pit's deepest floor >= a */
    PORT_BINGO_RANK,      /* a partner at rank >= a (1 Super, 2 Ultra) */
    PORT_BINGO_BOOTS,     /* jump level >= a */
    PORT_BINGO_HAMMER,    /* hammer level >= a */
    PORT_BINGO_CRYSTALS,  /* Crystal Stars >= a */
    PORT_BINGO_EQUIPPED,  /* badges worn at once >= a */
};

/* each kind but PORT_BINGO_ITEM and PORT_BINGO_PARTNER is its own group: at most one on a card */
typedef struct PortBingoGoal {
    unsigned char kind, tier;
    short a;
} PortBingoGoal;

/* the game's side: the name of a PORT_BINGO_ITEM's or PORT_BINGO_PARTNER's, for the game's own text (game) or in UTF-8;
   "?" when the game can't say yet */
void portBingoGoalName(const PortBingoGoal* goal, int game, char* out, size_t size);
/* the game's side calls it every now and then, a file in play: each goal not done is asked for, and those met are marked,
   kept and counted for the lines; 1 when one was */
int portBingoCheck(int (*met)(const PortBingoGoal* goal, void* user), void* user);

#ifdef __cplusplus
}
#endif

#endif
