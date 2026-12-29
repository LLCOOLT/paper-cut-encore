/* Tattle cards on the battle stage: the duel's frame, its input and pointer, its screen, its results and its way between
 * two games (core/include/port/cards_stage.h). The rules: cards_stage_rules_aurora.c. The stage, the models on it and the
 * pictures are each game's own (portDuelGame*).
 *
 * The host's game plays the duel and sends the state whole (online: PORT_PARTY_CARDS, its size telling it from the old
 * duel's), a guest's goes to its own stage and draws it, sending its presses. What is drawn follows the state's events
 * (fx, numbered). */
#include "port/cards_stage.h"
#include "port/achievements.h"
#include "port/cards_duel.h"
#include "port/labs.h"
#include "port/party.h"
#include "port/pm64_enemy.h"
#include "port/results.h"
#include "port/settings.h"
#include "port/statesync.h"
#include "port/tr.h"
#include "port/ui_kit.h"
#include <SDL3/SDL_timer.h>
#include <dolphin/pad.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define HP_START PORT_DUEL_HP
#define ROWS PORT_DUEL_ROWS
#define HAND_MAX PORT_DUEL_HAND
#define DECK_MAX PORT_DUEL_DECK
#define LAST_TURN PORT_DUEL_LAST_TURN
#define SP_MAX PORT_DUEL_SP
#define FX_RING PORT_DUEL_FX
#define NET_MAGIC PORT_DUEL_MAGIC

typedef PortDuelUnit Unit;
typedef PortDuelSide Side;
typedef PortDuelFx Fx;
typedef PortDuel Duel;

#define sD gPortDuel
#define sRemote gPortDuelRemote
#define sStage gPortDuelStage
#define sOwnBattle gPortDuelShown

PortDuel gPortDuel;
int gPortDuelStage, gPortDuelShown, gPortDuelRemote;

static int sGuestLeft; /* a guest that left the host's duel: not shown again until it is over */
static int sGuestCut;  /* ... it left because the link ended: a duel that only begins now is another one, shown */
static unsigned sHeldAt; /* the link to the host dropped then and is being made again: its duel held; 0 no */
static int sVsGuest;   /* the host: the duel is against player 2's game, linked now or not */
static int sOtherGone; /* the host: player 2 left once the duel was decided (its results): no rematch against them */
static int sEndOwed;   /* the host: a duel against player 2 ended with no link in the room: its end said on relinking */

static int clampC(int v, int lo, int hi) {
    return v < lo ? lo : v > hi ? hi : v;
}

/* --- input: each side's command this frame ------------------------------------------------------- */

static unsigned short sPointCmd; /* this frame's pointer pick (this screen's) */
static unsigned short sGuestCmd; /* online: player 2's, from their game */
static int sLookAte;             /* this frame's press went to looking at the stage (lookInput): no further */

static void netSend(void);

#define localSide portDuelLocalSide

static unsigned short sideCommand(int s) {
    const Side* p = &sD.side[s];
    unsigned short c = 0;
    if (p->pad == 2) {
        c = sGuestCmd;
        sGuestCmd = 0;
        return c;
    }
    if (p->pad >= 0 && !(sLookAte && localSide() == s)) {
        c = portDuelGamePressed(p->pad);
    }
    if (sPointCmd != 0 && (localSide() == s || (sD.opponent == PORT_DUEL_PLAYER && p->pad >= 0 && p->pad < 2))) {
        c = sPointCmd; /* (the pointer is the turn's player's: both share it on one screen) */
    }
    return c;
}

static int sDecided; /* the duel begun last is decided (portCardsStageTest) */

int portCardsStageTest(int s, int what) {
    const Side* p;
    int r, h, any;
    if (what == 4) { /* (s units or more standing, the duel not decided) */
        for (r = 0, any = 0; r < 2 * ROWS; r++) {
            any += sD.side[r / ROWS].rows[r % ROWS].card > 0;
        }
        return sOwnBattle && !sDecided && sD.phase == PORT_DUEL_MAIN && any >= s;
    }
    if (sDecided || what == 2) {
        return sDecided;
    }
    if (s < 0 || s > 1 || sD.phase != PORT_DUEL_MAIN || sD.active != s) {
        return 0;
    }
    p = &sD.side[s];
    if (p->pad < 0 || (p->plays > 0 && sD.clock < PORT_DUEL_T_PLAY)) {
        return 0; /* (the computer's side, or the card just played still walking on: keys not read) */
    }
    if (what == 0) {
        return 1;
    }
    if (p->mode != 0) {
        return 0;
    }
    if (what == 3) {
        return p->cursor == p->handN; /* (the Curtain! key chosen) */
    }
    for (h = 0, any = 0; h < p->handN && !any; h++) {
        for (r = 0; r < ROWS && !any; r++) {
            any = portDuelCanPlay(&sD, s, h, r);
        }
    }
    if (!any) {
        return 1; /* (nothing in the hand it can play: no card to walk to, the turn's Curtain is all) */
    }
    if (p->cursor < 0 || p->cursor >= p->handN) {
        return 0;
    }
    for (r = 0; r < ROWS; r++) {
        if (portDuelCanPlay(&sD, s, p->cursor, r)) {
            return 1;
        }
    }
    return 0;
}

int portCardsStageOn(void) {
    /* (no switch since settings merge 5: the old duel is Tattle cards' Classic duels, cards.cpp) */
    const int* classic = portSettingsFind("cards_classic");
    return portLabOn("cards_stage") && (classic == NULL || *classic == 0);
}

int portCardsStageActive(void) {
    return sStage != PORT_DUEL_STAGE_OFF;
}

/* --- a duel begins ------------------------------------------------------------------------------------------- */

/* the duel asked for, kept for a rematch (the results screen's Rematch) */
static int sLastOpp, sLastDeck[PORT_CARDS_DECK], sLastDeckN;
static unsigned long long sLastSeed;
static int sResultsShown, sRematch;

/* the duel's stage, picked once by the game that plays it: the other side's strongest card's area (against a player,
   the deck both play). Another game's player on a build from before the arenas can only show the first stage: that one
   for both */
static int arenaPick(void) {
    if (sD.opponent == PORT_DUEL_PLAYER && portStateSyncPartyRole() == 1 && !portStateSyncPlayerCardArenas(2)) {
        printf("[cards2] arena: player 2's game knows one stage only\n");
        fflush(stdout);
        return 0;
    }
    return portDuelGameArena();
}

/* the state of a new duel (a rematch too) */
static void duelAnew(int opponent, int n, const int* deck, unsigned long long seed) {
    const int host = portStateSyncPartyRole() == 1;
    sEndOwed = 0;
    sOtherGone = 0;
    portDuelSetup(&sD, opponent, n, deck, seed, opponent < PORT_DUEL_PLAYER ? -1 : host ? 2 : 1);
    sVsGuest = opponent == PORT_DUEL_PLAYER && host;
}

void portDuelBegin(int opponent, int deckCount, const int* deck, unsigned long long seed) {
    sLastOpp = opponent;
    sLastDeckN = deckCount < 0 ? 0 : deckCount > PORT_CARDS_DECK ? PORT_CARDS_DECK : deckCount;
    memcpy(sLastDeck, deck, sizeof(int) * (size_t)sLastDeckN);
    sLastSeed = seed;
    sResultsShown = 0;
    sRematch = 0;
    sRemote = 0;
    sDecided = 0;
    duelAnew(opponent, sLastDeckN, sLastDeck, seed);
    sD.arena = (signed char)arenaPick();
    printf("[cards2] duel against %s (%d cards each)\n", portCardsOpponent(opponent), sD.side[0].deckN);
    fflush(stdout);
}

/* --- the show's touches: what each event adds on this screen (never in the state) -------------------- */

/* the rows: from the middle of the stage out (row 0 the inner pair, face to face), the outer ones further back; 58
   apart, so the units (brought to about 40 tall) and the plates under them stand clear of each other */
float portDuelRowX(int side, int row) {
    const float x = 38.0f + 58.0f * (float)row;
    return side == 0 ? -x : x;
}

float portDuelRowZ(int row) {
    /* (closer together on the areas' stages, whose bushes, rocks and railings stand from -11 back) */
    return 24.0f - (sD.arena == 0 ? 30.0f : 16.0f) * (float)row;
}

/* a word or number that pops up: over a unit (world: its point on the stage) or by a duelist's box */
#define POPS 8
#define POP_LIFE 54
typedef struct Pop {
    int on, t, world, side;
    float x, y, z;
    unsigned rgba;
    float size;
    char text[16];
} Pop;
static Pop sPop[POPS];
static int sHpHit[2];     /* frames left of a duelist's box shaking from a hit */
static float sShownHp[2]; /* the HP the box shows, counting down to the real one */
/* the card just played, flying from the hand (or the other's box) to its row */
#define FLY_FRAMES 18
typedef struct Fly {
    int on, t, card, side, row;
} Fly;
static Fly sFly[2];

void portDuelPop(int world, int side, float x, float y, float z, unsigned rgba, float size, const char* text) {
    int i, k = 0;
    for (i = 0; i < POPS; i++) {
        if (!sPop[i].on) {
            k = i;
            break;
        }
        if (sPop[i].t > sPop[k].t) {
            k = i; /* (all up: the oldest goes) */
        }
    }
    memset(&sPop[k], 0, sizeof(sPop[k]));
    sPop[k].on = 1;
    sPop[k].world = world;
    sPop[k].side = side;
    sPop[k].x = x;
    sPop[k].y = y;
    sPop[k].z = z;
    sPop[k].rgba = rgba;
    sPop[k].size = size;
    snprintf(sPop[k].text, sizeof(sPop[k].text), "%s", text);
}

void portDuelFly(int side, int row, int card) {
    sFly[side].on = 1;
    sFly[side].t = 0;
    sFly[side].card = card;
    sFly[side].side = side;
    sFly[side].row = row;
}

