/* Chapter select's records and the names of its splits (core/include/port/playmodes.h): what the Playbill's pages, the
 * boards and the recording tools read. The replays themselves are the game's half
 * (port/src/aurora/chapters_aurora.c), which has each split's step of the story and writes the records as one ends. */
#include "port/replay.h"
#include "port/chapter_records.h"
#include "port/file_pc.h"
#include "port/file_write.h"
#include "port/labs.h"
#include "port/playmodes.h"
#include "port/record_file.h"
#include "port/settings.h"

#include <stdio.h>
#include <string.h>

#define SPLITS PORT_CHAPTER_SPLITS

/* Named as the chapter's own beats are called */
static const char* const kSplitNames[PORT_CHAPTERS + 1][SPLITS] = {
    {NULL},
    {"Petalburg",
     "Koops joins",
     "Hooktail Castle",
     "Hooktail beaten",
     "The Thousand-Year Door"},
    {"The Great Tree",
     "Flurrie joins",
     "The blue cell",
     "Super Boots",
     "Magnus beaten"},
    {"The first match",
     "Super Hammer",
     "Champion",
     "Grubba beaten",
     "Back in Rogueport"},
    {"The Shop Key",
     "Creepy Steeple",
     "Vivian joins",
     "The Ruby Star",
     "Bobbery"},
    {"Keelhaul Key",
     "Bobbery joins",
     "Pirate's Grotto",
     "Cortez",
     "Crump beaten"},
    {"The first day",
     "Riverside Station",
     "The second day",
     "Poshley Heights",
     "The Garnet Star"},
    {"Fahr Outpost",
     "To the moon",
     "The X-Naut Fortress",
     "Crump beaten",
     "The pedestal"},
    {"Gloomtail",
     "The new path",
     "The Queen's chamber",
     "Grodus",
     "The Shadow Queen"},
};

/* --- records (<user>/chapter_records.txt: this computer's) --- */
static PortChapterRecord sRec[PORT_CHAPTERS + 1][PORT_CHAPTER_KITS];
static unsigned sStamps[PORT_CHAPTERS + 1];
static int sRecLoaded;

static void recPath(char* out, size_t size) {
    snprintf(out, size, "%s/chapter_records.txt", portSettingsUserPath());
}

/* the file's line of a chapter and kit, r, joined to what a run made here while the file couldn't be read */
static void recJoin(PortChapterRecord* to, const PortChapterRecord* r) {
    if (r->best != 0 && (to->best == 0 || r->best < to->best)) {
        to->best = r->best;
        memcpy(to->splits, r->splits, sizeof(to->splits));
    }
    to->pieces = r->pieces > to->pieces ? r->pieces : to->pieces;
    to->shines = r->shines > to->shines ? r->shines : to->shines;
    to->clears += r->clears;
    if (r->fewestBattles >= 0 && (to->fewestBattles < 0 || r->fewestBattles < to->fewestBattles)) {
        to->fewestBattles = r->fewestBattles;
    }
}

void portChapterRecordsLoad(void) {
    static int sBegun;
    char path[1024], line[256];
    FILE* f;
    int c, k;
    if (sRecLoaded) {
        return;
    }
    sRecLoaded = 1;
    for (c = 0; c <= PORT_CHAPTERS && !sBegun; c++) {
        for (k = 0; k < PORT_CHAPTER_KITS; k++) {
            sRec[c][k].fewestBattles = -1;
        }
    }
    sBegun = 1;
    recPath(path, sizeof(path));
    f = portKeptOpen(path, "r", &sRecLoaded);
    if (f == NULL) {
        return;
    }
    /* "record CHAPTER KIT BEST S1 S2 S3 S4 S5 PIECES SHINES CLEARS FEWEST" and "stamps CHAPTER MASK" */
    while (fgets(line, sizeof(line), f) != NULL) {
        PortChapterRecord r;
        unsigned mask;
        if (sscanf(line, "record %d %d %u %u %u %u %u %u %d %d %d %d", &c, &k, &r.best, &r.splits[0], &r.splits[1],
                   &r.splits[2], &r.splits[3], &r.splits[4], &r.pieces, &r.shines, &r.clears, &r.fewestBattles) == 12 &&
            c >= 1 && c <= PORT_CHAPTERS && k >= 0 && k < PORT_CHAPTER_KITS) {
            recJoin(&sRec[c][k], &r);
        } else if (sscanf(line, "stamps %d %u", &c, &mask) == 2 && c >= 1 && c <= PORT_CHAPTERS) {
            sStamps[c] |= mask & ((1u << PORT_CHAPTER_STAMPS) - 1);
        }
    }
    fclose(f);
}

void portChapterRecordsSave(void) {
    char path[1024];
    FILE* f;
    int c, k;
    if (portReplayApart()) {
        return; /* (watched or raced: a run of someone's, not this player's) */
    }
    portChapterRecordsLoad();
    recPath(path, sizeof(path));
    f = sRecLoaded ? portFileWriteOpen(path, "w") : NULL; /* (never over records not read yet) */
    if (f == NULL) {
        portRecordOwedDevice(portChapterRecordsSave);
        return;
    }
    fprintf(f, "# Chapter select's records (Paper Cut): best times in game frames (60 a second)\n");
    for (c = 1; c <= PORT_CHAPTERS; c++) {
        for (k = 0; k < PORT_CHAPTER_KITS; k++) {
            const PortChapterRecord* r = &sRec[c][k];
            if (r->clears > 0 || r->pieces > 0 || r->shines > 0) {
                fprintf(f, "record %d %d %u %u %u %u %u %u %d %d %d %d\n", c, k, r->best, r->splits[0], r->splits[1],
                        r->splits[2], r->splits[3], r->splits[4], r->pieces, r->shines, r->clears, r->fewestBattles);
            }
        }
        if (sStamps[c] != 0) {
            fprintf(f, "stamps %d %u\n", c, sStamps[c]);
        }
    }
    if (!portFileWriteClose(f, path)) {
        portRecordOwedDevice(portChapterRecordsSave);
    }
}

PortChapterRecord* portChapterRecord(int chapter, int kit) {
    portChapterRecordsLoad();
    return &sRec[chapter][kit];
}

void portChapterStampsAdd(int chapter, unsigned stamps) {
    portChapterRecordsLoad();
    sStamps[chapter] |= stamps;
}

void portChapterClock(unsigned frames, char* out, size_t size) {
    const unsigned cs = frames % 60u * 100u / 60u, s = frames / 60u;
    snprintf(out, size, "%u:%02u:%02u.%02u", s / 3600u, s / 60u % 60u, s % 60u, cs);
}

int portChapterV2(void) {
    return portLabOn("chapters2");
}

const char* portChapterSplitName(int chapter, int i) {
    return chapter >= 1 && chapter <= PORT_CHAPTERS && i >= 0 && i < SPLITS ? kSplitNames[chapter][i] : NULL;
}

unsigned portChapterStamps(int chapter) {
    portChapterRecordsLoad();
    return chapter >= 1 && chapter <= PORT_CHAPTERS ? sStamps[chapter] : 0;
}

unsigned portChapterBest(int chapter, int kit) {
    portChapterRecordsLoad();
    return chapter >= 1 && chapter <= PORT_CHAPTERS && kit >= 0 && kit < PORT_CHAPTER_KITS ? sRec[chapter][kit].best
                                                                                           : 0;
}

int portChapterClockShown(void) {
    const int* v = portSettingsFind("chapter_clock");
    return v == NULL || *v != 0;
}

/* the replay clock shown over play (the Replay clock setting; it counts either way) */
