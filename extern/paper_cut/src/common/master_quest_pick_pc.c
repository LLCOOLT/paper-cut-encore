/* Master Quest's sets (core/include/port/master_quest.h): which set is in play (the settings, the text format, codes and
 * the custom list: master_quest_sets_pc.c). The battle side is each game's own (Paper Cut's:
 * port/src/aurora/master_quest_aurora.c). */
#include "port/master_quest.h"
#include "port/master_quest_sets.h"
#include "port/remix2.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* --- the settings ---------------------------------------------------------- */

/* (Remix v2: any remixed fights or traits, the old switch counted: core/include/port/remix2.h) */
int portMasterQuestOn(void) {
    portMasterQuestDeclare();
    return portRemix2Fights() != PORT_RX_FIGHTS_GAME || portRemix2Traits();
}

static PortMqSet sCurated, sCustom;
/* the host's set for the run: put in place on the online thread (the lobby), read on the game's: parsed
 * into the buffer not in use, then sRunState (__atomic) names it, so the game never reads half a set */
static PortMqSet sRunSet[2];
static int sCuratedState; /* 0 not read, 1 good, -1 bad */
static unsigned sCustomHash;
static int sCustomSeen = -1;
static int sCustomGood;
static int sRunState; /* __atomic: 0 none, 1 the host's set (in sRunSet[bit 4]), 2 the host's curated set */

static const PortMqSet* curated(void) {
    if (sCuratedState == 0) {
        char err[200];
        sCuratedState = portMasterQuestParse(portMasterQuestCuratedText(), &sCurated, err, sizeof(err)) ? 1 : -1;
        if (sCuratedState < 0) {
            fprintf(stdout, "[master quest] the curated set: %s\n", err);
        }
    }
    return sCuratedState > 0 ? &sCurated : NULL;
}

typedef struct Find {
    unsigned hash;
    int found;
} Find;

static int findCustom(char* text, const char* line, void* user) {
    Find* f = (Find*)user;
    (void)line;
    if (text != NULL && portMasterQuestHash(text) == f->hash) {
        f->found = portMasterQuestParse(text, &sCustom, NULL, 0);
        free(text);
        return 0;
    }
    free(text);
    return 1;
}

void portMasterQuestSetForRun(const char* text, size_t len) {
    char* copy;
    /* the buffer the game isn't reading */
    const int spare = (__atomic_load_n(&sRunState, __ATOMIC_ACQUIRE) & 16) ? 0 : 1;
    if (text == NULL || len == 0) {
        __atomic_store_n(&sRunState, 2, __ATOMIC_RELEASE);
        return;
    }
    copy = (char*)malloc(len + 1);
    if (copy == NULL) {
        __atomic_store_n(&sRunState, 2, __ATOMIC_RELEASE);
        return;
    }
    memcpy(copy, text, len);
    copy[len] = '\0';
    __atomic_store_n(&sRunState, portMasterQuestParse(copy, &sRunSet[spare], NULL, 0) ? 1 | (spare << 4) : 2,
                     __ATOMIC_RELEASE);
    free(copy);
}

void portMasterQuestRunEnd(void) {
    __atomic_store_n(&sRunState, 0, __ATOMIC_RELEASE);
}

/* --- Remix v2's sets (core/include/port/remix2.h): its fights' lines and the curated set's traits ------- */

static const char kRemixed[] =
#include "remix2_sets.inc"
    ;

const char* portRemix2RemixedText(void) {
    return kRemixed;
}

/* text's lines that start with what, appended to out (at its end at); the new end */
static size_t keepLines(const char* text, const char* what, char* out, size_t at, size_t size) {
    const size_t n = strlen(what);
    while (*text != '\0') {
        const char* end = strchr(text, '\n');
        const size_t len = end != NULL ? (size_t)(end - text) + 1 : strlen(text);
        if (strncmp(text, what, n) == 0 && at + len + 1 < size) {
            memcpy(out + at, text, len);
            at += len;
            out[at] = '\0';
        }
        text += len;
    }
    return at;
}

/* parsed once each: [fights: 0 the game's, 1 Remixed, 2 Master Quest][traits] */
static PortMqSet sRx[3][2];
static signed char sRxState[3][2]; /* 0 not read, 1 good, -1 bad */