void portDuelBoxHit(int side) {
    sHpHit[side] = 26;
}

static void juiceForget(void) {
    memset(sPop, 0, sizeof(sPop));
    memset(sFly, 0, sizeof(sFly));
    sHpHit[0] = sHpHit[1] = 0;
    sShownHp[0] = sShownHp[1] = (float)HP_START;
}

/* --- the 2D: the duelists, the hand, the units' numbers, the banners --------------------------------- */

int localSide(void) {
    if (sRemote) {
        return portStateSyncMe() == 2 ? 1 : -1;
    }
    if (sD.opponent == PORT_DUEL_PLAYER && portStateSyncPartyRole() != 1) {
        return sD.side[sD.active].pad >= 0 ? sD.active : 0; /* (two on one screen: the turn's player's hand) */
    }
    return 0;
}

static const char* sideName(int s) {
    static char sName[2][48];
    if (sD.opponent == PORT_DUEL_PLAYER) {
        if (sRemote || portStateSyncPartyRole() == 1) {
            snprintf(sName[s], sizeof(sName[s]), "%s",
                     portTrGame(s == (sRemote ? 1 : 0) ? "You" : "The other player"));
        } else {
            snprintf(sName[s], sizeof(sName[s]), portTrGame("Player %d"), s + 1);
        }
    } else {
        snprintf(sName[s], sizeof(sName[s]), "%s", portTrGame(s == 0 ? "You" : portCardsOpponent(sD.opponent)));
    }
    return sName[s];
}

static const char* traitHelp(unsigned t) {
    switch (t) {
    case PORT_CARD_TRAIT_SPIKY: return "Spiky: whoever hits it takes 1.";
    case PORT_CARD_TRAIT_SHOCK: return "Shock: whoever hits it takes 1.";
    case PORT_CARD_TRAIT_FLYING: return "Flying: its hit flies over a unit on the ground to the duelist.";
    case PORT_CARD_TRAIT_FIERY: return "Fiery: what it hits burns, 1 a turn for 2 turns.";
    case PORT_CARD_TRAIT_ICY: return "Icy: what it hits freezes and misses its next attack.";
    case PORT_CARD_TRAIT_SLEEPY: return "Sleepy: what it hits falls asleep and misses its next attack.";
    case PORT_CARD_TRAIT_POISON: return "Poison: what it hits loses 1 HP every turn.";
    case PORT_CARD_TRAIT_CHARGE: return "Charge: +1 Attack each turn, +2 at most.";
    case PORT_CARD_TRAIT_FADE: return "Fade: the first hit on it misses.";
    case PORT_CARD_TRAIT_PIERCE: return "Pierce: its hits ignore Defense.";
    case PORT_CARD_TRAIT_BLAST: return "Blast: when it falls, 2 damage to what stands across.";
    }
    return "";
}

/* The look (2.1): a card game's clarity in the game's own pieces.
 *  - Whose is whose: the left is the battle menu's blue, the right a curtain red: the duelists' boxes carry it
 *    as a strip, each unit stands on a plate of it, and the turn's box is the chosen cream with the blue tab
 *    ("Your turn!") hanging under it.
 *  - The three numbers are coloured chips everywhere (a card, a plate, the detail box): Attack red, HP pink,
 *    Defense blue, with the words under them on a card and beside them in the box.
 *  - Star Power is the cards' money: the cost is the Star Power star (the status window's) with its number,
 *    and the box's row of stars is the same star, lit for what is left, the cost of the card pointed at
 *    blinking in it.
 *  - A card's state: a soft green glow when it can be played now, gold and lifted when chosen, grey with a red
 *    cost when it can't (not the SP, or no empty row).
 *  - Curtain! is a big key of its own beside the hand, its button's picture on it, glowing when nothing more
 *    can be played.
 *  - A detail box over the stage for whatever is pointed at: a card's numbers and abilities in words; a unit's
 *    (X, or the mouse over it, or a tap on it) with its Tattle picture and the Tattle Log's words.
 *  - The battle's own hits (the element's spark, the damage star with its number), a paper turn and a puff for
 *    a fall, the played card flying to its row, cards sliding in from the deck, the turn banner opening as the
 *    game's windows do. */

#define CARD_W 100.0f
#define CARD_H 124.0f
#define CARD_LIFT 18.0f
#define CURTAIN_W 136.0f
#define CURTAIN_H 54.0f
#define PANEL_W 228.0f
#define PANEL_H 70.0f
#define PLATE_W 70.0f
#define PLATE_H 26.0f
#define DETAIL_MAX_W 470.0f

/* the numbers' colours: the same on the cards, the plates and the detail box */
#define COL_ATK 0xD8502CFFu
#define COL_HP 0xD83A6EFFu
#define COL_HP_LOW 0x8C1C40FFu
#define COL_DEF 0x3C6CC8FFu
#define COL_NONE 0xA8A8A8FFu
#define COL_GLOW_GOLD 0xFFD040FFu
#define COL_GLOW_GREEN 0x60E060FFu
#define COL_ART 0xE9DFC4FFu

static unsigned sUiFrame; /* (the look's own clock: glows, blinks) */
static int sSteps = 1;    /* frames since the last picture */

/* the side's colour: the left (you) the battle menu's blue, the right a curtain red */
static unsigned sideColour(int s, unsigned char alpha) {
    return (s == 0 ? 0x2F6FD800u : 0xC83C3C00u) | alpha;
}

static float pulse(float speed) {
    return 0.5f + 0.5f * sinf((float)sUiFrame * speed);
}

/* a number in a coloured chip (its middle at y - h / 2) */
static void chip(float x, float y, float w, float h, unsigned rgba, int value, float scale, float alpha) {
    char buf[8];
    portUiFlat(x, y, w, h, portUiFade(rgba, alpha), h / 2.0f);
    snprintf(buf, sizeof(buf), "%d", value);
    portUiText(x + w / 2.0f, y - h / 2.0f + 16.0f * scale, scale, portUiFade(PORT_UI_WHITE, alpha),
               PORT_UI_CENTRE | PORT_UI_EDGE, 0.0f, buf);
}

/* a message's words on one line, its tags and breaks out (trophy_room_aurora.c's) */
static void flatWords(const char* s, char* out, size_t size) {
    size_t n = 0;
    out[0] = '\0';
    if (s == NULL || size == 0) {
        return;
    }
    for (; *s != '\0' && n + 1 < size; s++) {
        char c = *s;
        if (c == '<') {
            while (*s != '\0' && *s != '>') {
                s++;
            }
            if (*s == '\0') {
                break;
            }
            c = ' ';
        } else if (c == '\n' || c == '\r') {
            c = ' ';
        }
        if (c == ' ' && (n == 0 || out[n - 1] == ' ')) {
            continue;
        }
        out[n++] = c;
    }
    while (n > 0 && out[n - 1] == ' ') {
        n--;
    }
    out[n] = '\0';
}

/* the Tattle Log's words on the card's kind, cut to whole sentences in 3 lines at most (the game's language) */
static const char* tattleWords(int card, float width) {
    static char sWords[PORT_PM64_TATTLE_MAX];
    static int sCard = -1;
    static float sWidth;
    static unsigned sKey; /* the language of the game and the menus, and the linked ROM */
    char said[PORT_PM64_TATTLE_MAX];
    const unsigned key = portDuelGameTattleKey();
    if (card == sCard && width == sWidth && key == sKey) {
        return sWords;
    }
    sCard = card;
    sWidth = width;
    sKey = key;
    sWords[0] = '\0';
    said[0] = '\0';
    portDuelGameTattle(card, said, (int)sizeof(said));
    flatWords(said, sWords, sizeof(sWords));
    while (sWords[0] != '\0' && portUiTextLines(0.5f, width, sWords) > 3) {
        int n = (int)strlen(sWords) - 2, cut = -1;
        for (; n > 0 && cut < 0; n--) {
            if ((sWords[n] == '.' || sWords[n] == '!' || sWords[n] == '?') && sWords[n + 1] == ' ' &&
                !(sWords[n] == '.' && portUiDotInSentence(sWords, sWords + n))) { /* (not at "Huff N.") */
                cut = n + 1;
            }
        }
        if (cut > 0) {
            sWords[cut] = '\0';
        } else {
            sWords[0] = '\0'; /* (one sentence too long for the box: none) */
        }
    }
    return sWords;
}

static void rowPoint(int side, int row, float* x, float* y) {
    portDuelGameScreen(portDuelRowX(side, row), 0.0f, portDuelRowZ(row), x, y);
}

/* the unit standing in a row, NULL none shown */
static const PortDuelActor* actorAt(int side, int row) {
    static PortDuelActor sActor;
    return portDuelGameActor(side, row, &sActor) ? &sActor : NULL;
}

/* --- a card ------------------------------------------------------------------------------------------ */

enum { CS_PLAIN, CS_PLAYABLE, CS_POOR };

/* a card: the game's window; its art (the Tattle picture) across the top, the cost (the star with its number)
   over the art's corner and the abilities' icons over the other; the name; Attack, HP and Defense as chips
   with their words under */
