/* Tattle cards, the duel's rules (core/include/port/cards_duel.h): how two cards fight, what the computer plays, the decks
 * and the draft's pool, and what a duel counts for. Showing it is each game's own. */
#include "port/cards_duel.h"

#include "port/cards_deck.h"
#include "port/cards_journey.h"
#include "port/playbill.h"

#include <stdio.h>
#include <string.h>

static int handHas(const PortCardHand* h, int i) {
    return i >= 0 && i < h->count && !(h->used >> i & 1u);
}

int portCardsFight(int a, int b, short (*hp)[2], int* stepsOut) {
    const PortCardStats ca = portCardStats(a), cb = portCardStats(b);
    const PortCardStats* sa = &ca;
    const PortCardStats* sb = &cb;
    const int starsA = portCardStars(a), starsB = portCardStars(b);
    int hpA = sa->hp, hpB = sb->hp;
    const int hitA = sa->atk - sb->def > 1 ? sa->atk - sb->def : 1; /* what A's hit does to B */
    const int hitB = sb->atk - sa->def > 1 ? sb->atk - sa->def : 1;
    int steps = 0;
    if (hp != NULL) {
        hp[0][0] = (short)hpA;
        hp[0][1] = (short)hpB;
    }
    while (hpA > 0 && hpB > 0 && steps < 62) {
        if (starsA < starsB) {
            hpB -= hitA;
            if (hpB > 0) {
                hpA -= hitB;
            }
        } else if (starsB < starsA) {
            hpA -= hitB;
            if (hpA > 0) {
                hpB -= hitA;
            }
        } else {
            hpA -= hitB;
            hpB -= hitA;
        }
        steps++;
        if (hp != NULL) {
            hp[steps][0] = (short)(hpA > 0 ? hpA : 0);
            hp[steps][1] = (short)(hpB > 0 ? hpB : 0);
        }
    }
    if (stepsOut != NULL) {
        *stepsOut = steps;
    }
    if (hpA <= 0 && hpB <= 0) {
        return -1;
    }
    if (hpA > 0 && hpB > 0) { /* (neither can fall: the tougher one stands) */
        return hpA * sb->hp >= hpB * sa->hp ? 0 : 1;
    }
    return hpA > 0 ? 0 : 1;
}

int portCardsComputerPick(int opponent, const PortCardHand* me, const PortCardHand* them, PortPartyRand* rand) {
    int best = -1, bestScore = -1000, i, j;
    for (i = 0; i < me->count; i++) {
        int score = 0;
        if (!handHas(me, i)) {
            continue;
        }
        if (opponent == PORT_DUEL_ROOKIE) {
            score = portPartyRandBelow(rand, 100);
        } else if (opponent == PORT_DUEL_REGULAR) {
            score = portCardPower(me->cards[i]) + portPartyRandBelow(rand, 20);
        } else {
            for (j = 0; j < them->count; j++) { /* the card that beats most of what's left to the player */
                if (handHas(them, j)) {
                    const int w = portCardsFight(me->cards[i], them->cards[j], NULL, NULL);
                    score += w == 0 ? 10 : w < 0 ? 3 : 0;
                }
            }
            score = score * 4 - portCardStars(me->cards[i]) + portPartyRandBelow(rand, 4);
        }
        if (score > bestScore) {
            bestScore = score;
            best = i;
        }
    }
    return best;
}

int portCardsComputerDeck(int opponent, int* out, PortPartyRand deal, int share) {
    static const int kStars[] = {14, 20, 26};
    static const int kMax[] = {2, 4, 5};
    return portCardsAutoDeck(out, portCardsDealable, kStars[opponent], kMax[opponent], &deal, share);
}

