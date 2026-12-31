/* The rules of a versus fight and of the Glitz Pit Showdown (core/include/port/versus_rules.h): the set-up kept between
 * fights and its file, the bouts of a set or a night, the cards drawn for them, and the record. Nothing here needs the
 * game: its own half (Paper Cut's port/src/aurora/versus_aurora.c) makes the fights and tells who won. */
#include "port/versus_rules.h"
#include "port/file_pc.h"
#include "port/file_write.h"
#include "port/labs.h"
#include "port/replay.h"
#include "port/settings.h"
#include "port/statesync.h"
#include "port/tr.h"
#include "port/versus.h"

#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

void portCoopNotice(const char* english); /* a notice over the picture */

/* --- the set-up --- */

PortVersusSetup gPortVersusKept;
PortVersusSetup gPortVersusFight;
PortVersusShow gPortVersusShow;
int gPortVersusCrowd[2] = {PORT_VERSUS_CROWD_START, PORT_VERSUS_CROWD_START};
static int sSetupRead;

#define sSetup gPortVersusKept
#define sFight gPortVersusFight
#define sShow gPortVersusShow
#define sCrowd gPortVersusCrowd
#define NIGHT_MAX PORT_VERSUS_NIGHT_MAX
#define KING_STREAK 3 /* straight wins that take the belt */

void portVersusSetupDefaults(PortVersusSetup* s) {
    int i;
    memset(s, 0, sizeof(*s));
    for (i = 0; i < 2; i++) {
        PortVersusSide* d = &s->side[i];
        d->level = 10;
        d->hpUps = 3;
        d->fpUps = 3;
        d->bpUps = 3;
        d->gear = 2;
        d->partnerRank = 1;
        d->controller = PORT_VERSUS_LOCAL;
    }
    s->rules.stage = 0;
    s->rules.turnTimer = 0;
    s->rules.luckBadges = 0;
    s->rules.showstopperKo = 0;
    s->rules.format = PORT_VERSUS_FORMAT_ONE;
    s->rules.cards = 1;
    s->rules.underdog = 1;
    s->rules.crowd = 1;
    s->rules.entrants = 3;
    portVersusGameDefaults(s);
}

static void setupPath(char* out, size_t size) {
    snprintf(out, size, "%s/versus.txt", portSettingsUserPath());
}

static void readList(const char* v, short* out, int max) {
    int n = 0;
    while (*v != '\0' && n < max) {
        out[n++] = (short)atoi(v);
        while (*v != '\0' && *v != ',') {
            v++;
        }
        if (*v == ',') {
            v++;
        }
    }
}