static void cardDraw(int card, float x, float y, int state, int chosen, float alpha) {
    const PortCardStats c = portCardStats(card);
    const unsigned t = portCardTraits(card);
    const int cost = portDuelCost(card);
    const int poor = state == CS_POOR;
    static const char* const kWord[3] = {"ATK", "HP", "DEF"};
    char buf[16];
    int i, k = 0;
    if (alpha <= 0.0f) {
        return;
    }
    if (chosen || state == CS_PLAYABLE) {
        const float g = chosen ? 6.0f : 4.0f;
        portUiFlat(x - g, y + g, CARD_W + 2.0f * g, CARD_H + 2.0f * g,
                   portUiFade(chosen ? COL_GLOW_GOLD : COL_GLOW_GREEN,
                              alpha * (chosen ? 0.95f : 0.35f + 0.35f * pulse(0.12f))),
                   16.0f);
    }
    portUiWindow(x, y, CARD_W, CARD_H, portUiFade(poor ? 0xBEBEBEFFu : PORT_UI_WHITE, alpha), 1.0f, 0.0f);
    /* the art */
    portUiFlat(x + 6.0f, y - 6.0f, CARD_W - 12.0f, 60.0f, portUiFade(COL_ART, alpha), 6.0f);
    portDuelGamePicture(card, x + 6.0f, y - 6.0f, CARD_W - 12.0f, 60.0f,
                        (unsigned char)(alpha * (poor ? 128.0f : 255.0f)));
    /* the cost */
    portDuelGameStar(x + 15.0f, y - 15.0f, 0.8f, !poor, (unsigned char)(alpha * 255.0f));
    snprintf(buf, sizeof(buf), "%d", cost);
    portUiText(x + 15.0f, y - 15.0f + 16.0f * 0.62f, 0.62f, portUiFade(poor ? 0xFF6060FFu : PORT_UI_WHITE, alpha),
               PORT_UI_CENTRE | PORT_UI_EDGE, 0.0f, buf);
    /* the abilities: their icons on white discs over the art's other corner */
    for (i = 0; i < 16; i++) {
        if (t & (1u << i)) {
            const float cx = x + CARD_W - 16.0f - 22.0f * (float)k, cy = y - 16.0f;
            portUiFlat(cx - 11.0f, cy + 11.0f, 22.0f, 22.0f, portUiFade(0xFFFFFFE0u, alpha), 11.0f);
            portDuelGameIcon(cx, cy, 1u << i, 0.36f);
            k++;
        }
    }
    /* the name */
    portUiText(x + CARD_W / 2.0f, y - 69.0f, 0.5f, portUiFade(PORT_UI_INK, alpha), PORT_UI_CENTRE | PORT_UI_SQUEEZE,
               CARD_W - 10.0f, portCardsName(card));
    /* Attack, HP, Defense */
    {
        const int v[3] = {c.atk, c.hp, c.def};
        const unsigned col[3] = {COL_ATK, COL_HP, c.def > 0 ? COL_DEF : COL_NONE};
        for (i = 0; i < 3; i++) {
            const float cx = x + 6.0f + 30.0f * (float)i;
            chip(cx, y - 87.0f, 28.0f, 18.0f, col[i], v[i], 0.55f, alpha);
            portUiText(cx + 14.0f, y - 106.0f, 0.5f, portUiFade(PORT_UI_HEAD, alpha), PORT_UI_CENTRE | PORT_UI_SQUEEZE,
                       30.0f, portTrGame(kWord[i]));
        }
    }
}

/* --- the hand and Curtain! ------------------------------------------------------------------------------ */

/* the hand's layout: card i's top left (before it lifts), and Curtain!'s key */
static float sHandX0, sHandStep, sHandY, sHandRight, sCurtainX, sCurtainY;

static void handLayout(const Side* p) {
    const float edge = portUiSafeHalfWidth();
    const float bottom = portUiSafeBottom();
    const int n = p->handN > 0 ? p->handN : 1;
    float room;
    sCurtainX = edge - 14.0f - CURTAIN_W;
    sCurtainY = bottom + 6.0f + (CARD_H + CURTAIN_H) / 2.0f; /* (its middle at the hand's) */
    sHandX0 = -edge + 14.0f;
    sHandY = bottom + 6.0f + CARD_H;
    sHandRight = sCurtainX - 10.0f;
    if (portUiTouchOn()) {
        /* (a phone's controls: the key moves off them, up over the hand if it must, and the hand gives way) */
        sCurtainX += portUiTouchShiftX(sCurtainX, sCurtainY, CURTAIN_W, CURTAIN_H);
        sCurtainY += portUiTouchLift(sCurtainX, sCurtainY, CURTAIN_W, CURTAIN_H);
        sHandRight = sCurtainY - CURTAIN_H > sHandY + CARD_LIFT ? edge - 14.0f : sCurtainX - 10.0f;
        room = portUiTouchRight(sHandX0, sHandY, sHandRight - sHandX0, CARD_H);
        sHandRight = room < sHandRight ? room : sHandRight;
    }
    room = sHandRight - sHandX0;
    sHandStep = CARD_W + 6.0f;
    if (sHandStep * (float)n - 6.0f > room) {
        sHandStep = (room - CARD_W) / (float)(n > 1 ? n - 1 : 1); /* (the cards overlap, fanned) */
    }
}

/* where each card of the hand is drawn: it slides to its place (a card drawn from the deck in from the right, the
   rest closing up after a play) and the chosen one lifts */
static float sCardX[HAND_MAX], sCardLift[HAND_MAX];
static short sCardId[HAND_MAX];
static int sCardN = -1, sCardOwner = -1;

static void handAnim(const Side* p, int owner, int focus) {
    float nx[HAND_MAX], nl[HAND_MAX];
    int used[HAND_MAX];
    const int fresh = owner != sCardOwner || sCardN < 0;
    int i, j, arrived = 0;
    memset(used, 0, sizeof(used));
    for (i = 0; i < p->handN; i++) {
        const float tx = sHandX0 + sHandStep * (float)i;
        int found = -1;
        for (j = 0; !fresh && j < sCardN && found < 0; j++) {
            if (!used[j] && sCardId[j] == p->hand[i]) {
                found = j;
            }
        }
        if (found >= 0) {
            used[found] = 1;
            nx[i] = sCardX[found];
            nl[i] = sCardLift[found];
        } else {
            nx[i] = fresh ? tx : portUiSafeHalfWidth() + 24.0f;
            nl[i] = 0.0f;
            arrived |= !fresh;
        }
        for (j = 0; j < sSteps; j++) {
            nx[i] += (tx - nx[i]) * 0.25f;
            nl[i] += ((i == focus ? CARD_LIFT : 0.0f) - nl[i]) * 0.35f;
        }
    }
    for (i = 0; i < p->handN; i++) {
        sCardX[i] = nx[i];
        sCardLift[i] = nl[i];
        sCardId[i] = p->hand[i];
    }
    sCardN = p->handN;
    sCardOwner = owner;
    if (arrived) {
        portDuelGameCardSound();
    }
}

/* Curtain!: a big key of the game's beside the hand, a curtain's red at its sides, the button's picture, the
   word and what it does; it glows when nothing more can be played */
static void curtainDraw(int mine, int chosen, int nothingLeft) {
    const unsigned char a = mine ? 0xFF : 0x88;
    const float fa = (float)a / 255.0f;
    if (mine && (chosen || nothingLeft)) {
        portUiFlat(sCurtainX - 5.0f, sCurtainY + 5.0f, CURTAIN_W + 10.0f, CURTAIN_H + 10.0f,
                   portUiFade(COL_GLOW_GOLD, chosen ? 0.95f : 0.4f + 0.5f * pulse(0.15f)), 16.0f);
    }
    portUiKey(sCurtainX, sCurtainY, CURTAIN_W, CURTAIN_H, mine && chosen, a);
    portUiFlat(sCurtainX + 5.0f, sCurtainY - 5.0f, 9.0f, CURTAIN_H - 10.0f, portUiFade(0xC03030FFu, fa), 4.0f);
    portUiFlat(sCurtainX + CURTAIN_W - 14.0f, sCurtainY - 5.0f, 9.0f, CURTAIN_H - 10.0f,
               portUiFade(0xC03030FFu, fa), 4.0f);
    portUiText(sCurtainX + CURTAIN_W / 2.0f, sCurtainY - 6.0f, 0.7f, mine ? PORT_UI_INK : PORT_UI_GREY,
               PORT_UI_CENTRE | PORT_UI_SQUEEZE, CURTAIN_W - 34.0f, portTrGame("Curtain!"));
    {
        char line[96];
        snprintf(line, sizeof(line), "{Y} %s", portTrGame("End turn"));
        portUiText(sCurtainX + CURTAIN_W / 2.0f, sCurtainY - 30.0f, 0.5f, mine ? PORT_UI_HEAD : PORT_UI_GREY,
                   PORT_UI_CENTRE | PORT_UI_SQUEEZE, CURTAIN_W - 34.0f, line);
    }
}

/* --- the duelists' boxes ------------------------------------------------------------------------------ */

/* each box's width: PANEL_W, wider toward the middle (up to 40 short of it) when its name and Deck/Hand need it,
   so a long name ("Habitue du Quartier Ouest") keeps its size instead of squeezing */
static float sPanelW[2] = {PANEL_W, PANEL_W};

static void panelBox(int s, float* x, float* y) {
    const float edge = portUiSafeHalfWidth();
    *x = s == 0 ? -edge + 14.0f : edge - 14.0f - sPanelW[s];
    *y = portUiSafeTop() - 18.0f;
}

static void panelFit(int s, float right) {
    const float most = portUiSafeHalfWidth() - 14.0f - 40.0f;
    float w = 18.0f + portUiTextWidth(sideName(s), 0.55f) + 18.0f + right + 4.0f;
    w = w < PANEL_W ? PANEL_W : w;
    sPanelW[s] = w > most ? (most > PANEL_W ? most : PANEL_W) : w;
}

/* a duelist's box: the side's strip, the name, the deck (and the other's hand), HP (the heart, the number, a
   bar) and Star Power as the stars (cost: the stars a card pointed at would spend, blinking) */