int portCardsPool(int* pool, int size, PortPartyRand* rand, int share) {
    int ids[PORT_CARD_IDS], cand[PORT_CARD_IDS], n = 0, i, pass, at, count = 0;
    const int all = portCardIds(ids);
    for (pass = 0; pass < 2 && count < size; pass++) {
        n = 0;
        for (at = 0; at < all; at++) {
            int j, dup = 0;
            i = ids[at];
            if (portCardStars(i) == 0 || (pass == 0 && !portCardsOwned(i)) ||
                (pass == 1 && portCardsJourneyIndex(i) >= 0)) {
                continue;
            }
            for (j = 0; j < count; j++) {
                dup |= pool[j] == i || strcmp(portCardsName(pool[j]), portCardsName(i)) == 0;
            }
            if (!dup) {
                cand[n++] = i;
            }
        }
        while (n > 0 && count < size) {
            int j = portPartyRandBelow(rand, n);
            int d, dup = 0;
            if (share >= 0) {
                /* Paper Mario 64's cards in the setting's share of the pool (the next of the kind wanted) */
                int pm = 0, k;
                for (d = 0; d < count; d++) {
                    pm += portCardsPm64(pool[d]) >= 0;
                }
                for (k = 0; k < n; k++) {
                    const int c = (j + k) % n;
                    if ((portCardsPm64(cand[c]) >= 0) == (pm * 100 < share * (count + 1))) {
                        j = c;
                        break;
                    }
                }
            }
            for (d = 0; d < count; d++) {
                dup |= strcmp(portCardsName(pool[d]), portCardsName(cand[j])) == 0;
            }
            if (!dup) {
                pool[count++] = cand[j];
            }
            cand[j] = cand[--n];
        }
    }
    return count;
}

/* the snake draft: 1 2 2 1 1 2 2 1 1 2 */
int portCardsDrafter(int taken) {
    static const unsigned char kOrder[10] = {0, 1, 1, 0, 0, 1, 1, 0, 0, 1};
    return kOrder[taken % 10];
}

int portCardsPrize(int opponent) {
    static const int kPrize[] = {10, 30, 60};
    return opponent >= 0 && opponent < PORT_DUEL_NPCS ? kPrize[opponent] : 0;
}

/* a duel finished: played, and against a Westside card player won, its goal and rank (the rookie 1, the
   regular 2, the champion 3); local to this device, so an online duel counts in each game alike */
void portCardsPlaybill(int opponent, int won) {
    static const char* const kGoal[PORT_DUEL_NPCS] = {"first_win", "regular", "champion"};
    portModePlayed(PB_CARDS);
    if (portCardsJourneyCurrent() >= 0 && opponent >= 0 && opponent < PORT_DUEL_NPCS) {
        /* a card player of the journey: their record, card and goals (cards_journey_aurora.c), not the Westside's */
        if (won) {
            portModeGoal(PB_CARDS, "first_win");
        }
        portCardsJourneyResult(won);
        return;
    }
    if (won && opponent >= 0 && opponent < PORT_DUEL_NPCS) {
        portModeGoal(PB_CARDS, "first_win");
        portModeGoal(PB_CARDS, kGoal[opponent]);
        portModeRank(PB_CARDS, opponent + 1);
    }
    /* past the champion, the collection (cards come from the adventure's tattles): half the Tattle Log's cards
       owned 4, every one 5 */
    if (portCardsWins(PORT_DUEL_NPCS - 1) > 0 || (won && opponent == PORT_DUEL_NPCS - 1)) {
        int i, listed = 0, owned = 0;
        for (i = 1; i < PORT_PARTY_UNITS; i++) {
            if (portCardStars(i) > 0) {
                listed++;
                owned += portCardsOwned(i) != 0;
            }
        }
        printf("[cards] playbill: %d of %d Tattle Log cards owned\n", owned, listed);
        if (listed > 0 && owned >= listed) {
            portModeRank(PB_CARDS, 5);
        } else if (listed > 0 && owned * 2 >= listed) {
            portModeRank(PB_CARDS, 4);
        }
    }
}
