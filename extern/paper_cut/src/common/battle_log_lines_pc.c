/* Battle log (core/include/port/battle_log.h): the battle's turns, kept as events and made into lines when read
 * (in the menus' language then). What happened is told by the game's side (port/src/common/battle_log_pc.c). */
#include "port/battle_log.h"
#include "port/pause_forms.h"
#include "port/tr.h"
#include <stdio.h>
#include <string.h>

enum { E_COMMAND, E_ATTACK, E_HIT, E_STATUS, E_RECOVER, E_END };
#define NAME 48
#define KEEP 160 /* events kept: the last turns of a long battle */

typedef struct {
    unsigned char kind, how;
    short turn;
    int seq;           /* the action it belongs to */
    const void* unit;  /* the target (a hit's, a status's): hits on it in a row add up */
    char who[NAME];    /* the actor (a command's, an attack's), or the target */
    char what[NAME];   /* the move (the game's text) */
    int amount, fp, hits, guarded, superguarded, defeated, heal, status, turns, landed;
} Event;

static Event sLog[KEEP];
static int sCount, sFirst; /* kept, and where the oldest is (a ring) */
static int sSeq, sTurn = -1;

static Event* at(int i) {
    return &sLog[(sFirst + i) % KEEP];
}

/* a name into its room; where the text is UTF-8, never cut inside a letter */
static void keepName(char* out, const char* name) {
    snprintf(out, NAME, "%s", name != NULL ? name : "");
#if PORT_GAME_TEXT_UTF8
    if (name != NULL && strlen(name) >= NAME) {
        size_t n = NAME - 1;
        while (n > 0 && ((unsigned char)name[n] & 0xC0) == 0x80) {
            n--;
        }
        out[n] = '\0';
    }
#endif
}

static Event* add(int kind, const char* who) {
    Event* e;
    if (sCount < KEEP) {
        e = at(sCount++);
    } else {
        e = at(0);
        sFirst = (sFirst + 1) % KEEP;
    }
    memset(e, 0, sizeof(*e));
    e->kind = (unsigned char)kind;
    e->turn = (short)(sTurn > 0 ? sTurn : 0);
    e->seq = sSeq;
    keepName(e->who, who);
    return e;
}

static Event* last(void) {
    return sCount > 0 ? at(sCount - 1) : NULL;
}

static void said(const Event* e); /* (tests: each event as it comes) */

void portBattleLogClear(void) {
    sCount = sFirst = 0;
    sSeq = 0;
    sTurn = -1;
}

void portBattleLogTurn(int turn) {
    if (turn < sTurn) {
        printf("[battle log] the battle went back to turn %d: the log starts over\n", turn);
        fflush(stdout);
        sCount = sFirst = 0;
    }
    sTurn = turn;
}

void portBattleLogAddCommand(const char* who, int how, const char* what) {
    Event* e;
    sSeq++;
    e = add(E_COMMAND, who);
    keepName(e->what, what);
    e->how = (unsigned char)how;
    said(e);
}

void portBattleLogAddAttack(const char* who, const char* what) {
    Event* e;
    sSeq++;
    e = add(E_ATTACK, who);
    keepName(e->what, what);
    said(e);
}

void portBattleLogAddStage(int how) {
    Event* e;
    sSeq++;
    e = add(E_ATTACK, NULL);
    e->how = (unsigned char)how;
    said(e);
}

void portBattleLogAddHit(const void* unit, const char* who, int damage, int fpDamage, unsigned how) {
    Event* e = last();
    const int heal = (how & PORT_BATTLE_LOG_HEAL) != 0 || damage < 0;
    if (damage < 0) {
        damage = -damage;
    }
    /* another hit of the same move on the same target, nothing between: one line, added up */
    if (e != NULL && e->kind == E_HIT && e->seq == sSeq && e->unit == unit && !e->defeated && !e->heal && !heal &&
        !(how & PORT_BATTLE_LOG_SUPERGUARDED) && !e->superguarded) {
        e->amount += damage;
        e->fp += fpDamage;
        e->hits++;
        e->guarded += (how & PORT_BATTLE_LOG_GUARDED) != 0;
        e->defeated = (how & PORT_BATTLE_LOG_DEFEATED) != 0;
        printf("[battle log] hit %d on it: %d\n", e->hits, damage);
        fflush(stdout);
        return;
    }
    e = add(E_HIT, who);
    e->unit = unit;
    e->amount = damage;
    e->fp = fpDamage;
    e->hits = 1;
    e->heal = heal;
    e->guarded = (how & PORT_BATTLE_LOG_GUARDED) != 0;
    e->superguarded = (how & PORT_BATTLE_LOG_SUPERGUARDED) != 0;
    e->defeated = (how & PORT_BATTLE_LOG_DEFEATED) != 0;
    said(e);
}

void portBattleLogAddStatus(const void* unit, const char* who, int status, int turns, int landed) {
    Event* e;
    if (status < 0 || status >= PORT_BATTLE_LOG_STATUSES) {
        return;
    }
    e = add(E_STATUS, who);
    e->unit = unit;
    e->status = status;
    e->turns = turns;
    e->landed = landed;
    said(e);
}