static void duelistPanel(int s, int me, int cost) {
    const Side* p = &sD.side[s];
    const int active = s == sD.active && sD.phase != PORT_DUEL_OVER && sD.phase != PORT_DUEL_INTRO && sD.phase != PORT_DUEL_OFF;
    char buf[64];
    float x, y, right, pw;
    int i;
    /* the deck (and, for the other side, its hand), right; the name, left, in what is left */
    snprintf(buf, sizeof(buf), portTrGame("Deck %d"), p->deckN - p->deckAt);
    if (s != me) {
        char more[32];
        snprintf(more, sizeof(more), portTrGame("Hand %d"), p->handN);
        snprintf(buf + strlen(buf), sizeof(buf) - strlen(buf), "  %s", more);
    }
    right = portUiTextWidth(buf, 0.5f);
    panelFit(s, right);
    pw = sPanelW[s];
    panelBox(s, &x, &y);
    if (sHpHit[s] > 0) {
        x += 4.0f * sinf((float)sHpHit[s] * 1.9f) * (float)sHpHit[s] / 26.0f;
        sHpHit[s] = sHpHit[s] > sSteps ? sHpHit[s] - sSteps : 0;
    }
    if ((float)p->hp >= sShownHp[s]) {
        sShownHp[s] = (float)p->hp;
    } else {
        sShownHp[s] -= 0.15f * (float)sSteps;
        sShownHp[s] = sShownHp[s] < (float)p->hp ? (float)p->hp : sShownHp[s];
    }
    portUiWindowKind(PORT_UI_WIN_BATTLE, x, y, pw, PANEL_H, active ? PORT_UI_CHOSEN : PORT_UI_WHITE, 1.0f);
    if (sHpHit[s] > 0) {
        portUiFlat(x, y, pw, PANEL_H, portUiFade(0xFF3030FFu, 0.35f * (float)sHpHit[s] / 26.0f), 10.0f);
    }
    portUiFlat(x + 6.0f, y - 7.0f, 6.0f, PANEL_H - 14.0f, sideColour(s, 0xFF), 3.0f);
    portUiText(x + pw - 10.0f, y - 7.0f, 0.5f, PORT_UI_HEAD, PORT_UI_RIGHT, 0.0f, buf);
    portUiText(x + 18.0f, y - 5.0f, 0.55f, active ? PORT_UI_BLUE : PORT_UI_HEAD, PORT_UI_LEFT | PORT_UI_SQUEEZE,
               pw - 36.0f - right, sideName(s));
    /* HP */
    portDuelGameHeart(x + 30.0f, y - 44.0f, 0.62f);
    snprintf(buf, sizeof(buf), "%d", (int)(sShownHp[s] + 0.99f));
    portUiText(x + 46.0f, y - 44.0f + 16.0f * 0.8f, 0.8f, p->hp <= 3 ? PORT_UI_RED : PORT_UI_INK, PORT_UI_LEFT, 0.0f,
               buf);
    portUiBar(x + 76.0f, y - 40.0f, 54.0f, sShownHp[s] / (float)HP_START, 0xE04040FFu, HP_START / 2, 1.0f);
    /* Star Power */
    for (i = 0; i < SP_MAX; i++) {
        const float sx = x + pw - 22.0f - 18.0f * (float)(SP_MAX - 1 - i);
        const int lit = i < p->sp;
        const int spend = lit && cost > 0 && i >= p->sp - cost;
        unsigned char al = lit ? 0xFF : i < p->spMax ? 0xB0 : 0x48;
        if (spend) {
            al = (unsigned char)(90.0f + 165.0f * pulse(0.25f));
        }
        portDuelGameStar(sx, y - 44.0f, 0.55f, lit, al);
    }
    (void)active; /* (its tab: turnTab, after the flying card) */
}

/* the turn's tab under the active box, drawn after the card flying from that box (over it, never under it) */
static void turnTab(int me) {
    const int s = sD.active;
    const char* tab;
    float x, y;
    if (s < 0 || s > 1 || sD.phase == PORT_DUEL_OVER || sD.phase == PORT_DUEL_INTRO || sD.phase == PORT_DUEL_OFF) {
        return;
    }
    panelBox(s, &x, &y);
    if (sHpHit[s] > 0) {
        x += 4.0f * sinf((float)sHpHit[s] * 1.9f) * (float)sHpHit[s] / 26.0f;
    }
    tab = portTrGame(s == me ? "Your turn!" : "Their turn");
    portUiTitleTab(x + sPanelW[s] / 2.0f, y - PANEL_H + 14.0f, portUiTextWidth(tab, 0.6f) + 40.0f, tab, 0xFF);
}

/* --- the stage's plates -------------------------------------------------------------------------------- */

static int sHoverSlot = -1; /* the stage's unit under the mouse (side * ROWS + row), -1 none */
static int sLook, sLookAt;  /* X (or a tap on a unit): looking at the stage's units, at that one */

/* under each row's spot on the stage, a plate of its side's colour: an empty row's number, or the unit's Attack
   and HP chips with its statuses over them; the rows a picked card can go to glow (the hand's at the chosen one,
   the other side's across from it red), as do the rows attacking now and the unit looked at */
static void stageMarks(int me, float floorMin, const Side* picking) {
    char buf[8];
    int s, r;
    for (s = 0; s < 2; s++) {
        for (r = 0; r < ROWS; r++) {
            const Unit* u = &sD.side[s].rows[r];
            const PortDuelActor* a = actorAt(s, r);
            const int slot = s * ROWS + r;
            const int focus = (sLook && sLookAt == slot) || (!sLook && sHoverSlot == slot);
            const int attacking = sD.phase == PORT_DUEL_ATTACK && sD.step == r && sD.step < ROWS;
            const int across = picking != NULL && s != me && picking->row == r;
            float x, y, top, al;
            rowPoint(s, r, &x, &y);
            top = y - 6.0f;
            if (top - PLATE_H < floorMin) {
                top = floorMin + PLATE_H;
            }
            if (across) {
                portUiFlat(x - PLATE_W / 2.0f - 6.0f, top + 6.0f, PLATE_W + 12.0f, PLATE_H + 12.0f,
                           portUiFade(0xFF6040FFu, 0.45f + 0.35f * pulse(0.15f)), 14.0f);
            }
            if (u->card <= 0) {
                const int pick = picking != NULL && s == me;
                const int cur = pick && picking->row == r;
                if (cur) {
                    portUiFlat(x - 34.0f, top + 5.0f, 68.0f, 28.0f, portUiFade(COL_GLOW_GOLD, 0.95f), 14.0f);
                    portUiCursor(x - 34.0f - 26.0f, top - 9.0f);
                }
                portUiFlat(x - 26.0f, top, 52.0f, 18.0f,
                           sideColour(s, (unsigned char)(pick ? 0x70 + (int)(0x70 * pulse(0.15f)) : 0x50)), 9.0f);
                snprintf(buf, sizeof(buf), "%d", r + 1);
                portUiText(x, top - 9.0f + 16.0f * 0.5f, 0.5f, portUiFade(PORT_UI_WHITE, pick ? 1.0f : 0.6f),
                           PORT_UI_CENTRE | PORT_UI_EDGE, 0.0f, buf);
                continue;
            }
            al = a != NULL ? a->alpha : 1.0f;
            if (focus || attacking) {
                portUiFlat(x - PLATE_W / 2.0f - 5.0f, top + 5.0f, PLATE_W + 10.0f, PLATE_H + 10.0f,
                           portUiFade(focus ? COL_GLOW_GOLD : 0xFFFFFFFFu, focus ? 0.95f : 0.45f + 0.4f * pulse(0.3f)),
                           14.0f);
            }
            portUiFlat(x - PLATE_W / 2.0f, top, PLATE_W, PLATE_H, sideColour(s, (unsigned char)(0xF0 * al)), 11.0f);
            chip(x - 31.0f, top - 4.0f, 30.0f, 18.0f, COL_ATK, u->atk + u->charge, 0.55f, al);
            chip(x + 1.0f, top - 4.0f, 30.0f, 18.0f, u->hp * 2 <= u->maxHp ? COL_HP_LOW : COL_HP, u->hp, 0.55f, al);
            /* its statuses over the plate: Defense, just on stage (can't attack yet), burning, poisoned, asleep */
            {
                float ix = x - PLATE_W / 2.0f + 8.0f;
                const float iy = top + 10.0f;
                if (u->def > 0) {
                    portDuelGameIcon(ix, iy, PORT_DUEL_ICON_DEFENSE, 0.3f);
                    snprintf(buf, sizeof(buf), "%d", u->def);
                    portUiText(ix + 9.0f, iy + 8.0f, 0.5f, portUiFade(PORT_UI_WHITE, al), PORT_UI_LEFT | PORT_UI_EDGE, 0.0f,
                               buf);
                    ix += 24.0f;
                }
                if (u->fresh) {
                    portDuelGameIcon(ix, iy, PORT_DUEL_ICON_FRESH, 0.3f);
                    ix += 16.0f;
                }
                if (u->burn > 0) {
                    portDuelGameIcon(ix, iy, PORT_CARD_TRAIT_FIERY, 0.3f);
                    ix += 16.0f;
                }
                if (u->poison > 0) {
                    portDuelGameIcon(ix, iy, PORT_CARD_TRAIT_POISON, 0.3f);
                    ix += 16.0f;
                }
                if (u->stun > 0) {
                    portDuelGameIcon(ix, iy, PORT_CARD_TRAIT_SLEEPY, 0.3f);
                }
            }
            if (focus) {
                portUiCursor(x - PLATE_W / 2.0f - 30.0f, top - PLATE_H / 2.0f);
            }
        }
    }
}

/* --- pops, the card in flight, banners, the detail box -------------------------------------------------- */

