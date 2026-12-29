#ifndef PORT_VERSUS_RULES_H
#define PORT_VERSUS_RULES_H

/* The rules of versus battles that need nothing of the game (core/src/aurora/versus_rules_aurora.c): the set-up kept between
 * fights (<user>/versus.txt), who fights whom in a set or a night of the Glitz Pit Showdown, the cards drawn, and the
 * record (<user>/versus_record.txt). port/versus.h has what the pages ask; here is what a game's own half uses, which
 * makes the fights and says who won, and what each game answers about itself. */

#include "port/versus.h"

#ifdef __cplusplus
extern "C" {
#endif

#define PORT_VERSUS_NIGHT_MAX 15   /* a winner-stays-on night's bouts at most: then the most wins */
#define PORT_VERSUS_CROWD_START 50 /* the crowd meter as a bout begins */

typedef struct PortVersusShow {
    int running, done;
    int format;
    int bout;              /* the bout now, 1.. */
    int sideWins[2];       /* a set's */
    int seat[2];           /* a night's: the entrant on each side (-1: a set) */
    int wins[PORT_VERSUS_ENTRANTS], crowdTotal[PORT_VERSUS_ENTRANTS];
    int queue[PORT_VERSUS_ENTRANTS], queued; /* winner stays on: the challengers waiting */
    int holder, streak;    /* winner stays on: the one holding the ring, their straight wins */
    int pair;              /* round robin: the pair now */
    int card, lastCard;
    int underdog;          /* the side the crowd is behind this bout (-1 none) */
    int champion;          /* when done: a set's side, a night's entrant */
    int stage;             /* this bout's ring */
    unsigned seed;         /* the set-up text's, for the cards */
    /* each bout so far (the results card's splits): its winner's side, its card, who fought on each side */
    signed char boutWinner[PORT_VERSUS_NIGHT_MAX], boutCard[PORT_VERSUS_NIGHT_MAX], boutSeat[PORT_VERSUS_NIGHT_MAX][2];
} PortVersusShow;

extern PortVersusSetup gPortVersusKept;  /* the set-up as it is now: portVersusSetup() reads its file first */
extern PortVersusSetup gPortVersusFight; /* the fight's: the game's half copies the kept one there as a fight begins */
extern PortVersusShow gPortVersusShow;   /* the set or the night */
extern int gPortVersusCrowd[2];          /* the crowd meter of each side, 0..100 */

int portVersusNightFormat(int format); /* winner stays on, or a round robin */
/* Fight! with a Showdown format: the first bout's state; 0 and why when it can't be. One fight: 1, nothing running */
int portVersusShowBegin(const char** why);
/* the bout's card, by the fight's rules (the game's half puts it into the show's card) */
int portVersusDrawCard(void);
/* a bout over with a winner (0 Mario's side, 1 the other): the record kept; 1 when another bout follows, 0 when the
   set or night is done */
int portVersusShowNext(int winner);
/* over with no result */
void portVersusShowStop(const char* why);

/* --- each game's own answers --- */

/* The parts of the shared pages a game has: the sides' own loadouts (level, partners, badges, items) and trading them,
 * the ladder against the computer, the crowd meter. The pages leave out what isn't there. */
enum { PORT_VERSUS_HAS_LOADOUTS, PORT_VERSUS_HAS_LADDER, PORT_VERSUS_HAS_CROWD };
int portVersusHas(int part);
/* the game can play a bout by that card (PORT_VERSUS_CARD_*) */
int portVersusCardCan(int card);
/* the rest of the default set-up: both sides' partners, badges and items, by the game's own numbers */
void portVersusGameDefaults(PortVersusSetup* s);
/* a side read from a text: the partners, badges and items the game doesn't have or allow go */
void portVersusGameClamp(PortVersusSide* side);

#ifdef __cplusplus
}
#endif

#endif
