/* Tattle cards on the battle stage: the rules and the computer's play (core/include/port/cards_stage.h).
 *
 * Two duelists of 10 HP. Star Power grows by one a turn up to 5 and fills each turn; a card costs its stars
 * (portCardStars). The deck is the built one twice over, shuffled; a hand of 3 (the second player 4), one more each
 * turn, 6 at most. Three rows a side; a card played stands in an empty row. "Curtain!" ends a turn: each unit that was
 * already on stage attacks across its row: Attack less Defense (0 at least), the duelist when the row across is empty.
 * Its abilities are its kind's own (tattle_card_traits_gen.c). Down to 0 HP loses; after each side's 8th turn the
 * higher HP wins. */
#include "port/cards_stage.h"
#include "port/cards_journey.h"
#include "port/cards_journey_list.h"
#include "port/party.h"
#include "port/ui_kit.h"
#include <dolphin/pad.h>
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

/* --- the cards' numbers and abilities ------------------------------------------------------------ */

unsigned portCardTraits(int unit) {
    int i, n = 0;
    unsigned all = 0, out = 0;
    if (portCardsJourneyIndex(unit) >= 0) {
        return portCardsJourneyTraits(unit); /* (a card player's signature card: cards_journey.h) */
    }
    if (unit >= PORT_CARDS_PM64) {
        return 0; /* (Paper Mario 64's: their numbers only) */
    }
    for (i = 0; i < gPortCardTraitsCount; i++) {
        if (gPortCardTraits[i].unit == unit) {
            all = gPortCardTraits[i].traits;
            break;
        }
    }
    for (i = 0; i < 16 && n < 2; i++) {
        if (all & (1u << i)) {
            out |= 1u << i;
            n++;
        }
    }
    return out;
}

/* its own ability first, then the host's: two at most (as every card's) */
unsigned portCardsJourneyTraits(int card) {
    const int i = portCardsJourneyIndex(card);
    unsigned all, out = 0;
    int b, n = 0;
    if (i < 0) {
        return 0;
    }
    all = gPortCardPlayers[i].traits;
    out = all;
    n = all != 0;
    all = portCardTraits(gPortCardPlayers[i].host) & ~out;
    for (b = 0; b < 16 && n < 2; b++) {
        if (all & (1u << b)) {
            out |= 1u << b;
            n++;
        }
    }
    return out;
}

static unsigned traitsOf(const Unit* u) {
    return u->card > 0 ? portCardTraits(u->card) : 0;
}

static unsigned rnd(Duel* d, unsigned n) {
    d->rand = d->rand * 6364136223846793005ull + 1442695040888963407ull;
    return n > 0 ? (unsigned)(d->rand >> 33) % n : 0;
}

static void fxPush(Duel* d, int kind, int side, int row, int target, int amount, int what) {
    Fx* f = &d->fx[d->fxSeq % FX_RING];
    d->fxSeq++;
    f->seq = d->fxSeq;
    f->kind = (signed char)kind;
    f->side = (signed char)side;
    f->row = (signed char)row;
    f->target = (signed char)target;
    f->amount = (signed char)amount;
    f->what = (signed char)what;
}

/* --- the rules ------------------------------------------------------------------------------------ */

static int clampC(int v, int lo, int hi) {
    return v < lo ? lo : v > hi ? hi : v;
}

static void fall(Duel* d, int s, int r);

static void hurtUnit(Duel* d, int s, int r, int amount, int kind, int what) {
    Unit* u = &d->side[s].rows[r];
    if (u->card <= 0) {
        return;
    }
    u->hp = (signed char)(u->hp - amount);
    fxPush(d, kind, s, r, r, amount, what);
    if (u->hp <= 0) {
        fall(d, s, r);
    }
}

static void hurtDuelist(Duel* d, int s, int amount, int from) {
    Side* o = &d->side[s];
    o->hp = (signed char)(o->hp - amount < 0 ? 0 : o->hp - amount);
    fxPush(d, PORT_DUEL_FX_FACE, s, from, -1, amount, 0);
}