/* one line of versus.txt ("key=value") into sSetup */
static void parseLine(char* line) {
    char* eq = strchr(line, '=');
    PortVersusSide* d;
    int side;
    if (eq == NULL) {
        return;
    }
    *eq++ = '\0';
    line[strcspn(line, "\r\n")] = '\0';
    eq[strcspn(eq, "\r\n")] = '\0';
    if (strcmp(line, "stage") == 0) {
        sSetup.rules.stage = atoi(eq);
    } else if (strcmp(line, "timer") == 0) {
        sSetup.rules.turnTimer = atoi(eq);
    } else if (strcmp(line, "luck") == 0) {
        sSetup.rules.luckBadges = atoi(eq) != 0;
    } else if (strcmp(line, "showko") == 0) {
        sSetup.rules.showstopperKo = atoi(eq) != 0;
    } else if (strcmp(line, "format") == 0) {
        sSetup.rules.format = atoi(eq);
    } else if (strcmp(line, "cards") == 0) {
        sSetup.rules.cards = atoi(eq) != 0;
    } else if (strcmp(line, "underdog") == 0) {
        sSetup.rules.underdog = atoi(eq) != 0;
    } else if (strcmp(line, "crowd") == 0) {
        sSetup.rules.crowd = atoi(eq) != 0;
    } else if (strcmp(line, "entrants") == 0) {
        sSetup.rules.entrants = atoi(eq);
    } else if (strncmp(line, "name", 4) == 0 && line[4] >= '0' && line[4] < '0' + PORT_VERSUS_ENTRANTS &&
               line[5] == '\0') {
        /* (printable ASCII only: the pause page's letters, which the game's font draws as they are) */
        char* n = sSetup.rules.names[line[4] - '0'];
        int k = 0;
        for (; *eq != '\0' && k < PORT_VERSUS_NAME - 1; eq++) {
            if (*eq >= 0x20 && *eq < 0x7F && *eq != '<' && *eq != '>') {
                n[k++] = *eq;
            }
        }
        n[k] = '\0';
    }
    if (line[0] != 's' || (line[1] != '0' && line[1] != '1') || line[2] != '.') {
        return;
    }
    side = line[1] - '0';
    d = &sSetup.side[side];
    if (strcmp(line + 3, "cpu") == 0) {
        /* 0 a player; 1, 2, 3 the computer, easy, normal, hard */
        const int v = atoi(eq);
        d->controller = v > 0 ? PORT_VERSUS_COMPUTER : PORT_VERSUS_LOCAL;
        d->skill = v > 0 ? v - 1 : PORT_VERSUS_NORMAL;
    } else if (strcmp(line + 3, "level") == 0) {
        d->level = atoi(eq);
    } else if (strcmp(line + 3, "ups") == 0) {
        sscanf(eq, "%d,%d,%d", &d->hpUps, &d->fpUps, &d->bpUps);
    } else if (strcmp(line + 3, "gear") == 0) {
        d->gear = atoi(eq);
    } else if (strcmp(line + 3, "rank") == 0) {
        d->partnerRank = atoi(eq);
    } else if (strcmp(line + 3, "partners") == 0) {
        short p[PORT_VERSUS_PARTNERS] = {0};
        int k;
        readList(eq, p, PORT_VERSUS_PARTNERS);
        for (k = 0; k < PORT_VERSUS_PARTNERS; k++) {
            d->partners[k] = p[k];
        }
    } else if (strcmp(line + 3, "badges") == 0) {
        memset(d->badges, 0, sizeof(d->badges));
        readList(eq, d->badges, PORT_VERSUS_BADGES);
    } else if (strcmp(line + 3, "items") == 0) {
        memset(d->items, 0, sizeof(d->items));
        readList(eq, d->items, PORT_VERSUS_ITEMS);
    }
}

/* whatever the text says, a set-up the page can show */
static void clampSetup(void) {
    int side;
    for (side = 0; side < 2; side++) {
        PortVersusSide* d = &sSetup.side[side];
        d->level = d->level < 1 ? 1 : d->level > 30 ? 30 : d->level;
        d->gear = d->gear < 1 ? 1 : d->gear > 3 ? 3 : d->gear;
        d->partnerRank = d->partnerRank < 0 ? 0 : d->partnerRank > 2 ? 2 : d->partnerRank;
        /* (each alone first: three large ones from a crafted text would overflow the sum) */
        if (d->hpUps < 0 || d->fpUps < 0 || d->bpUps < 0 || d->hpUps > 29 || d->fpUps > 29 || d->bpUps > 29 ||
            d->hpUps + d->fpUps + d->bpUps > d->level - 1) {
            d->hpUps = d->level - 1;
            d->fpUps = d->bpUps = 0;
        }
        portVersusGameClamp(d);
        if (side == 0 || d->controller != PORT_VERSUS_COMPUTER) {
            d->controller = PORT_VERSUS_LOCAL; /* (the computer plays Luigi's side only) */
        }
        d->skill = d->skill < PORT_VERSUS_EASY ? PORT_VERSUS_EASY : d->skill > PORT_VERSUS_HARD ? PORT_VERSUS_HARD : d->skill;
    }
    sSetup.rules.turnTimer = sSetup.rules.turnTimer < 0 ? 0 : sSetup.rules.turnTimer > 120 ? 120 : sSetup.rules.turnTimer;
    sSetup.rules.stage = sSetup.rules.stage < 0 || sSetup.rules.stage >= PORT_VERSUS_STAGES ? 0 : sSetup.rules.stage;
    if (sSetup.rules.format != PORT_VERSUS_FORMAT_BO3 && sSetup.rules.format != PORT_VERSUS_FORMAT_BO5 &&
        sSetup.rules.format != PORT_VERSUS_FORMAT_KING && sSetup.rules.format != PORT_VERSUS_FORMAT_ROBIN) {
        sSetup.rules.format = PORT_VERSUS_FORMAT_ONE;
    }
    sSetup.rules.entrants = sSetup.rules.entrants < 2                      ? 2
                            : sSetup.rules.entrants > PORT_VERSUS_ENTRANTS ? PORT_VERSUS_ENTRANTS
                                                                           : sSetup.rules.entrants;
}

