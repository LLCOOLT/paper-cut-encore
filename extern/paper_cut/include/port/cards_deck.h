#ifndef PORT_CARDS_DECK_H
#define PORT_CARDS_DECK_H

/* Tattle cards: what the duels need of the cards beside core/include/port/party.h (core/src/aurora/cards_deck_aurora.c).
 * Each game tells its own enemies: portPartyStats, portPartyEnemyListed, portPartyEnemyTattled, portPartyEnemyName. */

#include "port/cards_journey.h"
#include "port/party.h"

#ifdef __cplusplus
extern "C" {
#endif

/* every card id there may be now: the kinds, then PM64's, then Super Paper Mario's, then the card players' own;
 * portCardIds writes them into out and returns how many */
#define PORT_CARD_IDS (PORT_PARTY_UNITS + 64 + 64 + PORT_CARDS_JOURNEY_MAX)
int portCardIds(int* out);
/* the Paper Mario 64 enemy a card is, -1: it is none, or can't be played now */
int portCardsPm64(int unit);
/* a card the computer may be dealt: any listed one but the card players' signature cards */
int portCardsDealable(int unit);
/* what a card's numbers weigh as it plays them */
int portCardPower(int unit);
/* a deck of the cards can() allows, of stars at most and none dearer than maxStars: the strongest that fit, or in the
 * order of shuffle; then share percent of them Paper Mario 64's (under 0: as they come) */
int portCardsAutoDeck(int* out, int (*can)(int unit), int stars, int maxStars, PortPartyRand* shuffle, int share);
/* a win against a card player of the Westside, kept */
void portCardsCountWin(int opponent);

#ifdef __cplusplus
}
#endif

#endif