static void fall(Duel* d, int s, int r) {
    Unit* u = &d->side[s].rows[r];
    const unsigned t = traitsOf(u);
    u->card = 0;
    d->side[s].fallen++;
    fxPush(d, PORT_DUEL_FX_FALL, s, r, r, 0, 0);
    if (t & PORT_CARD_TRAIT_BLAST) {
        /* (a blast's 2 across: a unit there, else the duelist) */
        Unit* across = &d->side[1 - s].rows[r];
        if (across->card > 0) {
            hurtUnit(d, 1 - s, r, 2, PORT_DUEL_FX_HIT, PORT_CARD_TRAIT_BLAST);
        } else {
            hurtDuelist(d, 1 - s, 2, r);
        }
    }
}

/* side s's unit in row r attacks */
static void attack(Duel* d, int s, int r) {
    Side* me = &d->side[s];
    Side* them = &d->side[1 - s];
    Unit* u = &me->rows[r];
    Unit* v = &them->rows[r];
    const unsigned t = traitsOf(u);
    int dmg;
    if (u->card <= 0 || u->fresh) {
        return;
    }
    if (u->stun > 0) {
        u->stun--;
        fxPush(d, PORT_DUEL_FX_STUNNED, s, r, r, 0, 0);
        return;
    }
    dmg = u->atk + u->charge;
    if (v->card <= 0 || ((t & PORT_CARD_TRAIT_FLYING) && !(traitsOf(v) & PORT_CARD_TRAIT_FLYING))) {
        hurtDuelist(d, 1 - s, dmg, r);
        me->bestHit = (signed char)(dmg > me->bestHit ? dmg : me->bestHit);
        return;
    }
    if ((traitsOf(v) & PORT_CARD_TRAIT_FADE) && !v->faded) {
        v->faded = 1;
        fxPush(d, PORT_DUEL_FX_MISS, 1 - s, r, r, 0, PORT_CARD_TRAIT_FADE);
        return;
    }
    if (!(t & PORT_CARD_TRAIT_PIERCE)) {
        dmg -= v->def;
    }
    dmg = dmg < 0 ? 0 : dmg;
    me->bestHit = (signed char)(dmg > me->bestHit ? dmg : me->bestHit);
    {
        const unsigned vt = traitsOf(v);
        if (t & PORT_CARD_TRAIT_FIERY) {
            v->burn = 2;
        }
        if (t & (PORT_CARD_TRAIT_ICY | PORT_CARD_TRAIT_SLEEPY)) {
            v->stun = 1;
        }
        if (t & PORT_CARD_TRAIT_POISON) {
            v->poison = 1;
        }
        hurtUnit(d, 1 - s, r, dmg, PORT_DUEL_FX_HIT, (int)(t & (PORT_CARD_TRAIT_FIERY | PORT_CARD_TRAIT_ICY |
                                                       PORT_CARD_TRAIT_SLEEPY | PORT_CARD_TRAIT_POISON)));
        if ((vt & (PORT_CARD_TRAIT_SPIKY | PORT_CARD_TRAIT_SHOCK)) && u->card > 0) {
            hurtUnit(d, s, r, 1, PORT_DUEL_FX_SPIKE, (int)(vt & (PORT_CARD_TRAIT_SPIKY | PORT_CARD_TRAIT_SHOCK)));
        }
    }
}

static int over(const Duel* d) {
    return d->side[0].hp <= 0 || d->side[1].hp <= 0;
}

void portDuelDecide(Duel* d) {
    const int a = d->side[0].hp, b = d->side[1].hp;
    d->winner = (signed char)(a > b ? 0 : b > a ? 1 : -1);
    d->phase = PORT_DUEL_OVER;
    d->clock = 0;
}

static void draw(Duel* d, int s) {
    Side* p = &d->side[s];
    if (p->deckAt < p->deckN && p->handN < HAND_MAX) {
        p->hand[p->handN++] = p->deck[p->deckAt++];
    }
}

