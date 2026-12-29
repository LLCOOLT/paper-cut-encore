#ifndef PORT_CARDS_DUEL_H
#define PORT_CARDS_DUEL_H

/* Tattle cards: the duel's rules (core/src/aurora/cards_duel_aurora.c). Best of five: each round both sides play a card at
 * once, unseen, and the two trade hits until one falls. */

#include "port/party.h"

#ifdef __cplusplus
extern "C" {
#endif

#define PORT_CARDS_ROUNDS 3 /* rounds that win a duel */
#define PORT_CARDS_POOL 12  /* the cards two players draft from */

typedef struct PortCardHand {
    const int* cards;
    int count;
    unsigned used; /* a bit for each card already played */
} PortCardHand;

/* a against b: 0 a stands, 1 b stands, -1 both fall. hp (room for 64), if not NULL: both cards' HP before the first hits
 * and after each exchange, *steps of them after the first */
int portCardsFight(int a, int b, short (*hp)[2], int* steps);
/* the card (its place in me) that the computer plays as PORT_DUEL_ROOKIE, _REGULAR or _CHAMPION */
int portCardsComputerPick(int opponent, const PortCardHand* me, const PortCardHand* them, PortPartyRand* rand);
/* the Westside's opponents' deck; share: portCardsAutoDeck's. Returns how many cards */
int portCardsComputerDeck(int opponent, int* out, PortPartyRand deal, int share);
/* the draft's cards: the file's tattles first, then any enemy; and whose turn it is after taken cards (0, 1) */
int portCardsPool(int* pool, int size, PortPartyRand* rand, int share);
int portCardsDrafter(int taken);
/* the coins for beating a Westside opponent */
int portCardsPrize(int opponent);

#ifdef __cplusplus
}
#endif

#endif