static void popsDraw(void) {
    int i;
    for (i = 0; i < POPS; i++) {
        Pop* p = &sPop[i];
        float x, y, sc, al;
        if (!p->on) {
            continue;
        }
        if ((p->t += sSteps) > POP_LIFE) {
            p->on = 0;
            continue;
        }
        if (p->world) {
            portDuelGameScreen(p->x, p->y, p->z, &x, &y);
            y += 0.5f * (float)p->t;
        } else {
            panelBox(p->side, &x, &y);
            x += sPanelW[p->side] / 2.0f;
            y -= PANEL_H + 18.0f - 0.3f * (float)p->t;
        }
        sc = p->size * (p->t < 8 ? 1.0f + 0.6f * (1.0f - (float)p->t / 8.0f) : 1.0f);
        al = p->t > POP_LIFE - 12 ? (float)(POP_LIFE - p->t) / 12.0f : 1.0f;
        portUiText(x, y + 16.0f * sc, sc, portUiFade(p->rgba, al), PORT_UI_CENTRE | PORT_UI_EDGE, 0.0f, p->text);
    }
}

/* the card just played flies from the hand (the other side's: from its box) to its row, shrinking, turning */
static void flyDraw(int me) {
    int k;
    for (k = 0; k < 2; k++) {
        Fly* f = &sFly[k];
        float sx, sy, ex, ey, p, e, cx, cy, sc, w, h, bx, by;
        if (!f->on) {
            continue;
        }
        if ((f->t += sSteps) > FLY_FRAMES) {
            f->on = 0;
            continue;
        }
        if (f->side == me) {
            sx = (sHandX0 + sHandRight) / 2.0f;
            sy = sHandY - CARD_H / 2.0f + CARD_LIFT;
        } else {
            panelBox(f->side, &sx, &sy);
            sx += sPanelW[f->side] / 2.0f;
            sy -= PANEL_H;
        }
        rowPoint(f->side, f->row, &ex, &ey);
        ey += 30.0f;
        p = (float)f->t / (float)FLY_FRAMES;
        e = 1.0f - (1.0f - p) * (1.0f - p);
        cx = sx + (ex - sx) * e;
        cy = sy + (ey - sy) * e + 50.0f * sinf(3.14159265f * p);
        sc = 1.0f - 0.7f * e;
        w = CARD_W * sc * (p > 0.6f ? fabsf(cosf((p - 0.6f) / 0.4f * 1.5707963f)) : 1.0f); /* (it turns edge-on) */
        h = CARD_H * sc;
        bx = cx - w / 2.0f;
        by = cy + h / 2.0f;
        if (w < 4.0f) {
            continue;
        }
        portUiWindow(bx, by, w, h, PORT_UI_WHITE, 1.0f, 0.0f);
        portDuelGamePicture(f->card, bx + 6.0f * sc, by - 6.0f * sc, w - 12.0f * sc, 60.0f * sc, 0xFF);
    }
}

/* a banner over the stage, opening and closing as the game's windows; side >= 0: its colour at both ends */
static void banner(const char* text, int side, int age, int closing, float y) {
    const float sc = 0.9f;
    const float w = portUiTextWidth(text, sc) + 64.0f, h = 46.0f;
    if (!portUiOpenStill(age, closing)) {
        /* (opening or closing: its words fade with it, never an empty window) */
        const float open = portUiOpenScale(age, closing);
        portUiWindow(-w / 2.0f, y, w, h, PORT_UI_WHITE, open, portUiOpenTurn(age, closing));
        if (open > 0.3f) {
            portUiText(0.0f, y - 8.0f, sc,
                       portUiFade(side == 0 ? PORT_UI_BLUE : side == 1 ? PORT_UI_RED : PORT_UI_INK,
                                  (open - 0.3f) / 0.7f),
                       PORT_UI_CENTRE, 0.0f, text);
        }
        return;
    }
    portUiWindow(-w / 2.0f, y, w, h, PORT_UI_WHITE, 1.0f, 0.0f);
    if (side >= 0) {
        portUiFlat(-w / 2.0f + 9.0f, y - 9.0f, 9.0f, h - 18.0f, sideColour(side, 0xFF), 4.0f);
        portUiFlat(w / 2.0f - 18.0f, y - 9.0f, 9.0f, h - 18.0f, sideColour(side, 0xFF), 4.0f);
    }
    portUiText(0.0f, y - 8.0f, sc, side == 0 ? PORT_UI_BLUE : side == 1 ? PORT_UI_RED : PORT_UI_INK, PORT_UI_CENTRE,
               0.0f, text);
}

static float detailTop(void) {
    return portUiSafeTop() - 18.0f - PANEL_H - 24.0f;
}

static float detailWidth(void) {
    const float w = 2.0f * portUiSafeHalfWidth() - 28.0f;
    return w < DETAIL_MAX_W ? w : DETAIL_MAX_W;
}

/* one line of help in the detail box's place */
static void help(const char* text) {
    const float w = detailWidth();
    const int lines = portUiTextLines(0.5f, w - 24.0f, text);
    const float h = 14.0f + 13.0f * (float)lines;
    const float y = detailTop();
    portUiWindowKind(PORT_UI_WIN_BATTLE, -w / 2.0f, y, w, h, PORT_UI_WHITE, 1.0f);
    portUiText(0.0f, y - 6.0f, 0.5f, PORT_UI_INK, PORT_UI_CENTRE, w - 24.0f, text);
}

/* The detail box: a card's (or a unit's: u) name and cost, its numbers in chips with their words, each ability's
   icon and words, and (full: a unit looked at) its Tattle picture and the Tattle Log's words; extra (a warning, who
   stands across) and the keys' hint under them. */
static void detailBox(int card, const Unit* u, int side, int full, const char* extra, unsigned extraRgba,
                      const char* hint) {
    static const char* const kWord[3] = {"ATK", "HP", "DEF"};
    const float w = detailWidth();
    const float x = -w / 2.0f, y = detailTop();
    const unsigned t = portCardTraits(card);
    const PortCardStats c = portCardStats(card);
    const float tx = x + (full ? 98.0f : 20.0f);
    const float tw = x + w - 14.0f - tx;
    const char* words = full ? tattleWords(card, tw) : "";
    const char* fresh = u != NULL && u->fresh ? portTrGame("Just on stage: it attacks from the next turn.") : NULL;
    float h = 12.0f + 26.0f + 24.0f, ly;
    char buf[16];
    int i, n;
    for (i = 0; i < 16; i++) {
        if (t & (1u << i)) {
            h += 13.0f * (float)portUiTextLines(0.5f, tw - 24.0f, portTrGame(traitHelp(1u << i))) + 3.0f;
        }
    }
    h += t == 0 ? 16.0f : 0.0f;
    h += fresh != NULL ? 13.0f * (float)portUiTextLines(0.5f, tw, fresh) + 3.0f : 0.0f;
    h += extra != NULL ? 13.0f * (float)portUiTextLines(0.5f, tw, extra) + 3.0f : 0.0f;
    h += words[0] != '\0' ? 13.0f * (float)portUiTextLines(0.5f, tw, words) + 5.0f : 0.0f;
    h += hint != NULL ? 13.0f * (float)portUiTextLines(0.5f, w - 24.0f, hint) + 6.0f : 0.0f;
    if (full && h < 96.0f) {
        h = 96.0f;
    }
    portUiWindowKind(PORT_UI_WIN_BATTLE, x, y, w, h, PORT_UI_WHITE, 1.0f);
    portUiFlat(x + 6.0f, y - 7.0f, 6.0f, h - 14.0f, sideColour(side, 0xFF), 3.0f);
    if (full) {
        portUiFlat(x + 18.0f, y - 10.0f, 74.0f, 74.0f, COL_ART, 8.0f);
        portDuelGamePicture(card, x + 20.0f, y - 12.0f, 70.0f, 70.0f, 0xFF);
    }
    ly = y - 6.0f;
    portUiText(tx, ly, 0.62f, PORT_UI_INK, PORT_UI_LEFT | PORT_UI_SQUEEZE, tw - 44.0f, portCardsName(card));
    portDuelGameStar(x + w - 28.0f, ly - 12.0f, 0.7f, 1, 0xFF);
    snprintf(buf, sizeof(buf), "%d", portDuelCost(card));
    portUiText(x + w - 28.0f, ly - 12.0f + 16.0f * 0.6f, 0.6f, PORT_UI_WHITE, PORT_UI_CENTRE | PORT_UI_EDGE, 0.0f, buf);
    ly -= 26.0f;
    {
        const int v[3] = {u != NULL ? u->atk + u->charge : c.atk, u != NULL ? u->hp : c.hp, u != NULL ? u->def : c.def};
        const unsigned col[3] = {COL_ATK, u != NULL && u->hp * 2 <= u->maxHp ? COL_HP_LOW : COL_HP,
                                 v[2] > 0 ? COL_DEF : COL_NONE};
        for (i = 0; i < 3; i++) {
            const float cx = tx + 92.0f * (float)i;
            chip(cx, ly, 30.0f, 18.0f, col[i], v[i], 0.55f, 1.0f);
            portUiText(cx + 35.0f, ly - 9.0f + 16.0f * 0.5f, 0.5f, PORT_UI_HEAD, PORT_UI_LEFT | PORT_UI_SQUEEZE, 54.0f,
                       portTrGame(kWord[i]));
        }
    }
    ly -= 24.0f;
    for (i = 0; i < 16; i++) {
        if (t & (1u << i)) {
            portDuelGameIcon(tx + 8.0f, ly - 7.0f, 1u << i, 0.32f);
            n = portUiText(tx + 22.0f, ly, 0.5f, PORT_UI_INK, PORT_UI_LEFT, tw - 24.0f, portTrGame(traitHelp(1u << i)));
            ly -= 13.0f * (float)n + 3.0f;
        }
    }
    if (t == 0) {
        portUiText(tx, ly, 0.5f, PORT_UI_DIM, PORT_UI_LEFT, tw, portTrGame("No ability: plain numbers."));
        ly -= 16.0f;
    }
    if (fresh != NULL) {
        n = portUiText(tx, ly, 0.5f, PORT_UI_GOLD, PORT_UI_LEFT, tw, fresh);
        ly -= 13.0f * (float)n + 3.0f;
    }
    if (extra != NULL) {
        n = portUiText(tx, ly, 0.5f, extraRgba, PORT_UI_LEFT, tw, extra);
        ly -= 13.0f * (float)n + 3.0f;
    }
    if (words[0] != '\0') {
        portUiText(tx, ly - 2.0f, 0.5f, PORT_UI_DIM, PORT_UI_LEFT, tw, words);
    }
    if (hint != NULL) {
        const int hl = portUiTextLines(0.5f, w - 24.0f, hint);
        portUiText(0.0f, y - h + 6.0f + 13.0f * (float)hl, 0.5f, PORT_UI_HEAD, PORT_UI_CENTRE, w - 24.0f, hint);
    }
}