/* the start of side s's turn: its Star Power, its units' statuses, a card */
static void turnStart(Duel* d, int s) {
    Side* p = &d->side[s];
    int r;
    p->turns++;
    p->spMax = (signed char)clampC(p->turns, 1, SP_MAX);
    p->sp = p->spMax;
    p->plays = 0;
    for (r = 0; r < ROWS; r++) {
        Unit* u = &p->rows[r];
        if (u->card <= 0) {
            continue;
        }
        u->fresh = 0;
        if (traitsOf(u) & PORT_CARD_TRAIT_CHARGE) {
            u->charge = (signed char)clampC(u->charge + 1, 0, 2);
        }
        if (u->burn > 0) {
            u->burn--;
            hurtUnit(d, s, r, 1, PORT_DUEL_FX_TICK, PORT_CARD_TRAIT_FIERY);
        }
        if (u->card > 0 && u->poison > 0) {
            hurtUnit(d, s, r, 1, PORT_DUEL_FX_TICK, PORT_CARD_TRAIT_POISON);
        }
    }
    draw(d, s);
    p->mode = 0;
    /* the cursor on the first card that can be played (Curtain! only when none can): left on Curtain! by the last
       turn's end, the turn's first A ended it again with cards in hand (grad lead #9, 11-19) */
    p->cursor = (signed char)p->handN;
    for (r = 0; r < p->handN && p->cursor == p->handN; r++) {
        int row;
        for (row = 0; row < ROWS; row++) {
            if (portDuelCanPlay(d, s, r, row)) {
                p->cursor = (signed char)r;
                break;
            }
        }
    }
}

int portDuelCost(int card) {
    const int s = portCardStars(card);
    return s < 1 ? 1 : s;
}

int portDuelCanPlay(const Duel* d, int s, int h, int r) {
    const Side* p = &d->side[s];
    return h >= 0 && h < p->handN && r >= 0 && r < ROWS && p->rows[r].card <= 0 && portDuelCost(p->hand[h]) <= p->sp;
}

static void play(Duel* d, int s, int h, int r) {
    Side* p = &d->side[s];
    Unit* u = &p->rows[r];
    const PortCardStats c = portCardStats(p->hand[h]);
    int i;
    memset(u, 0, sizeof(*u));
    u->card = p->hand[h];
    u->hp = u->maxHp = (signed char)clampC(c.hp, 1, 99);
    u->atk = (signed char)clampC(c.atk, 0, 99);
    u->def = (signed char)clampC(c.def, 0, 99);
    u->fresh = 1;
    p->sp = (signed char)(p->sp - portDuelCost(u->card));
    for (i = h; i + 1 < p->handN; i++) {
        p->hand[i] = p->hand[i + 1];
    }
    p->handN--;
    p->plays++;
    p->cursor = (signed char)clampC(p->cursor, 0, p->handN);
    p->mode = 0;
    fxPush(d, PORT_DUEL_FX_PLAY, s, r, r, 0, 0);
}

/* the attacks of side s, all at once (the computer's look ahead; the shown duel steps them) */
static void attackAll(Duel* d, int s) {
    int r;
    for (r = 0; r < ROWS && !over(d); r++) {
        attack(d, s, r);
    }
}

/* --- the computer -------------------------------------------------------------------------------- */

static int unitValue(const Unit* u) {
    return u->card > 0 ? 2 * (u->atk + u->charge) + u->hp + 2 * u->def + (u->fresh ? 0 : 1) : 0;
}

static int judge(const Duel* d, int s) {
    int r, v = 3 * (d->side[s].hp - d->side[1 - s].hp);
    if (d->side[1 - s].hp <= 0) {
        return 10000;
    }
    if (d->side[s].hp <= 0) {
        return -10000;
    }
    for (r = 0; r < ROWS; r++) {
        v += unitValue(&d->side[s].rows[r]) - unitValue(&d->side[1 - s].rows[r]);
    }
    return v;
}

/* the board after this turn's attacks and the other's reply */
static int lookAhead(const Duel* now, int s) {
    static Duel sCopy;
    int r;
    sCopy = *now;
    attackAll(&sCopy, s);
    for (r = 0; r < ROWS; r++) {
        sCopy.side[1 - s].rows[r].fresh = 0;
    }
    attackAll(&sCopy, 1 - s);
    return judge(&sCopy, s);
}

/* the computer's next play (1, *h and *r) or Curtain! (0) */
static int aiChoose(Duel* d, int s, int* outH, int* outR) {
    static Duel sTry;
    const int level = d->opponent; /* 0 rookie .. 2 champion */
    const int noise = level == 0 ? 12 : level == 1 ? 4 : 0;
    const int maxPlays = level == 0 ? 1 : level == 1 ? 2 : HAND_MAX;
    int best = lookAhead(d, s) + (noise ? (int)rnd(d, (unsigned)noise) : 0), found = 0, h, r;
    if (d->side[s].plays >= maxPlays) {
        return 0;
    }
    for (h = 0; h < d->side[s].handN; h++) {
        for (r = 0; r < ROWS; r++) {
            int v;
            if (!portDuelCanPlay(d, s, h, r)) {
                continue;
            }
            sTry = *d;
            play(&sTry, s, h, r);
            v = lookAhead(&sTry, s) + 1 + (noise ? (int)rnd(d, (unsigned)noise) : 0);
            if (v > best) {
                best = v;
                *outH = h;
                *outR = r;
                found = 1;
            }
        }
    }
    return found;
}