static void readSetup(void) {
    char path[512], line[512];
    FILE* f;
    sSetupRead = 1;
    portVersusSetupDefaults(&sSetup);
    setupPath(path, sizeof(path));
    if ((f = portKeptOpen(path, "r", &sSetupRead)) != NULL) {
        while (fgets(line, sizeof(line), f) != NULL) {
            parseLine(line);
        }
        fclose(f);
    }
    clampSetup();
}

/* an online session's set-up kept for the run, not this player's versus.txt */
static int sHeld;

PortVersusSetup* portVersusSetup(void) {
    if (!sSetupRead) {
        readSetup();
    }
    return &sSetup;
}

void portVersusSetupForSession(const char* text, unsigned len, int hold) {
    char line[512];
    unsigned at = 0;
    portVersusSetupDefaults(&sSetup);
    while (text != NULL && at < len) {
        unsigned n = 0;
        while (at < len && text[at] != '\n') {
            if (n + 1 < sizeof(line)) {
                line[n++] = text[at];
            }
            at++;
        }
        at++;
        line[n] = '\0';
        parseLine(line);
    }
    clampSetup();
    sSetupRead = 1;
    sHeld = hold;
}

/* text appended at out + *at (kept within size) */
static void put(char* out, unsigned size, unsigned* at, const char* fmt, ...) {
    va_list ap;
    int n;
    if (*at >= size) {
        return;
    }
    va_start(ap, fmt);
    n = vsnprintf(out + *at, size - *at, fmt, ap);
    va_end(ap);
    if (n > 0) {
        *at = *at + (unsigned)n < size ? *at + (unsigned)n : size - 1;
    }
}

static void putList(char* out, unsigned size, unsigned* at, const char* key, int side, const short* v, int n) {
    int k, first = 1;
    put(out, size, at, "s%d.%s=", side, key);
    for (k = 0; k < n; k++) {
        if (v[k] != 0) {
            put(out, size, at, first ? "%d" : ",%d", v[k]);
            first = 0;
        }
    }
    put(out, size, at, "\n");
}

int portVersusSetupText(char* out, unsigned size) {
    const PortVersusSetup* s = portVersusSetup();
    unsigned at = 0;
    int i;
    if (size == 0) {
        return 0;
    }
    out[0] = '\0';
    put(out, size, &at, "stage=%d\ntimer=%d\nluck=%d\nshowko=%d\n", s->rules.stage, s->rules.turnTimer,
        s->rules.luckBadges, s->rules.showstopperKo);
    /* the Showdown's, only when not the default (otherwise the text is as it was before the Showdown) */
    if (s->rules.format != PORT_VERSUS_FORMAT_ONE) {
        put(out, size, &at, "format=%d\n", s->rules.format);
    }
    if (!s->rules.cards || !s->rules.underdog || !s->rules.crowd) {
        put(out, size, &at, "cards=%d\nunderdog=%d\ncrowd=%d\n", s->rules.cards, s->rules.underdog, s->rules.crowd);
    }
    if (s->rules.entrants != 3) {
        put(out, size, &at, "entrants=%d\n", s->rules.entrants);
    }
    for (i = 0; i < PORT_VERSUS_ENTRANTS; i++) {
        if (s->rules.names[i][0] != '\0') {
            put(out, size, &at, "name%d=%s\n", i, s->rules.names[i]);
        }
    }
    for (i = 0; i < 2; i++) {
        const PortVersusSide* d = &s->side[i];
        short p[PORT_VERSUS_PARTNERS];
        int k;
        put(out, size, &at, "s%d.level=%d\ns%d.ups=%d,%d,%d\ns%d.gear=%d\ns%d.rank=%d\ns%d.cpu=%d\n", i, d->level, i,
            d->hpUps, d->fpUps, d->bpUps, i, d->gear, i, d->partnerRank, i,
            d->controller == PORT_VERSUS_COMPUTER ? d->skill + 1 : 0);
        for (k = 0; k < PORT_VERSUS_PARTNERS; k++) {
            p[k] = (short)d->partners[k];
        }
        putList(out, size, &at, "partners", i, p, PORT_VERSUS_PARTNERS);
        putList(out, size, &at, "badges", i, d->badges, PORT_VERSUS_BADGES);
        putList(out, size, &at, "items", i, d->items, PORT_VERSUS_ITEMS);
    }
    return (int)at;
}