/* --- the frame's 2D ------------------------------------------------------------------------------------- */

static int anyPlayable(const Side* p, int s) {
    int h, r;
    for (h = 0; h < p->handN; h++) {
        for (r = 0; r < ROWS; r++) {
            if (portDuelCanPlay(&sD, s, h, r)) {
                return 1;
            }
        }
    }
    return 0;
}

static int hasEmptyRow(const Side* p) {
    int r;
    for (r = 0; r < ROWS; r++) {
        if (p->rows[r].card <= 0) {
            return 1;
        }
    }
    return 0;
}

void portDuelDraw(int steps) {
    static int sLastPhase, sAttackAge;
    const int me = localSide();
    const Side* hand = me >= 0 ? &sD.side[me] : NULL;
    const int handShown = hand != NULL && sD.phase != PORT_DUEL_OVER && sD.phase != PORT_DUEL_INTRO;
    const int mine = hand != NULL && sD.active == me && sD.phase == PORT_DUEL_MAIN && hand->pad >= 0;
    const int focus = mine && hand->cursor < hand->handN ? hand->cursor : -1;
    int bannerUp = 0, cost = 0, i;
    char buf[160];
    sSteps = steps > 0 ? steps : 0;
    if (sD.phase == PORT_DUEL_OFF) {
        sLastPhase = PORT_DUEL_OFF;
        return;
    }
    sAttackAge = sD.phase == PORT_DUEL_ATTACK && sLastPhase != PORT_DUEL_ATTACK ? 0 : sAttackAge + sSteps;
    sLastPhase = sD.phase;
    if (hand != NULL) {
        handLayout(hand);
    }
    if (focus >= 0 && portDuelCost(hand->hand[focus]) <= hand->sp) {
        cost = portDuelCost(hand->hand[focus]);
    }
    duelistPanel(0, me, me == 0 ? cost : 0);
    duelistPanel(1, me, me == 1 ? cost : 0);
    stageMarks(me < 0 ? 0 : me, handShown ? sHandY + 4.0f : -1000.0f, mine && hand->mode == 1 ? hand : NULL);
    popsDraw();
    /* the banners */
    if (sD.phase == PORT_DUEL_INTRO) {
        snprintf(buf, sizeof(buf), portTrGame("Tattle cards: %s"), portTrGame(portCardsOpponent(sD.opponent)));
        banner(buf, -1, sD.clock, sD.clock > PORT_DUEL_T_INTRO - 8, 112.0f);
        bannerUp = 1;
    } else if (sD.phase == PORT_DUEL_START) {
        const int closing = sD.clock > PORT_DUEL_T_START - 8;
        const int age = closing ? sD.clock - (PORT_DUEL_T_START - 8) : sD.clock;
        if (sD.side[sD.active].pad >= 0 && sD.active == me) {
            snprintf(buf, sizeof(buf), portTrGame("Turn %d: your turn"), sD.side[sD.active].turns);
        } else {
            snprintf(buf, sizeof(buf), portTrGame("Turn %d: %s"), sD.side[sD.active].turns, sideName(sD.active));
        }
        banner(buf, sD.active, age, closing, 112.0f);
        if (sD.side[sD.active].turns >= LAST_TURN) {
            banner(portTrGame("Last turn!"), -1, age, closing, 60.0f);
        }
        bannerUp = 1;
    } else if (sD.phase == PORT_DUEL_ATTACK && sAttackAge < 34) {
        const int closing = sAttackAge > 26;
        banner(portTrGame("Curtain!"), sD.active, closing ? sAttackAge - 26 : sAttackAge, closing, 112.0f);
        bannerUp = 1;
    } else if (sD.phase == PORT_DUEL_OVER) {
        if (sD.winner < 0) {
            snprintf(buf, sizeof(buf), "%s", portTrGame("The duel is a draw."));
        } else if (sD.opponent == PORT_DUEL_PLAYER && !sRemote && portStateSyncPartyRole() != 1) {
            snprintf(buf, sizeof(buf), portTrGame("Player %d wins the duel!"), sD.winner + 1);
        } else {
            snprintf(buf, sizeof(buf), "%s", portTrGame(sD.winner == (sRemote ? 1 : 0) ? "You win the duel!"
                                                                                          : "You lose the duel."));
        }
        banner(buf, sD.winner, sD.clock, 0, 112.0f);
        bannerUp = 1;
    }
    /* the detail box: a unit looked at (X, a tap), the one under the mouse, else the hand's choice */
    if (!bannerUp) {
        const int slot = sLook ? sLookAt : sHoverSlot;
        if (slot >= 0 && sD.side[slot / ROWS].rows[slot % ROWS].card > 0) {
            const Unit* u = &sD.side[slot / ROWS].rows[slot % ROWS];
            detailBox(u->card, u, slot / ROWS, 1, NULL, 0,
                      sLook ? portTrGame("Left and right: another unit. {B} back.") : NULL);
        } else if (mine && hand->mode == 1 && focus >= 0) {
            const Unit* v = &sD.side[1 - me].rows[hand->row];
            snprintf(buf, sizeof(buf), portTrGame("Across: %s"), v->card > 0 ? portCardsName(v->card) : sideName(1 - me));
            detailBox(hand->hand[focus], NULL, me, 0, buf, PORT_UI_GOLD,
                      portTrGame("Pick a row on the stage for the card: {A} play it, {B} back."));
        } else if (focus >= 0) {
            const int card = hand->hand[focus];
            const char* why = portDuelCost(card) > hand->sp ? portTrGame("Not enough SP.")
                              : !hasEmptyRow(hand)      ? portTrGame("No empty row for it.")
                                                        : NULL;
            detailBox(card, NULL, me, 0, why, PORT_UI_RED, portTrGame("{A} Play this card   {X} Look at the stage"));
        } else if (mine) {
            help(portTrGame("End your turn: your units on stage attack across their rows."));
        } else if (sD.phase == PORT_DUEL_MAIN && sD.side[sD.active].pad < 0) {
            /* (the side thinking can be this screen's own "You": its own line, a verb that agrees with it) */
            if (strcmp(sideName(sD.active), portTrGame("You")) == 0) {
                snprintf(buf, sizeof(buf), "%s", portTrGame("You are thinking..."));
            } else {
                snprintf(buf, sizeof(buf), portTrGame("%s is thinking..."), sideName(sD.active));
            }
            help(buf);
        }
    }
    flyDraw(me);
    turnTab(me);
    if (handShown) {
        const int nothingLeft = mine && !anyPlayable(hand, me);
        handAnim(hand, me, focus);
        for (i = 0; i <= hand->handN; i++) {
            /* (the chosen card last: over its neighbours) */
            const int k = i < hand->handN ? (i == focus ? -1 : i) : focus;
            int state = CS_PLAIN;
            if (k < 0) {
                continue;
            }
            if (mine) {
                state = portDuelCost(hand->hand[k]) <= hand->sp && hasEmptyRow(hand) ? CS_PLAYABLE : CS_POOR;
            }
            cardDraw(hand->hand[k], sCardX[k], sHandY + sCardLift[k], state, k == focus, 1.0f);
        }
        if (focus >= 0 && hand->mode == 0) {
            portUiCursor(sCardX[focus] - 6.0f, sHandY + sCardLift[focus] - CARD_H / 2.0f);
        }
        curtainDraw(mine, mine && hand->cursor >= hand->handN, nothingLeft);
        if (mine && hand->cursor >= hand->handN && hand->mode == 0) {
            portUiCursor(sCurtainX - 22.0f, sCurtainY - CURTAIN_H / 2.0f);
        }
    }
}

/* --- the pointer and X: looking at the stage --------------------------------------------------------------- */

static const int kSlotOrder[2 * ROWS] = {2, 1, 0, ROWS + 0, ROWS + 1, ROWS + 2}; /* (the stage left to right) */

static int slotFilled(int slot) {
    return slot >= 0 && slot < 2 * ROWS && sD.side[slot / ROWS].rows[slot % ROWS].card > 0;
}

/* the next unit on stage from slot (dir: +1 right, -1 left), -1 none */
static int lookStep(int slot, int dir) {
    int i, at = 0;
    for (i = 0; i < 2 * ROWS; i++) {
        if (kSlotOrder[i] == slot) {
            at = i;
        }
    }
    for (i = 1; i <= 2 * ROWS; i++) {
        const int k = kSlotOrder[(at + dir * i + 4 * ROWS) % (2 * ROWS)];
        if (slotFilled(k)) {
            return k;
        }
    }
    return -1;
}

/* the unit whose body or plate is at (gx, gy), -1 none */
static int unitUnder(float gx, float gy) {
    int s, r;
    for (s = 0; s < 2; s++) {
        for (r = 0; r < ROWS; r++) {
            const PortDuelActor* a = actorAt(s, r);
            float hw, x1, y1, x2, y2;
            if (a == NULL || sD.side[s].rows[r].card <= 0) {
                continue;
            }
            portDuelGameScreen(a->x, 0.0f, a->z, &x1, &y1);
            portDuelGameScreen(a->x, a->height, a->z, &x2, &y2);
            hw = 0.75f * a->width;
            hw = hw < PLATE_W / 2.0f ? PLATE_W / 2.0f : hw;
            if (gx >= x1 - hw && gx <= x1 + hw && gy >= y1 - 6.0f - PLATE_H && gy <= y2 + 6.0f) {
                return s * ROWS + r;
            }
        }
    }
    return -1;
}