/* --- the flow ------------------------------------------------------------------------------------ */

static void shuffleDeck(Duel* d, Side* p, int n, const int* deck) {
    int i;
    p->deckN = 0;
    for (i = 0; i < n * 2 && p->deckN < DECK_MAX; i++) {
        p->deck[p->deckN++] = (short)deck[i % n];
    }
    for (i = p->deckN - 1; i > 0; i--) {
        const int k = (int)rnd(d, (unsigned)i + 1);
        const short t = p->deck[i];
        p->deck[i] = p->deck[k];
        p->deck[k] = t;
    }
}

void portDuelSetup(Duel* d, int opponent, int n, const int* deck, unsigned long long seed, int pad1) {
    int k, i;
    int theirs[PORT_CARDS_DECK];
    memset(d, 0, sizeof(*d));
    d->magic = NET_MAGIC;
    d->opponent = (signed char)opponent;
    d->winner = -1;
    d->rand = seed | 1u;
    shuffleDeck(d, &d->side[0], n, deck);
    if (opponent < PORT_DUEL_PLAYER) {
        const int m = portCardsDealt(opponent, theirs, seed);
        shuffleDeck(d, &d->side[1], m > 0 ? m : n, m > 0 ? theirs : deck);
    } else {
        shuffleDeck(d, &d->side[1], n, deck); /* (two players: the same deck, each shuffled) */
    }
    for (k = 0; k < 2; k++) {
        d->side[k].hp = HP_START;
        d->side[k].pad = (signed char)(k == 0 ? 0 : pad1);
        for (i = 0; i < 3 + k; i++) {
            draw(d, k);
        }
    }
    if (getenv("TTYD_CARDS_AUTO") != NULL) {
        d->side[0].pad = -1; /* (tests and clips: the computer plays both sides) */
        if (strcmp(getenv("TTYD_CARDS_AUTO"), "2") == 0) {
            d->side[1].pad = -1; /* (online tests: player 2's too) */
        }
    }
    if (getenv("TTYD_CARDS_LOSER") != NULL) {
        const int loser = atoi(getenv("TTYD_CARDS_LOSER")) == 0 ? 0 : 1;
        d->side[loser].hp = 1; /* (tests: that side as good as lost) */
        d->side[!loser].hp = 99;
    }
    d->phase = PORT_DUEL_INTRO;
}

static void humanInput(Duel* d, int s, unsigned short cmd);

void portDuelStep(Duel* d, unsigned short (*command)(int side)) {
    Side* p = &d->side[d->active];
    d->clock++;
    switch (d->phase) {
    case PORT_DUEL_INTRO:
        if (d->clock >= PORT_DUEL_T_INTRO) {
            d->phase = PORT_DUEL_START;
            d->clock = 0;
            turnStart(d, d->active);
        }
        break;
    case PORT_DUEL_START:
        if (over(d)) {
            portDuelDecide(d);
        } else if (d->clock >= PORT_DUEL_T_START) {
            d->phase = PORT_DUEL_MAIN;
            d->clock = 0;
        }
        break;
    case PORT_DUEL_MAIN:
        if (d->clock < PORT_DUEL_T_PLAY && p->plays > 0) {
            break; /* (the card just played walks on) */
        }
        if (p->pad < 0) {
            int h = 0, r = 0;
            if (d->clock < 40) {
                break; /* (the computer "thinks") */
            }
            if (aiChoose(d, d->active, &h, &r)) {
                play(d, d->active, h, r);
                d->clock = 0;
            } else {
                d->phase = PORT_DUEL_ATTACK;
                d->step = 0;
                d->clock = 0;
            }
        } else {
            humanInput(d, d->active, command(d->active));
        }
        break;
    case PORT_DUEL_ATTACK:
        if (d->clock == 1) {
            /* (a row with no unit ready to attack takes no time) */
            while (d->step < ROWS && (p->rows[d->step].card <= 0 || p->rows[d->step].fresh)) {
                d->step++;
            }
            if (d->step < ROWS) {
                attack(d, d->active, d->step);
            }
        }
        if (d->step >= ROWS || d->clock >= PORT_DUEL_T_ROW) {
            d->step++;
            d->clock = 0;
            if (over(d)) {
                portDuelDecide(d);
            } else if (d->step >= ROWS) {
                d->halfTurns++;
                if (d->halfTurns >= LAST_TURN * 2) {
                    portDuelDecide(d);
                } else {
                    d->active = (signed char)(1 - d->active);
                    d->phase = PORT_DUEL_START;
                    turnStart(d, d->active);
                }
            }
        }
        break;
    default:
        break;
    }
}