void portVersusSave(void) {
    char path[512], text[2048];
    FILE* f;
    const int n = portVersusSetupText(text, sizeof(text));
    if (sHeld) {
        return; /* an online session's set-up (the host's): this player's own file stays as it was */
    }
    setupPath(path, sizeof(path));
    if ((f = portFileWriteOpen(path, "w")) == NULL) {
        return;
    }
    fwrite(text, 1, (size_t)n, f);
    portFileWriteClose(f, path);
}

/* --- the Glitz Pit Showdown --- */

/* round robin's order: each plays Mario's side and Luigi's as evenly as can be, nobody twice in a row where it
   can be helped (2 players: each side once) */
static const signed char kRobin[5][6][2] = {
    {{0}},
    {{0}},
    {{0, 1}, {1, 0}},
    {{0, 1}, {2, 0}, {1, 2}},
    {{0, 1}, {2, 3}, {0, 2}, {1, 3}, {3, 0}, {1, 2}},
};
static const int kRobinCount[5] = {0, 0, 2, 3, 6};

int portVersusShowdownOn(void) {
    return portLabOn("versus_sets");
}

int portVersusShowdownRunning(void) {
    return sShow.running;
}

int portVersusNightFormat(int format) {
    return format == PORT_VERSUS_FORMAT_KING || format == PORT_VERSUS_FORMAT_ROBIN;
}

static int setFormat(int format) {
    return format == PORT_VERSUS_FORMAT_BO3 || format == PORT_VERSUS_FORMAT_BO5;
}

const char* portVersusCardName(int card) {
    static const char* const kNames[PORT_VERSUS_CARDS] = {
        "Plain match", "No items", "Badges off", "Partners sit out", "Boots and hammer only", "Danger!",
        "Crowd-pleaser", "Sudden death",
    };
    return card >= 0 && card < PORT_VERSUS_CARDS ? kNames[card] : "";
}

const char* portVersusCardNote(int card) {
    static const char* const kNotes[PORT_VERSUS_CARDS] = {
        "No card this bout: the set-up as it is.",
        "Both bags are empty this bout.",
        "No badges on either side this bout.",
        "Mario and Luigi fight alone this bout.",
        "Both sides with the plain boots and hammer this bout.",
        "Both sides start with a third of their HP.",
        "Both sides start with three units of Star Power.",
        "1 HP each: the first clean hit wins. Guard well!",
    };
    return card >= 0 && card < PORT_VERSUS_CARDS ? kNotes[card] : "";
}

const char* portVersusFormatName(int format) {
    switch (format) {
        case PORT_VERSUS_FORMAT_BO3: return "Best of 3";
        case PORT_VERSUS_FORMAT_BO5: return "Best of 5";
        case PORT_VERSUS_FORMAT_KING: return "Winner stays on";
        case PORT_VERSUS_FORMAT_ROBIN: return "Round robin";
        default: return "One fight";
    }
}

void portVersusEntrantName(int entrant, char* out, unsigned size, int game) {
    const PortVersusSetup* s = portVersusSetup();
    if (size == 0) {
        return;
    }
    if (entrant >= 0 && entrant < PORT_VERSUS_ENTRANTS && s->rules.names[entrant][0] != '\0') {
        snprintf(out, size, "%s", s->rules.names[entrant]);
    } else {
        snprintf(out, size, game ? portTrGame("Player %d") : portTr("Player %d"), entrant + 1);
    }
}

void portVersusShowdownInfo(PortVersusShowdownInfo* out) {
    int i;
    memset(out, 0, sizeof(*out));
    out->running = sShow.running;
    out->done = sShow.done;
    out->format = sShow.format;
    out->bout = sShow.bout;
    out->card = sShow.card;
    out->champion = sShow.done ? sShow.champion : -1;
    for (i = 0; i < 2; i++) {
        out->sideWins[i] = sShow.sideWins[i];
        out->seat[i] = sShow.seat[i];
        out->crowdNow[i] = sCrowd[i];
    }
    for (i = 0; i < PORT_VERSUS_ENTRANTS; i++) {
        out->wins[i] = sShow.wins[i];
        out->crowd[i] = sShow.crowdTotal[i];
    }
}