void portBattleLogAddRecover(const void* unit, const char* who, int hp, int fp) {
    Event* e = add(E_RECOVER, who);
    e->unit = unit;
    e->amount = hp > 0 ? hp : 0;
    e->fp = fp > 0 ? fp : 0;
    said(e);
}

void portBattleLogAddEnd(int how) {
    Event* e = add(E_END, NULL);
    e->how = (unsigned char)how;
    said(e);
}

/* --- the lines ------------------------------------------------------------------------------------------- */

static const char* const kStatus[PORT_BATTLE_LOG_STATUSES] = {
    "Allergic", "Sleep",   "Stop",     "Dizzy",        "Poison",     "Confusion", "Electric",
    "Dodgy",    "Burn",    "Freeze",   "Huge",         "Tiny",       "Attack up", "Attack down",
    "Defense up", "Defense down", "Charge", "Flipped", "Invisible", "Fast", "Slow",
    "Payback",  "Hold Fast", "HP regen", "FP regen",   "Fright",     "Gale Force", "a knockout",
};

const char* portBattleLogStatusName(int status) {
    return status >= 0 && status < PORT_BATTLE_LOG_STATUSES ? kStatus[status] : "";
}

/* one event's words (the game's encoding): 0 for a line under its action, 1 an action's own line */
static int words(const Event* e, char* out, size_t size) {
    switch (e->kind) {
        case E_COMMAND:
            switch (e->how) {
                case PORT_BATTLE_LOG_DEFENDS: snprintf(out, size, portTrGame("%s defends."), e->who); break;
                case PORT_BATTLE_LOG_APPEALS: snprintf(out, size, portTrGame("%s appeals to the crowd."), e->who); break;
                case PORT_BATTLE_LOG_RUNS: snprintf(out, size, portTrGame("%s tries to run away."), e->who); break;
                case PORT_BATTLE_LOG_CHANGES: snprintf(out, size, portTrGame("%s changes partners."), e->who); break;
                case PORT_BATTLE_LOG_CROWD: snprintf(out, size, portTrGame("%s goes after a fan in the stands."), e->who); break;
                case PORT_BATTLE_LOG_WAITS: snprintf(out, size, portTrGame("%s waits."), e->who); break;
                default: snprintf(out, size, portTrGame("%s: %s"), e->who, e->what); break;
            }
            return 1;
        case E_ATTACK:
            if (e->how == PORT_BATTLE_LOG_STAGE) {
                snprintf(out, size, "%s", portTrGame("The stage attacks."));
            } else if (e->how == PORT_BATTLE_LOG_THROWN) {
                snprintf(out, size, "%s", portTrGame("The crowd throws something."));
            } else if (e->what[0] != '\0') {
                snprintf(out, size, portTrGame("%s: %s"), e->who, e->what);
            } else {
                snprintf(out, size, portTrGame("%s attacks."), e->who);
            }
            return 1;
        case E_HIT: {
            char more[96] = "";
            if (e->superguarded) {
                snprintf(out, size, portTrGame("%s Superguards it!"), e->who);
                return 0;
            }
            if (e->heal) {
                snprintf(out, size, portTrGame("%s recovers %d HP."), e->who, e->amount);
            } else if (e->amount == 0) {
                snprintf(out, size, portTrGame("%s takes no damage."), e->who);
            } else if (e->hits > 1) {
                snprintf(out, size, portTrGame("%s takes %d damage in %d hits."), e->who, e->amount, e->hits);
            } else {
                snprintf(out, size, portTrGame("%s takes %d damage."), e->who, e->amount);
            }
            if (e->guarded > 0 && e->hits > 1) {
                snprintf(more, sizeof(more), portTrGame(" Guarded %d of them."), e->guarded);
            } else if (e->guarded > 0) {
                snprintf(more, sizeof(more), "%s", portTrGame(" Guarded."));
            }
            if (e->fp > 0) {
                const size_t n = strlen(more);
                snprintf(more + n, sizeof(more) - n, portTrGame(" %d FP lost."), e->fp);
            }
            if (e->defeated) {
                const size_t n = strlen(more);
                snprintf(more + n, sizeof(more) - n, "%s", portTrGame(" Defeated!"));
            }
            if (more[0] != '\0') {
                const size_t n = strlen(out);
                snprintf(out + n, size - n, "%s", more);
            }
            return 0;
        }
        case E_STATUS: {
            const char* name = portTrGame(portBattleLogStatusName(e->status));
            if (!e->landed) {
                snprintf(out, size, portTrGame("%s resists %s."), e->who, name);
            } else if (e->turns > 0) {
                snprintf(out, size, portTrGame("%s gets %s for %d turns."), e->who, name, e->turns);
            } else {
                snprintf(out, size, portTrGame("%s gets %s."), e->who, name);
            }
            return 0;
        }
        case E_RECOVER:
            if (e->amount > 0 && e->fp > 0) {
                snprintf(out, size, portTrGame("%s recovers %d HP and %d FP."), e->who, e->amount, e->fp);
            } else if (e->amount > 0) {
                snprintf(out, size, portTrGame("%s recovers %d HP."), e->who, e->amount);
            } else {
                snprintf(out, size, portTrGame("%s recovers %d FP."), e->who, e->fp);
            }
            return 0;
        case E_END:
        default:
            snprintf(out, size, "%s",
                     portTrGame(e->how == 1 ? "The battle is won." : e->how == 2 ? "Mario's side ran away." : "The battle is lost."));
            return 1;
    }
}