static void humanInput(Duel* d, int s, unsigned short cmd) {
    Side* p = &d->side[s];
    int i;
    if (cmd == 0) {
        return;
    }
    if (cmd & PORT_DUEL_POINT) {
        const int t = cmd & 0xF;
        if (t < HAND_MAX && t < p->handN) {
            if (cmd & PORT_DUEL_HOVER) {
                if (p->mode == 0 && p->cursor != t) {
                    p->cursor = (signed char)t;
                    portUiSfx(PORT_UI_SFX_MOVE);
                }
                return;
            }
            p->cursor = (signed char)t;
            cmd = PAD_BUTTON_A;
            p->mode = 0;
        } else if (t >= PORT_DUEL_TO_ROW && t < PORT_DUEL_TO_ROW + ROWS) {
            if (p->mode != 1) {
                return;
            }
            p->row = (signed char)(t - PORT_DUEL_TO_ROW);
            if (cmd & PORT_DUEL_HOVER) {
                return;
            }
            cmd = PAD_BUTTON_A;
        } else if (t == PORT_DUEL_TO_CURTAIN) {
            if (cmd & PORT_DUEL_HOVER) {
                if (p->mode == 0) {
                    p->cursor = p->handN;
                }
                return;
            }
            p->mode = 0;
            p->cursor = p->handN;
            cmd = PAD_BUTTON_A;
        } else {
            return;
        }
    }
    if (cmd & PAD_BUTTON_Y) {
        p->mode = 0;
        p->cursor = p->handN;
        cmd = PAD_BUTTON_A;
    }
    if (p->mode == 0) {
        if (cmd & (PAD_BUTTON_LEFT | PAD_BUTTON_UP)) {
            p->cursor = (signed char)((p->cursor + p->handN) % (p->handN + 1));
            portUiSfx(PORT_UI_SFX_MOVE);
        } else if (cmd & (PAD_BUTTON_RIGHT | PAD_BUTTON_DOWN)) {
            p->cursor = (signed char)((p->cursor + 1) % (p->handN + 1));
            portUiSfx(PORT_UI_SFX_MOVE);
        } else if (cmd & PAD_BUTTON_A) {
            if (p->cursor >= p->handN) {
                portUiSfx(PORT_UI_SFX_OK);
                d->phase = PORT_DUEL_ATTACK;
                d->step = 0;
                d->clock = 0;
                printf("[cards2] side %d: curtain (turn %d)\n", s, p->turns);
                fflush(stdout);
                return;
            }
            for (i = 0; i < ROWS && !portDuelCanPlay(d, s, p->cursor, i); i++) {
            }
            if (i >= ROWS) {
                portUiSfx(PORT_UI_SFX_CANT);
                return;
            }
            p->mode = 1;
            if (!portDuelCanPlay(d, s, p->cursor, p->row)) {
                p->row = (signed char)i;
            }
            portUiSfx(PORT_UI_SFX_OK);
        }
        return;
    }
    if (cmd & PAD_BUTTON_B) {
        p->mode = 0;
        portUiSfx(PORT_UI_SFX_BACK);
    } else if (cmd & (PAD_BUTTON_UP | PAD_BUTTON_DOWN | PAD_BUTTON_LEFT | PAD_BUTTON_RIGHT)) {
        const int step = (cmd & (PAD_BUTTON_UP | PAD_BUTTON_LEFT)) ? ROWS - 1 : 1;
        for (i = 0; i < ROWS; i++) {
            p->row = (signed char)((p->row + step) % ROWS);
            if (p->rows[p->row].card <= 0) {
                break;
            }
        }
        portUiSfx(PORT_UI_SFX_MOVE);
    } else if (cmd & PAD_BUTTON_A) {
        if (portDuelCanPlay(d, s, p->cursor, p->row)) {
            printf("[cards2] side %d plays %s in row %d\n", s, portCardsName(p->hand[p->cursor]), p->row);
            fflush(stdout);
            play(d, s, p->cursor, p->row);
            d->clock = 0;
            portUiSfx(PORT_UI_SFX_OK);
        } else {
            portUiSfx(PORT_UI_SFX_CANT);
        }
    }
}