/* --- the record --- */

static PortVersusRecord sRecord;
static int sRecordRead;

static void recordPath(char* out, size_t size) {
    snprintf(out, size, "%s/versus_record.txt", portSettingsUserPath());
}

static void recordWrite(void);

/* (again: it couldn't be read before, and what was fought meanwhile is added to it) */
static void recordRead(void) {
    char path[512], line[128];
    FILE* f;
    int again;
    if (sRecordRead) {
        return;
    }
    sRecordRead = 1;
    recordPath(path, sizeof(path));
    again = portKeptHeld(path);
    if ((f = portKeptOpen(path, "r", &sRecordRead)) == NULL) {
        return;
    }
    while (fgets(line, sizeof(line), f) != NULL) {
        int a, b, c;
        line[strcspn(line, "\r\n")] = '\0';
        if (sscanf(line, "sets=%d,%d", &a, &b) == 2) {
            sRecord.sets[0] += a;
            sRecord.sets[1] += b;
        } else if (sscanf(line, "bouts=%d,%d", &a, &b) == 2) {
            sRecord.bouts[0] += a;
            sRecord.bouts[1] += b;
        } else if (sscanf(line, "run=%d,%d,%d", &a, &b, &c) == 3) {
            if (sRecord.run == 0) {
                sRecord.run = a;
                sRecord.runSide = b;
            }
            sRecord.bestRun = c > sRecord.bestRun ? c : sRecord.bestRun;
        } else if (sscanf(line, "nights=%d", &a) == 1) {
            sRecord.nights += a;
        } else if (strncmp(line, "champion=", 9) == 0 && sRecord.lastChampion[0] == '\0') {
            snprintf(sRecord.lastChampion, sizeof(sRecord.lastChampion), "%s", line + 9);
        }
    }
    fclose(f);
    if (again) {
        recordWrite();
    }
}

static void recordWrite(void) {
    char path[512];
    FILE* f;
    if (portReplayActive()) {
        return;
    }
    recordPath(path, sizeof(path));
    if ((f = portFileWriteOpen(path, "w")) == NULL) {
        return;
    }
    fprintf(f, "sets=%d,%d\nbouts=%d,%d\nrun=%d,%d,%d\nnights=%d\nchampion=%s\n", sRecord.sets[0], sRecord.sets[1],
            sRecord.bouts[0], sRecord.bouts[1], sRecord.run, sRecord.runSide, sRecord.bestRun, sRecord.nights,
            sRecord.lastChampion);
    portFileWriteClose(f, path);
}

void portVersusRecordGet(PortVersusRecord* out) {
    recordRead();
    *out = sRecord;
}

void portVersusSwapSides(void) {
    PortVersusSetup* s = portVersusSetup();
    PortVersusSide t = s->side[0];
    int k;
    s->side[0] = s->side[1];
    s->side[1] = t;
    /* (who plays a side stays with the side: Mario's is always a player, Luigi's may be the computer) */
    k = s->side[0].controller;
    s->side[0].controller = s->side[1].controller;
    s->side[1].controller = k;
    k = s->side[0].skill;
    s->side[0].skill = s->side[1].skill;
    s->side[1].skill = k;
    portVersusSave();
    printf("[versus] showdown: the sides' loadouts swapped\n");
    fflush(stdout);
}

/* --- the bouts --- */

static unsigned showMix(unsigned x) {
    x ^= x >> 16;
    x *= 0x7FEB352Du;
    x ^= x >> 15;
    x *= 0x846CA68Bu;
    x ^= x >> 16;
    return x;
}