/* X (or B, A) on this screen's controller while looking: the unit looked at changes, or looking ends; its
   presses go no further (sideCommand, a guest's to the host) */
static void lookInput(void) {
    const int me = localSide();
    int pad;
    unsigned short b;
    sLookAte = 0;
    if (sLook && (sD.phase == PORT_DUEL_OVER || sD.phase == PORT_DUEL_OFF)) {
        sLook = 0;
    }
    if (sLook && !slotFilled(sLookAt)) {
        const int n = lookStep(sLookAt, 1); /* (it fell: the next) */
        sLook = n >= 0;
        sLookAt = n;
    }
    if (me < 0) {
        return;
    }
    pad = sRemote ? 0 : sD.side[me].pad;
    if (pad < 0 || pad > 1) {
        return;
    }
    b = portDuelGamePressed(pad);
    if (b == 0) {
        return;
    }
    sHoverSlot = -1; /* (a controller's press: the mouse's unit no longer shown) */
    if (!sLook) {
        if ((b & PAD_BUTTON_X) && sD.phase >= PORT_DUEL_START && sD.phase < PORT_DUEL_OVER) {
            const int first = lookStep(kSlotOrder[ROWS - 1], 1); /* (the other side's front first) */
            if (first >= 0) {
                sLook = 1;
                sLookAt = first;
                portUiSfx(PORT_UI_SFX_OK);
            } else {
                portUiSfx(PORT_UI_SFX_CANT);
            }
            sLookAte = 1;
        }
        return;
    }
    sLookAte = 1;
    if (b & (PAD_BUTTON_B | PAD_BUTTON_X | PAD_BUTTON_A)) {
        sLook = 0;
        portUiSfx(PORT_UI_SFX_BACK);
    } else if (b & (PAD_BUTTON_LEFT | PAD_BUTTON_UP | PAD_BUTTON_RIGHT | PAD_BUTTON_DOWN)) {
        const int n = lookStep(sLookAt, (b & (PAD_BUTTON_LEFT | PAD_BUTTON_UP)) ? -1 : 1);
        if (n >= 0 && n != sLookAt) {
            sLookAt = n;
            portUiSfx(PORT_UI_SFX_MOVE);
        }
    }
}

/* the pointer: what it is over (a hand card, a row, Curtain!) as a command for this screen's side; a unit on
   the stage shows in the detail box while the mouse is over it, and a click or tap on one looks at it */
static void pointer(void) {
    float gx, gy;
    const int me = localSide();
    const int kind = portDuelGamePoint(&gx, &gy);
    const Side* p;
    int i, t = -1, unit, mine;
    sPointCmd = 0;
    if (kind == 0 || me < 0 || sD.phase == PORT_DUEL_OFF || sD.phase == PORT_DUEL_OVER) {
        return;
    }
    p = &sD.side[me];
    mine = sD.phase == PORT_DUEL_MAIN && sD.active == me;
    handLayout(p);
    if (sD.phase != PORT_DUEL_INTRO) {
        for (i = p->handN - 1; i >= 0 && t < 0; i--) {
            const float x = sHandX0 + sHandStep * (float)i;
            const float lift = i == p->cursor ? CARD_LIFT : 0.0f;
            if (gx >= x && gx <= x + (i == p->handN - 1 ? CARD_W : sHandStep) && gy <= sHandY + lift &&
                gy >= sHandY - CARD_H) {
                t = i;
            }
        }
        if (t < 0 && gx >= sCurtainX && gx <= sCurtainX + CURTAIN_W && gy <= sCurtainY &&
            gy >= sCurtainY - CURTAIN_H) {
            t = PORT_DUEL_TO_CURTAIN;
        }
    }
    for (i = 0; i < ROWS && t < 0 && mine && p->mode == 1; i++) {
        float x, y;
        rowPoint(me, i, &x, &y);
        if (fabsf(gx - x) < 34.0f && gy > y - 14.0f - PLATE_H && gy < y + 64.0f) {
            t = PORT_DUEL_TO_ROW + i;
        }
    }
    unit = t < 0 || (t >= PORT_DUEL_TO_ROW && t < PORT_DUEL_TO_ROW + ROWS) ? unitUnder(gx, gy) : -1;
    if (kind != 1) {
        sHoverSlot = unit;
    } else {
        if (sLook && t < 0 && unit < 0) {
            sLook = 0; /* (a tap off the units: looking ends) */
            portUiSfx(PORT_UI_SFX_BACK);
            return;
        }
        sLook = 0;
        if (t < 0 && unit >= 0) {
            sLook = 1;
            sLookAt = unit;
            portUiSfx(PORT_UI_SFX_OK);
            return;
        }
    }
    if (t < 0 || !mine) {
        return;
    }
    sPointCmd = (unsigned short)(PORT_DUEL_POINT | (kind == 1 ? 0 : PORT_DUEL_HOVER) | (unsigned)t);
}

static int resultsAct(unsigned action) {
    if (action == PORT_RESULTS_RETRY) {
        sRematch = 1;
        return 1;
    }
    return 0;
}

/* the end on the shared results screen (port/include/port/results.h): who won, the turns, the units fallen, the
   best hit, the prize; Rematch plays the same duel again on the stage */
static void showResults(void) {
    const int me = sRemote ? 1 : 0;
    const Side* mine = &sD.side[me];
    const Side* theirs = &sD.side[1 - me];
    /* (sVsGuest: online, the host's duel against player 2's game, even with the room's link gone) */
    const int twoHere =
        sD.opponent == PORT_DUEL_PLAYER && !sRemote && portStateSyncPartyRole() != 1 && !sVsGuest;
    const int outcome = twoHere ? PORT_RESULTS_WON
                        : sD.winner == me ? PORT_RESULTS_WON
                                          : sD.winner < 0 ? PORT_RESULTS_LEFT : PORT_RESULTS_LOST;
    char line[96];
    portResultsBegin("cards.duel", "Tattle cards", outcome,
                     /* (bests only from a win against a card player: a loss's few turns are no record) */
                     sD.opponent == PORT_DUEL_PLAYER || outcome != PORT_RESULTS_WON ? PORT_RESULTS_NO_RECORDS : 0);
    if (twoHere) {
        if (sD.winner < 0) {
            snprintf(line, sizeof(line), "%s", portTrGame("The duel is a draw."));
        } else {
            snprintf(line, sizeof(line), portTrGame("Player %d wins the duel!"), sD.winner + 1);
        }
    } else {
        snprintf(line, sizeof(line), portTrGame("Tattle cards: %s"), sideName(1 - me));
    }
    portResultsSubtitle(line);
    portResultsStatInt("Turns", (sD.halfTurns + 1) / 2, PORT_RESULTS_LOWER);
    snprintf(line, sizeof(line), "%d - %d", mine->hp, theirs->hp);
    portResultsStat("HP left", line);
    snprintf(line, sizeof(line), "%d - %d", theirs->fallen, mine->fallen);
    portResultsStat("Units fallen", line);
    portResultsStatInt("Best hit", mine->bestHit, PORT_RESULTS_HIGHER);
    if (sD.prize > 0) {
        snprintf(line, sizeof(line), portTrGame("A prize of %d coins."), sD.prize);
        portResultsRewardMade(-1, line); /* (portTrGame's already) */
    }
    if (sRemote) {
        portResultsActions(PORT_RESULTS_LEAVE, NULL); /* (the host's game plays on or ends it) */
    } else if (sD.opponent == PORT_DUEL_PLAYER && sVsGuest &&
               (sOtherGone || !portStateSyncPlayerInRoom(2))) {
        /* (online, the other player gone from the room: no rematch against nobody, which waited on their turns for
           ever on the stage) */
        portResultsActions(PORT_RESULTS_LEAVE, NULL);
    } else {
        portResultsActions(PORT_RESULTS_RETRY | PORT_RESULTS_LEAVE, resultsAct);
        portResultsRetryLabel("Rematch");
    }
    portResultsShow(PORT_RESULTS_NOW);
    sResultsShown = 1;
}

static void finish(void) {
    static int sDone;
    const int me = sRemote ? 1 : 0;
    if (sD.phase != PORT_DUEL_OVER) {
        sDone = 0;
        return;
    }
    sDecided = 1;
    if (sDone) {
        return;
    }
    sDone = 1;
    if (sD.winner == 0 && sD.opponent < PORT_DUEL_PLAYER && !sRemote) {
        sD.prize = (signed char)portCardsPrize(sD.opponent);
        portCardsStageWon(sD.opponent, sD.prize);
    }
    if (sD.winner == me && (sD.opponent < PORT_DUEL_PLAYER || sRemote || portStateSyncPartyRole() == 1)) {
        portAchievementCounterMax("cards_won", 1); /* (Card Shark) */
    }
    portDuelGameCheer();
    portCardsPlaybill(sD.opponent, sD.winner == 0 && sD.opponent < PORT_DUEL_PLAYER && !sRemote);
    showResults();
    printf("[cards2] the duel is over: %s (HP %d to %d, %d half-turns)\n",
           sD.winner < 0 ? "a draw" : sD.winner == 0 ? "side 0 wins" : "side 1 wins", sD.side[0].hp, sD.side[1].hp,
           sD.halfTurns);
    fflush(stdout);
}

/* --- its frame ------------------------------------------------------------------------------------------------ */

void portDuelShow(void) {
    sOwnBattle = 1;
    juiceForget();
    sCardN = -1;
    sLook = 0;
    sHoverSlot = -1;
}