/* a card id this game's tables can be asked about: none, a kind of the game's, or one of the other games' (those it
   doesn't have are drawn as a Goomba: modelKind) */
static int netCardOk(int card) {
    return card >= 0 && (card < PORT_PARTY_UNITS || (card >= PORT_CARDS_PM64 && card < PORT_CARDS_JOURNEY + 0x100));
}

/* the host's duel, every number that this game indexes or looks up with in its range: what's wrong (NULL: nothing).
   The host is another program: a duel that isn't one is left out whole, the last good one stays */
const char* portDuelBad(const Duel* n) {
    int i, k;
    if (n->magic != NET_MAGIC || n->phase < PORT_DUEL_OFF || n->phase > PORT_DUEL_OVER || n->active < 0 || n->active > 1) {
        return "its head";
    }
    if (n->phase == PORT_DUEL_OFF) {
        return NULL; /* (its end: nothing else in it is read) */
    }
    if (n->opponent != PORT_DUEL_PLAYER || n->winner < -1 || n->winner > 1 || n->step < 0 || n->halfTurns < 0) {
        return "its numbers";
    }
    for (i = 0; i < FX_RING; i++) {
        const Fx* f = &n->fx[i];
        if (f->kind < PORT_DUEL_FX_NONE || f->kind > PORT_DUEL_FX_STUNNED || f->side < 0 || f->side > 1 || f->row < 0 || f->row >= ROWS ||
            f->target < -1 || f->target >= ROWS) {
            return "an event";
        }
    }
    for (k = 0; k < 2; k++) {
        const Side* s = &n->side[k];
        if (s->handN < 0 || s->handN > HAND_MAX || s->deckN < 0 || s->deckN > DECK_MAX || s->deckAt < 0 ||
            s->deckAt > s->deckN || s->mode < 0 || s->mode > 1 || s->cursor < 0 || s->cursor > s->handN ||
            (s->mode == 1 && s->cursor >= s->handN) || s->row < 0 || s->row >= ROWS || s->pad < -1 || s->pad > 2) {
            return "a side";
        }
        for (i = 0; i < DECK_MAX; i++) {
            if (!netCardOk(s->deck[i])) {
                return "a deck's card";
            }
        }
        for (i = 0; i < HAND_MAX; i++) {
            if (!netCardOk(s->hand[i])) {
                return "a hand's card";
            }
        }
        for (i = 0; i < ROWS; i++) {
            if (!netCardOk(s->rows[i].card)) {
                return "a unit's card";
            }
        }
    }
    return NULL;
}

int portDuelArenaForced(int count) {
    static int sTurn;
    const char* force = getenv("TTYD_CARDS_ARENA");
    int arena;
    if (force == NULL || force[0] == '\0') {
        return -1;
    }
    arena = strcmp(force, "all") == 0 ? sTurn++ % count : atoi(force);
    return arena > 0 && arena < count ? arena : 0;
}

int portDuelArenaFor(const short* deck, int n, int (*home)(int card)) {
    int best = 0, bestStars = 0, bestPower = 0, i;
    for (i = 0; i < n; i++) {
        const int card = deck[i];
        PortCardStats c;
        int stars, power;
        if (card <= 0 || home(card) < 0) {
            continue;
        }
        c = portCardStats(card);
        stars = portCardStars(card);
        power = c.hp + 3 * c.atk + 4 * c.def; /* (as the cards' cost weighs them: cards_deck_aurora.c's power) */
        if (best == 0 || stars > bestStars || (stars == bestStars && power > bestPower) ||
            (stars == bestStars && power == bestPower && card < best)) {
            best = card;
            bestStars = stars;
            bestPower = power;
        }
    }
    i = best > 0 ? home(best) : 0;
    printf("[cards2] arena: the strongest card with a home is %d (%d stars): %d\n", best, bestStars, i);
    fflush(stdout);
    return i;
}