/* the bout's card: none one time in three, else one of the seven, never the last bout's again */
int portVersusDrawCard(void) {
    unsigned r;
    int c, i;
    if (!sFight.rules.cards) {
        return PORT_VERSUS_CARD_NONE;
    }
    if (getenv("TTYD_VERSUS_CARD") != NULL) { /* (tests: every bout this card) */
        c = atoi(getenv("TTYD_VERSUS_CARD"));
        return c >= 0 && c < PORT_VERSUS_CARDS ? c : PORT_VERSUS_CARD_NONE;
    }
    r = showMix(sShow.seed ^ (unsigned)sShow.bout * 0x9E3779B1u);
    if (r % 3u == 0) {
        return PORT_VERSUS_CARD_NONE;
    }
    c = 1 + (int)((r >> 8) % (unsigned)(PORT_VERSUS_CARDS - 1));
    if (c == sShow.lastCard) {
        c = c % (PORT_VERSUS_CARDS - 1) + 1;
    }
    for (i = 1; i < PORT_VERSUS_CARDS && !portVersusCardCan(c); i++) {
        c = c % (PORT_VERSUS_CARDS - 1) + 1; /* (a card this game can't play: the next one it can) */
    }
    return portVersusCardCan(c) ? c : PORT_VERSUS_CARD_NONE;
}

void portVersusShowStop(const char* why) {
    if (sShow.running) {
        printf("[versus] showdown: over with no result (%s) after %d bout(s)\n", why, sShow.bout);
        fflush(stdout);
    }
    sShow.running = 0;
    sShow.done = 0;
}

/* Fight! with a Showdown format: the first bout's state (0 and why when it can't be) */
int portVersusShowBegin(const char** why) {
    const PortVersusSetup* s = portVersusSetup();
    char text[2048];
    int i, n;
    memset(&sShow, 0, sizeof(sShow));
    sShow.seat[0] = sShow.seat[1] = -1;
    sShow.underdog = -1;
    sShow.champion = -1;
    if (!portVersusShowdownOn() || (!setFormat(s->rules.format) && !portVersusNightFormat(s->rules.format))) {
        return 1; /* (one fight, as before) */
    }
    if (portVersusNightFormat(s->rules.format) && portStateSyncLinked()) {
        *why = "A night of bouts is for one screen; online, play a set.";
        return 0;
    }
    n = portVersusSetupText(text, sizeof(text));
    sShow.seed = 2166136261u;
    for (i = 0; i < n; i++) {
        sShow.seed = (sShow.seed ^ (unsigned char)text[i]) * 16777619u;
    }
    sShow.running = 1;
    sShow.format = s->rules.format;
    sShow.bout = 1;
    sShow.stage = s->rules.stage < 0 || s->rules.stage >= PORT_VERSUS_STAGES ? 0 : s->rules.stage;
    if (sShow.format == PORT_VERSUS_FORMAT_KING) {
        sShow.seat[0] = 0;
        sShow.seat[1] = 1;
        for (i = 2; i < s->rules.entrants; i++) {
            sShow.queue[sShow.queued++] = i;
        }
        sShow.holder = -1;
    } else if (sShow.format == PORT_VERSUS_FORMAT_ROBIN) {
        sShow.seat[0] = kRobin[s->rules.entrants][0][0];
        sShow.seat[1] = kRobin[s->rules.entrants][0][1];
    }
    printf("[versus] showdown: %s begins (%d players)\n", portVersusFormatName(sShow.format),
           portVersusNightFormat(sShow.format) ? s->rules.entrants : 2);
    fflush(stdout);
    return 1;
}

/* the night's champion when bouts run out: the most wins, the crowd then, the first entrant then */
static int nightLeader(int entrants) {
    int i, best = 0;
    for (i = 1; i < entrants; i++) {
        if (sShow.wins[i] > sShow.wins[best] ||
            (sShow.wins[i] == sShow.wins[best] && sShow.crowdTotal[i] > sShow.crowdTotal[best])) {
            best = i;
        }
    }
    return best;
}

/* a bout over with a winner (0 Mario's side, 1 Luigi's): 1 when another bout follows, 0 when the set or night is
   done (sShow.done, the record kept) */
