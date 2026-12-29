#ifndef PORT_CARDS_STAGE_H
#define PORT_CARDS_STAGE_H

/* Tattle cards on the battle stage (core/include/port/party.h). Shared by both games: the duel's state, its rules, the
 * computer's play (core/src/aurora/cards_stage_rules_aurora.c), and the duel's frame, its input, its screen and its way
 * between two games (core/src/aurora/cards_stage_screen_aurora.c). Each game's own: the way to its battle stage, the
 * enemies' models with their walks and hits, the pictures on the cards (the functions portDuelGame* below; the GameCube
 * game's: port/src/aurora/cards_stage_aurora.c). */

#include "port/party.h"

#ifdef __cplusplus
extern "C" {
#endif

/* --- the state (sent whole between two games: its layout never changes) -------------------------------------- */

#define PORT_DUEL_HP 10
#define PORT_DUEL_ROWS 3
#define PORT_DUEL_HAND 6
#define PORT_DUEL_DECK 16
#define PORT_DUEL_LAST_TURN 8 /* each side's */
#define PORT_DUEL_SP 5
#define PORT_DUEL_FX 8
/* the phases' steps, 60 a second */
#define PORT_DUEL_T_INTRO 100
#define PORT_DUEL_T_START 50
#define PORT_DUEL_T_PLAY 46
#define PORT_DUEL_T_ROW 48
#define PORT_DUEL_MAGIC 0x54435632u /* "TCV2" */

typedef struct PortDuelUnit {
    short card; /* 0: an empty row */
    signed char hp, maxHp, atk, def;
    signed char burn, poison, stun, charge, faded, fresh;
} PortDuelUnit;

typedef struct PortDuelSide {
    short deck[PORT_DUEL_DECK];
    short hand[PORT_DUEL_HAND];
    signed char deckN, deckAt, handN, hp, sp, spMax, turns;
    signed char pad;    /* the controller playing it, -1 the computer, 2 online player 2 */
    signed char cursor; /* the hand's (handN: Curtain!) */
    signed char mode;   /* 0 the hand, 1 a row for the card picked */
    signed char row;    /* the row's cursor */
    signed char fallen, bestHit, plays;
    PortDuelUnit rows[PORT_DUEL_ROWS];
} PortDuelSide;

enum { PORT_DUEL_OFF, PORT_DUEL_INTRO, PORT_DUEL_START, PORT_DUEL_MAIN, PORT_DUEL_ATTACK, PORT_DUEL_OVER };
enum {
    PORT_DUEL_FX_NONE,
    PORT_DUEL_FX_PLAY,
    PORT_DUEL_FX_HIT,
    PORT_DUEL_FX_MISS,
    PORT_DUEL_FX_SPIKE,
    PORT_DUEL_FX_FALL,
    PORT_DUEL_FX_TICK,
    PORT_DUEL_FX_FACE,
    PORT_DUEL_FX_STUNNED
};

/* what happened, numbered: each screen shows those it hasn't shown yet */
typedef struct PortDuelFx {
    unsigned short seq;
    signed char kind, side, row, target, amount, what; /* target: the row hit, -1 the duelist */
} PortDuelFx;

typedef struct PortDuel {
    unsigned magic;
    signed char phase, active, opponent, winner, step, halfTurns, prize;
    signed char arena; /* the stage (each game's own list, the same numbers); 0 from a game before the arenas */
    short clock;
    unsigned short fxSeq;
    PortDuelFx fx[PORT_DUEL_FX];
    PortDuelSide side[2];
    unsigned long long rand;
} PortDuel;

/* --- the rules ------------------------------------------------------------------------------------------------ */

/* a new duel. pad1: the controller of the second side (-1 the computer, 1 on this screen, 2 online player 2) */
void portDuelSetup(PortDuel* d, int opponent, int n, const int* deck, unsigned long long seed, int pad1);
/* one step of its clock, 60 a second. command: a side's command in this step (0 none), asked for only when it counts */
void portDuelStep(PortDuel* d, unsigned short (*command)(int side));
void portDuelDecide(PortDuel* d); /* it ends here, by the HP */
int portDuelCanPlay(const PortDuel* d, int side, int hand, int row);
int portDuelCost(int card);
/* what is wrong with a duel that came from another game, NULL: nothing */
const char* portDuelBad(const PortDuel* n);
/* the arena of a deck (n card ids, 0s passed over): its strongest card's that has one; home says a card's, under 0
 * none. 0 for a deck with none. The same deck gives the same arena, whatever its order */
int portDuelArenaFor(const short* deck, int n, int (*home)(int card));
/* $TTYD_CARDS_ARENA=<number> another arena, "all" each in turn (tests); -1: not set */
int portDuelArenaForced(int count);

/* a command: the buttons (PAD_BUTTON_*), or a pointer's pick: PORT_DUEL_POINT | (PORT_DUEL_HOVER) | target */
#define PORT_DUEL_POINT 0x8000u
#define PORT_DUEL_HOVER 0x4000u
#define PORT_DUEL_TO_ROW 8      /* 8..10 a row; under it a card of the hand */
#define PORT_DUEL_TO_CURTAIN 15 /* the Curtain! key */

/* --- the duel on this screen ---------------------------------------------------------------------------------- */

extern PortDuel gPortDuel;
enum { PORT_DUEL_STAGE_OFF, PORT_DUEL_STAGE_GOING, PORT_DUEL_STAGE_BATTLE, PORT_DUEL_STAGE_ENDING };
extern int gPortDuelStage;  /* where this game is with it: the game's own, set by it */
extern int gPortDuelShown;  /* the battle has come to the duel: it runs and shows; the game sets it (portDuelShow) */
extern int gPortDuelRemote; /* a guest: the host's duel, drawn here */

/* a duel begins: the state is made, the game goes to its stage next */
void portDuelBegin(int opponent, int deckCount, const int* deck, unsigned long long seed);
void portDuelShow(void); /* the stage stands: the screen's own things anew */
/* one step on the stage (60 a second); 1: the duel is over and left, the battle is to end */
int portDuelFrame(void);
/* draws it; steps: how many portDuelFrame since the last picture */
void portDuelDraw(int steps);
/* one frame wherever the game is: the link to the other game (portCardsStageFrame) */
void portDuelLinkFrame(void);
int portDuelLocalSide(void); /* the side this screen plays (-1 none) */

/* a unit's place on the stage: the GameCube stage's units, x from the middle, z to the front */
float portDuelRowX(int side, int row);
float portDuelRowZ(int row);

/* a word or number that pops up: over a unit (world: its point on the stage) or by a duelist's box */
void portDuelPop(int world, int side, float x, float y, float z, unsigned rgba, float size, const char* text);
void portDuelFly(int side, int row, int card); /* a card just played flies from the hand to its row */
void portDuelBoxHit(int side);                 /* a duelist's box shakes from a hit */

/* --- what it asks of the game -------------------------------------------------------------------------------- */

/* this step's presses of a controller of this screen (PAD_BUTTON_*); the pointer in the 2D units: 0 none, 1 a click
 * or tap, else it hovers (portMenuPoint) */
unsigned short portDuelGamePressed(int pad);
int portDuelGamePoint(float* x, float* y);

/* the unit that stands in a row: 1 and its place on the stage, its height and width, how solid it is; 0 none shown */
typedef struct PortDuelActor {
    float x, z, height, width, alpha;
} PortDuelActor;
int portDuelGameActor(int side, int row, PortDuelActor* out);
/* a point of the stage in the 2D units */
void portDuelGameScreen(float x, float y, float z, float* outX, float* outY);
void portDuelGameClear(void);      /* a rematch: nobody stands on the stage any more */
void portDuelGameCheer(void);      /* the audience, as a duel ends */
void portDuelGameToStage(void);    /* a guest: to the stage, where the host's duel is shown */
int portDuelGameInField(void);     /* a file is played and Mario is in the field, no battle */
int portDuelGameInBattle(void);
int portDuelGameArena(void);       /* gPortDuel's arena, by portDuelArenaFor */
int portDuelGameArenas(void);      /* how many there are */
void portDuelGameNotice(const char* english);
void portDuelGameCardSound(void);  /* a card comes to the hand */

/* the pictures: the middle at x, y for icons; the top left for a card's picture (0: it isn't there yet) */
#define PORT_DUEL_ICON_DEFENSE 0x10000 /* beside PORT_CARD_TRAIT_*, whose statuses the icons are */
#define PORT_DUEL_ICON_FRESH 0x20000   /* just on stage */
void portDuelGameIcon(float x, float y, unsigned what, float scale);
void portDuelGameHeart(float x, float y, float scale);
void portDuelGameStar(float x, float y, float scale, int lit, unsigned char alpha);
int portDuelGamePicture(int card, float x, float y, float w, float h, unsigned char alpha);
/* a card's words in the Tattle Log, with the game's tags; and a number that changes with the language */
void portDuelGameTattle(int card, char* out, int size);
unsigned portDuelGameTattleKey(void);

#ifdef __cplusplus
}
#endif

#endif