int portDuelFrame(void) {
    sUiFrame++;
    lookInput();
    pointer();
    if (!sRemote) {
        if (sD.phase == PORT_DUEL_OVER) {
            sD.clock++;
            if (sD.clock > 40 && sResultsShown && !portResultsUp()) {
                if (sRematch && sOtherGone) {
                    /* (the results were up already as the other player left them: nobody to play it against, and a
                       duel begun anyway waited on their first turn for ever) */
                    sRematch = 0;
                    portDuelGameNotice("The other player left the duel.");
                    printf("[cards2] no rematch: player 2 left\n");
                    fflush(stdout);
                }
                if (sRematch) {
                    /* Rematch: the same duel again, the stage cleared */
                    sRematch = 0;
                    sResultsShown = 0;
                    portDuelGameClear();
                    sLastSeed = sLastSeed * 6364136223846793005ull + 1442695040888963407ull;
                    {
                        const signed char arena = sD.arena; /* (the stage stays: it is standing) */
                        duelAnew(sLastOpp, sLastDeckN, sLastDeck, sLastSeed);
                        sD.arena = arena;
                    }
                    juiceForget();
                    sCardN = -1;
                    sLook = 0;
                    printf("[cards2] rematch against %s\n", portCardsOpponent(sLastOpp));
                    fflush(stdout);
                } else {
                    sD.phase = PORT_DUEL_OFF;
                    netSend();
                    if (sD.opponent == PORT_DUEL_PLAYER && sVsGuest && portStateSyncPartyRole() != 1) {
                        sEndOwed = 1; /* (not sent: the room had no link; said once a guest is back) */
                    }
                    return 1;
                }
            }
        } else {
            if (portDuelGamePressed(0) & PAD_TRIGGER_Z) {
                /* (the first controller leaves: a loss) */
                portUiSfx(PORT_UI_SFX_BACK);
                sD.side[0].hp = 0;
                portDuelDecide(&sD);
            } else {
                portDuelStep(&sD, sideCommand);
            }
        }
        finish();
        netSend();
    } else if (sD.phase == PORT_DUEL_OFF) {
        return 1;
    } else if (portDuelGamePressed(0) & PAD_TRIGGER_Z) {
        /* a guest leaves on its own: the host's game ends the duel (a loss for this side) */
        portUiSfx(PORT_UI_SFX_BACK);
        portStateSyncPartyLeave(PORT_PARTY_CARDS);
        sGuestLeft = 1;
        sD.phase = PORT_DUEL_OFF;
        return 1;
    } else {
        finish(); /* (a guest's win: Card Shark) */
    }
    return 0;
}

/* --- online --------------------------------------------------------------------------------------- */

static int netSendBad(void);

static void netSend(void) {
    static int sSentAt;
    static unsigned short sSentSeq;
    static signed char sSentPhase, sSentCursor, sSentMode, sSentRow;
    const Side* p = &sD.side[sD.active];
    if (portStateSyncPartyRole() != 1 || sD.opponent != PORT_DUEL_PLAYER || sRemote) {
        return;
    }
    sSentAt++;
    if (sSentAt < 20 && sSentSeq == sD.fxSeq && sSentPhase == sD.phase && sSentCursor == p->cursor &&
        sSentMode == p->mode && sSentRow == p->row) {
        return;
    }
    if (!netSendBad()) {
        portStateSyncPartyState(PORT_PARTY_CARDS, &sD, sizeof(sD));
    }
    sSentAt = 0;
    sSentSeq = sD.fxSeq;
    sSentPhase = sD.phase;
    sSentCursor = p->cursor;
    sSentMode = p->mode;
    sSentRow = p->row;
}

/* tests: $TTYD_CARDS_BAD=1 on the host: once the duel is under way, every second state one that a guest must leave
   out, twelve in all: an event's side past the two, a unit that is no card, a cursor past the hand; 1: sent */
static int netSendBad(void) {
    static int sBadSent;
    if (sBadSent >= 24 || getenv("TTYD_CARDS_BAD") == NULL || sD.phase != PORT_DUEL_MAIN || sD.halfTurns < 1 ||
        ++sBadSent % 2 == 0) {
        return 0;
    }
    {
        const int i = sBadSent / 2 % 3;
        Duel bad = sD;
        if (i == 0) {
            Fx* f = &bad.fx[bad.fxSeq % FX_RING];
            bad.fxSeq++;
            f->seq = bad.fxSeq;
            f->kind = PORT_DUEL_FX_FACE;
            f->side = 100;
        } else if (i == 1) {
            bad.side[0].rows[0].card = 30000;
        } else {
            bad.side[1].cursor = 100;
        }
        portStateSyncPartyState(PORT_PARTY_CARDS, &bad, sizeof(bad));
    }
    if (sBadSent == 5) {
        printf("[cards2] test: three states that aren't a duel sent\n");
        fflush(stdout);
    }
    return 1;
}

int portCardsStageGuest(const void* data, int size, unsigned version) {
    static unsigned sSeen;
    Duel n;
    const char* bad;
    if (size != (int)sizeof(Duel)) {
        return 0;
    }
    if (version == sSeen) {
        return 1;
    }
    sSeen = version;
    memcpy(&n, data, sizeof(n));
    if ((bad = portDuelBad(&n)) != NULL) {
        static int sWarned;
        if (!sWarned) {
            sWarned = 1;
            printf("[cards2] a duel from the host this game can't show (%s): left out\n", bad);
            fflush(stdout);
        }
        return 1;
    }
    if (n.arena < 0 || n.arena >= portDuelGameArenas()) {
        n.arena = 0; /* (a later game's stage, not known here) */
    }
    if (n.phase == PORT_DUEL_OFF) {
        sD.phase = PORT_DUEL_OFF; /* (the stage's frame ends the battle) */
        sGuestLeft = sGuestCut = 0;
        return 1;
    }
    if (sGuestLeft && sGuestCut && n.phase == PORT_DUEL_INTRO) {
        sGuestLeft = sGuestCut = 0; /* (the duel the link cut off is long gone: this one only begins) */
    }
    if (sGuestLeft) {
        return 1;
    }
    if (portStateSyncMe() != 2) {
        return 1; /* (players 3 and 4: the duel is the two's own) */
    }
    sD = n;
    if (!sRemote && sStage == PORT_DUEL_STAGE_OFF && portDuelGameInField()) {
        sRemote = 1;
        portDuelGameToStage();
    }
    return 1;
}

void portDuelLinkFrame(void) {
    if (!sRemote || portStateSyncPartyRole() == 2 || sD.phase <= PORT_DUEL_OFF) {
        sHeldAt = 0;
    } else if (sHeldAt == 0) {
        sHeldAt = (unsigned)SDL_GetTicks() | 1u;
    }
    /* (a short drop: held, the duel goes on once the link is back) */
    if (sHeldAt != 0 && (portStateSyncPhase() != PORT_SYNC_WAITING || (unsigned)SDL_GetTicks() - sHeldAt >= 10000u)) {
        /* a guest whose link to the host ended mid-duel: the host's duel is gone with it, as if its end had
           come (else this game waited on the host's turns for ever) */
        printf("[cards2] the host's duel is gone with the link: over\n");
        fflush(stdout);
        sHeldAt = 0;
        sD.phase = PORT_DUEL_OFF;
        sGuestLeft = 1; /* (its states coming again once the link is back: not shown until the host's is over) */
        sGuestCut = 1;
    }
    if (sEndOwed && sStage == PORT_DUEL_STAGE_OFF && portStateSyncPartyRole() == 1) {
        sEndOwed = 0;
        sD.phase = PORT_DUEL_OFF;
        netSend(); /* (the duel's end to the guest back in the room, which still waits for it) */
        printf("[cards2] the duel's end said to the room again (it ended while no one was linked)\n");
        fflush(stdout);
    }
    /* (sVsGuest: the host's duel against player 2's game; still that once the room has no link left,
       its party role 0 then, and player 2's turns never come: their leave) */
    if ((portStateSyncPartyRole() == 1 || (!sRemote && sVsGuest)) && sStage != PORT_DUEL_STAGE_OFF &&
        sD.opponent == PORT_DUEL_PLAYER) {
        const unsigned short b = portStateSyncPartyRole() == 1 ? portStateSyncPartyPressed(2) : 0;
        const unsigned left = portStateSyncPartyRole() == 1 ? portStateSyncPartyLeft(PORT_PARTY_CARDS) : 0;
        if (b != 0) {
            sGuestCmd = b;
        }
        if (sD.phase > PORT_DUEL_OFF && sD.phase < PORT_DUEL_OVER && ((left >> 2 & 1u) || !portStateSyncPlayerInRoom(2))) {
            /* the other player left (their Z, or gone from the room): their loss */
            printf("[cards2] player 2 left the duel\n");
            fflush(stdout);
            portDuelGameNotice("The other player left the duel.");
            sD.side[1].hp = 0;
            portDuelDecide(&sD);
        } else if (sD.phase == PORT_DUEL_OVER && !sOtherGone && ((left >> 2 & 1u) || !portStateSyncPlayerInRoom(2))) {
            sOtherGone = 1; /* (they left the results: kept for the Rematch, showResults and seqManagerPre) */
            printf("[cards2] player 2 left the duel's results\n");
            fflush(stdout);
        }
    }
    if (sRemote && sStage == PORT_DUEL_STAGE_BATTLE && sOwnBattle && portDuelGameInBattle()) {
        /* a guest's presses (its pointer as a command word) to the host's game */
        const unsigned short b = sPointCmd != 0 ? sPointCmd : sLookAte ? 0 : portDuelGamePressed(0);
        if (b != 0) {
            portStateSyncPartyPress(PORT_PARTY_CARDS, b);
        }
    }
    if (sStage == PORT_DUEL_STAGE_OFF) {
        sRemote = 0;
    }
}