static const PortMqSet* remix2Set(int fights, int traits) {
    if (sRxState[fights][traits] == 0) {
        static char sText[PORT_MQ_TEXT_MAX];
        char err[200];
        size_t at = (size_t)snprintf(sText, sizeof(sText), "name %s\n", fights == 2 ? "Master Quest" : "Remix");
        if (fights == 1) {
            at = keepLines(kRemixed, "fight ", sText, at, sizeof(sText));
        } else if (fights == 2) {
            at = keepLines(portMasterQuestCuratedText(), "fight ", sText, at, sizeof(sText));
        }
        if (traits) {
            at = keepLines(portMasterQuestCuratedText(), "enemy ", sText, at, sizeof(sText));
        }
        (void)at;
        sRxState[fights][traits] = portMasterQuestParse(sText, &sRx[fights][traits], err, sizeof(err)) ? 1 : -1;
        if (sRxState[fights][traits] < 0) {
            fprintf(stdout, "[remix] the set (fights %d, traits %d): %s\n", fights, traits, err);
        }
    }
    return sRxState[fights][traits] > 0 ? &sRx[fights][traits] : NULL;
}

static const PortMqSet* customSet(void);

/* the Legend difficulty's (port/include/port/legend_mode.h): the curated set's enemy lines as move sets only, their
 * statuses, element and piercing; no HP or attack changes (Legend's own 3x), no variants, no formations */
const PortMqSet* portMasterQuestLegendSet(void) {
    static PortMqSet sLegend;
    static signed char sState; /* 0 not made, 1 good, -1 bad */
    if (sState == 0) {
        const PortMqSet* traits = remix2Set(0, 1);
        int i;
        sState = traits != NULL ? 1 : -1;
        if (traits != NULL) {
            sLegend = *traits;
            snprintf(sLegend.name, sizeof(sLegend.name), "Legend");
            sLegend.fightCount = 0;
            sLegend.variantCount = 0;
            for (i = 0; i < sLegend.enemyCount; i++) {
                PortMqEnemy* e = &sLegend.enemies[i];
                e->hpAdd = 0;
                e->hpPercent = 100;
                e->atkAdd = 0;
                e->variant = 0;
            }
            fprintf(stdout, "[master quest] Legend's move sets: %d enemy lines\n", sLegend.enemyCount);
        }
    }
    return sState > 0 ? &sLegend : NULL;
}

const PortMqSet* portRemix2Set(void) {
    const int fights = portRemix2Fights(), traits = portRemix2Traits();
    if (fights == PORT_RX_FIGHTS_CUSTOM) {
        return customSet();
    }
    if (fights == PORT_RX_FIGHTS_GAME && !traits) {
        return NULL;
    }
    return remix2Set(fights, traits);
}

const PortMqSet* portMasterQuestActive(void) {
    const int run = __atomic_load_n(&sRunState, __ATOMIC_ACQUIRE);
    portMasterQuestDeclare();
    if (!portMasterQuestOn()) {
        return NULL;
    }
    if (portRemix2Fights() != PORT_RX_FIGHTS_CUSTOM) {
        return portRemix2Set(); /* (Remixed, Master Quest's own, or traits alone: built in, the same everywhere) */
    }
    /* a custom set: a replay's (the recording keeps its text), else the file's */
    if ((run & 15) == 1) {
        return &sRunSet[run >> 4];
    }
    if ((run & 15) == 2 || *gPortMasterQuestSet == 0) {
        return curated();
    }
    return customSet();
}

/* the custom set master_quest_set names (the curated set when it isn't in the file) */
static const PortMqSet* customSet(void) {
    int version;
    if (*gPortMasterQuestSet == 0) {
        return curated();
    }
    version = __atomic_load_n(&gPortMasterQuestVersion, __ATOMIC_SEQ_CST);
    if ((unsigned)*gPortMasterQuestSet != sCustomHash || sCustomSeen != version) {
        Find f;
        f.hash = (unsigned)*gPortMasterQuestSet;
        f.found = 0;
        portMasterQuestEachInFile(findCustom, &f);
        sCustomHash = f.hash;
        sCustomSeen = version;
        sCustomGood = f.found;
        if (!f.found) {
            fprintf(stdout, "[master quest] set %06X isn't in master_quest_sets.txt: the curated set\n", f.hash);
        }
    }
    return sCustomGood ? &sCustom : curated();
}