int portVersusShowNext(int winner) {
    const int entrants = sFight.rules.entrants;
    const int loser = !winner;
    int i;
    if (!sShow.running) {
        return 0;
    }
    recordRead();
    sRecord.bouts[winner]++;
    sShow.lastCard = sShow.card;
    if (sShow.bout >= 1 && sShow.bout <= NIGHT_MAX) {
        sShow.boutWinner[sShow.bout - 1] = (signed char)winner;
        sShow.boutCard[sShow.bout - 1] = (signed char)sShow.card;
        sShow.boutSeat[sShow.bout - 1][0] = (signed char)sShow.seat[0];
        sShow.boutSeat[sShow.bout - 1][1] = (signed char)sShow.seat[1];
    }
    if (setFormat(sShow.format)) {
        const int need = sShow.format == PORT_VERSUS_FORMAT_BO3 ? 2 : 3;
        sShow.sideWins[winner]++;
        sShow.underdog = loser;
        printf("[versus] showdown: bout %d to %s's side, %d-%d\n", sShow.bout, winner ? "Luigi" : "Mario",
               sShow.sideWins[0], sShow.sideWins[1]);
        if (sShow.sideWins[winner] >= need) {
            sShow.champion = winner;
            sRecord.sets[winner]++;
            if (sRecord.runSide == winner && sRecord.run > 0) {
                sRecord.run++;
            } else {
                sRecord.run = 1;
                sRecord.runSide = winner;
            }
            sRecord.bestRun = sRecord.run > sRecord.bestRun ? sRecord.run : sRecord.bestRun;
            /* (no notice: the results card says it, and a two-line pill under it lost its first line, J1 r60_versus) */
        } else if (portStateSyncOn() || portStateSyncLinked()) {
            /* (online the card waits for the set's end (showdownCard): the bout said by the notice meanwhile) */
            portCoopNotice(winner ? "Luigi's side takes the bout." : "Mario's side takes the bout.");
        }
    } else {
        const int w = sShow.seat[winner], l = sShow.seat[loser];
        for (i = 0; i < 2; i++) {
            sShow.crowdTotal[sShow.seat[i]] += sCrowd[i];
        }
        sShow.wins[w]++;
        printf("[versus] showdown: bout %d to player %d (over player %d)\n", sShow.bout, w + 1, l + 1);
        if (sShow.format == PORT_VERSUS_FORMAT_KING) {
            if (sShow.holder == w) {
                sShow.streak++;
            } else {
                sShow.holder = w;
                sShow.streak = 1;
            }
            if (sShow.streak >= KING_STREAK) {
                sShow.champion = w;
            } else if (sShow.bout >= NIGHT_MAX) {
                sShow.champion = nightLeader(entrants);
            } else {
                /* the loser to the back of the line; the next challenger takes the loser's side */
                sShow.queue[sShow.queued++] = l;
                sShow.seat[loser] = sShow.queue[0];
                for (i = 1; i < sShow.queued; i++) {
                    sShow.queue[i - 1] = sShow.queue[i];
                }
                sShow.queued--;
            }
        } else {
            sShow.pair++;
            if (sShow.pair >= kRobinCount[entrants]) {
                sShow.champion = nightLeader(entrants);
            } else {
                sShow.seat[0] = kRobin[entrants][sShow.pair][0];
                sShow.seat[1] = kRobin[entrants][sShow.pair][1];
            }
        }
        if (sShow.champion >= 0) {
            sRecord.nights++;
            portVersusEntrantName(sShow.champion, sRecord.lastChampion, sizeof(sRecord.lastChampion), 0);
            portCoopNotice(sShow.format == PORT_VERSUS_FORMAT_KING ? "A new champion of the ring!"
                                                                   : "The round robin is over!");
        } else {
            portCoopNotice("Next bout: pass the controllers!");
        }
    }
    recordWrite();
    if (sShow.champion >= 0) {
        if (portVersusNightFormat(sShow.format)) {
            printf("[versus] showdown: %s over, champion player %d (%s), %d bout(s)\n",
                   portVersusFormatName(sShow.format), sShow.champion + 1, sRecord.lastChampion, sShow.bout);
        } else {
            printf("[versus] showdown: %s over, %s's side wins it %d-%d\n", portVersusFormatName(sShow.format),
                   sShow.champion ? "Luigi" : "Mario", sShow.sideWins[0], sShow.sideWins[1]);
        }
        fflush(stdout);
        sShow.running = 0;
        sShow.done = 1;
        return 0;
    }
    sShow.bout++;
    sShow.stage = (sShow.stage + 1) % PORT_VERSUS_STAGES;
    fflush(stdout);
    return 1;
}