static void turnWords(int turn, char* out, size_t size) {
    if (turn <= 0) {
        snprintf(out, size, "%s", portTrGame("First Strike"));
    } else {
        snprintf(out, size, portTrGame("Turn %d"), turn);
    }
}

static void said(const Event* e) {
    char text[256];
    words(e, text, sizeof(text));
    printf("[battle log] %s\n", text); /* (tests read it: the game's encoding, the menus' language) */
    fflush(stdout);
}

/* the events in reading order: a status a hit gave comes after the hit's line (the game rolls it first) */
static int order(int* idx) {
    int i, n = 0;
    for (i = 0; i < sCount; i++) {
        idx[n++] = i;
    }
    for (i = 0; i + 1 < n; i++) {
        const Event* a = at(idx[i]);
        const Event* b = at(idx[i + 1]);
        if (a->kind == E_STATUS && b->kind == E_HIT && a->seq == b->seq && a->unit == b->unit) {
            const int t = idx[i];
            idx[i] = idx[i + 1];
            idx[i + 1] = t;
            i++;
        }
    }
    return n;
}

typedef struct {
    char (*out)[160];
    int* kinds;
    int max, n, total;
} Lines;

static void put(Lines* L, const char* text, int kind) {
    if (L->n < L->max) {
        snprintf(L->out[L->n], 160, "%s", text);
        if (L->kinds != NULL) {
            L->kinds[L->n] = kind;
        }
        L->n++;
    } else if (L->max > 0) { /* full: the oldest goes (the newest are wanted) */
        memmove(L->out, L->out + 1, (size_t)(L->max - 1) * 160);
        snprintf(L->out[L->max - 1], 160, "%s", text);
        if (L->kinds != NULL) {
            memmove(L->kinds, L->kinds + 1, (size_t)(L->max - 1) * sizeof(int));
            L->kinds[L->max - 1] = kind;
        }
    }
    L->total++;
}

/* text wrapped at cols, each line put; a line under an action indented by two */
static void putWrapped(Lines* L, const char* text, int kind, int cols) {
    char wrapped[600];
    const char* p;
    const int indent = kind == 2 ? 2 : 0;
    portPauseWrapCols(text, wrapped, sizeof(wrapped), cols - indent > 12 ? cols - indent : 12);
    for (p = wrapped; *p != '\0';) {
        const char* end = strchr(p, '\n');
        const size_t len = end != NULL ? (size_t)(end - p) : strlen(p);
        char line[160];
        snprintf(line, sizeof(line), "%*s%.*s", indent, "", (int)(len < 150 ? len : 150), p);
        put(L, line, kind);
        p = end != NULL ? end + 1 : p + len;
    }
}

/* kinds[i]: 0 a turn's heading, 1 an action, 2 what came of it */
static int render(char (*out)[160], int* kinds, int max, int cols, int fromTurn) {
    static int idx[KEEP];
    Lines L = {out, kinds, max, 0, 0};
    int i, n = order(idx), turn = -1000;
    for (i = 0; i < n; i++) {
        const Event* e = at(idx[i]);
        char text[256];
        int own;
        if (e->turn < fromTurn) {
            continue;
        }
        if (e->turn != turn && e->kind != E_END) {
            turn = e->turn;
            turnWords(turn, text, sizeof(text));
            put(&L, text, 0);
        }
        own = words(e, text, sizeof(text));
        putWrapped(&L, text, own ? 1 : 2, cols);
    }
    return L.n;
}

int portBattleLogLines(char (*out)[160], int* kinds, int max, int cols) {
    return render(out, kinds, max, cols, -1000);
}

int portBattleLogCount(void) {
    return sCount;
}

int portBattleLogNewestTurn(char* out, unsigned size) {
    static char lines[64][160];
    int i, n, newest;
    size_t used = 0;
    if (size == 0) {
        return 0;
    }
    out[0] = '\0';
    if (sCount == 0) {
        return 0;
    }
    newest = at(sCount - 1)->turn;
    n = render(lines, NULL, 64, 200, newest);
    for (i = 0; i < n && used + 2 < size; i++) {
        const char* s = lines[i];
        while (*s == ' ') {
            s++;
        }
        used += (size_t)snprintf(out + used, size - used, "%s%s", used > 0 ? (i == 1 ? ". " : " ") : "", s);
        if (used >= size) {
            used = size - 1;
        }
    }
    return n;
}
