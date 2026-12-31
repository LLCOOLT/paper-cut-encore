/* What a save file keeps beside its save (core/include/port/file_notes.h): its badge loadouts, the tracks and scenes it has
 * heard and seen, the fortunes told, the Troubles' hints bought. A text file in the user folder, never in the save. */
#include "port/chapter_goods.h"
#include "port/file_notes.h"
#include "port/file_pc.h"
#include "port/file_write.h"
#include "port/gameplus.h"
#include "port/practice.h"
#include "port/qol.h"
#include "port/record_file.h"
#include "port/replay.h"
#include "port/troubles_more.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

PortFileNotes gPortFileNotes = {-1};
#define sFile gPortFileNotes
#define fileWrite portFileNotesWrite
#define fileLoad portFileNotesLoad

static void filePath(char* out, size_t size, int slot) {
    const char* v = portFileNotesRelease();
    snprintf(out, size, "%s/gameplus_%s_file%d.txt", portPracticeUserDir(), v, slot + 1);
}

static int sNewIn = -1; /* the slot a new game was begun in, while what it has there hasn't been looked at */

void portFileNotesWrite(void) {
    char path[512];
    FILE* f;
    int i, j, heard;
    if (sFile.slot < 0 || portReplayApart()) {
        return; /* (a replay watched, a ghost raced: that game's file isn't the player's in the slot) */
    }
    filePath(path, sizeof(path), sFile.slot);
    f = portFileWriteOpen(path, "w");
    if (f == NULL) {
        portRecordOwed(fileWrite);
        return;
    }
    fprintf(f, "heard=");
    for (heard = PORT_NOTES_BGM_MOST; heard > PORT_NOTES_BGM_WORDS && sFile.heard[heard - 1] == 0; heard--) {
    }
    for (i = 0; i < heard; i++) {
        fprintf(f, "%s%08x", i ? "," : "", (unsigned)sFile.heard[i]);
    }
    fprintf(f, "\n");
    fprintf(f, "seen=%08x,%08x\n", (unsigned)sFile.seen[0], (unsigned)sFile.seen[1]);
    if (sFile.inn[0] != 0 || sFile.inn[1] != 0) {
        fprintf(f, "inn=%08x,%08x\n", (unsigned)sFile.inn[0], (unsigned)sFile.inn[1]);
    }
    fprintf(f, "stock=%d\n", sFile.stock);
    fprintf(f, "tattle=");
    for (i = 0; i < sFile.tattles; i++) {
        fprintf(f, "%s%08x", i ? "," : "", (unsigned)sFile.tattle[i]);
    }
    fprintf(f, "\n");
    for (i = 0; i < PORT_FORTUNE_COUNT; i++) {
        if (sFile.fortunes[i][0] != '\0') {
            fprintf(f, "fortune%d=%s\n", i, sFile.fortunes[i]);
        }
    }
    for (i = 0; i < PORT_LOADOUT_COUNT; i++) {
        const PortLoadout* l = &sFile.loadouts[i];
        fprintf(f, "loadout%d=%s\nbadges%d=", i, l->name, i);
        for (j = 0; j < l->count; j++) {
            fprintf(f, "%s%d", j ? "," : "", l->badges[j]);
        }
        fprintf(f, "\n");
    }
    for (i = 0; i < 3; i++) {
        if (sFile.coopSet[i] > 0) {
            fprintf(f, "coopset%d=%d\n", i + 2, sFile.coopSet[i]);
        }
    }
    if (sFile.hadKnown) {
        fprintf(f, "had=%d,%d,%x\n", sFile.hadPieces, sFile.hadSprites, (unsigned)sFile.hadChapters);
    }
    for (i = 0; i < PORT_NOTES_ART_WORDS && sFile.art[i] == 0; i++) {
    }
    if (i < PORT_NOTES_ART_WORDS) {
        fprintf(f, "art=");
        for (i = 0; i < PORT_NOTES_ART_WORDS; i++) {
            fprintf(f, "%s%08x", i > 0 ? "," : "", (unsigned)sFile.art[i]);
        }
        fprintf(f, "\n");
    }
    for (i = 1; i <= 30 && sFile.troubleHint[i] == 0; i++) {
    }
    if (i <= 30) {
        fprintf(f, "hints=");
        for (i = 1; i <= 30; i++) {
            fprintf(f, "%s%d", i > 1 ? "," : "", sFile.troubleHint[i]);
        }
        fprintf(f, "\n");
    }
    if (!portFileWriteClose(f, path)) {
        portRecordOwed(fileWrite);
    }
}

static void fileEmpty(void);

/* reads what slot's file keeps (nothing when there is no file yet) */
static void fileRead(int slot) {
    char path[512], line[PORT_TATTLE_MAX * 9 + 64];
    int read;
    FILE* f;
    memset(&sFile, 0, sizeof(sFile));
    sFile.slot = slot;
    filePath(path, sizeof(path), slot);
    f = portKeptOpen(path, "r", &read);
    if (!read) {
        sFile.slot = -1; /* (there, but it can't be read now: asked for again, never written over) */
    } else if (f == NULL) {
        sNewIn = -1;
    }
    if (f == NULL) {
        return;
    }
    while (fgets(line, sizeof(line), f) != NULL) {
        char* eq = strchr(line, '=');
        char* v;
        int i;
        line[strcspn(line, "\r\n")] = '\0';
        if (eq == NULL) {
            continue;
        }
        *eq = '\0';
        v = eq + 1;
        if (!strcmp(line, "heard")) {
            for (i = 0; i < PORT_NOTES_BGM_MOST && *v != '\0'; i++) {
                sFile.heard[i] = (unsigned int)strtoul(v, &v, 16);
                v += *v == ',';
            }
        } else if (!strcmp(line, "seen")) {
            for (i = 0; i < 2 && *v != '\0'; i++) {
                sFile.seen[i] = (unsigned int)strtoul(v, &v, 16);
                v += *v == ',';
            }
        } else if (!strcmp(line, "inn")) {
            for (i = 0; i < 2 && *v != '\0'; i++) {
                sFile.inn[i] = (unsigned int)strtoul(v, &v, 16);
                v += *v == ',';
            }
        } else if (!strcmp(line, "had")) {
            unsigned chapters = 0;
            sFile.hadKnown = sscanf(v, "%d,%d,%x", &sFile.hadPieces, &sFile.hadSprites, &chapters) == 3;
            sFile.hadChapters = chapters;
        } else if (!strcmp(line, "hints")) {
            for (i = 1; i <= 30 && *v != '\0'; i++) {
                const long step = strtol(v, &v, 10);
                sFile.troubleHint[i] = step > 0 && step < 10 ? (unsigned char)step : 0;
                v += *v == ',';
            }
        } else if (!strcmp(line, "art")) {
            for (i = 0; i < PORT_NOTES_ART_WORDS && *v != '\0'; i++) {
                sFile.art[i] = (unsigned int)strtoul(v, &v, 16);
                v += *v == ',';
            }
        } else if (!strcmp(line, "stock")) {
            sFile.stock = atoi(v);
        } else if (!strcmp(line, "tattle")) {
            while (*v != '\0' && sFile.tattles < PORT_TATTLE_MAX) {
                char* end;
                const unsigned int t = (unsigned int)strtoul(v, &end, 16);
                if (end == v) {
                    v++; /* (not a number: skipped, not kept as a 0) */
                    continue;
                }
                v = end;
                sFile.tattle[sFile.tattles++] = t;
                v += *v == ',';
            }
        } else if (!strncmp(line, "coopset", 7)) {
            i = atoi(line + 7) - 2;
            if (i >= 0 && i < 3 && atoi(v) >= 0 && atoi(v) <= PORT_LOADOUT_COUNT) {
                sFile.coopSet[i] = atoi(v);
            }
        } else if (!strncmp(line, "fortune", 7)) {
            i = atoi(line + 7);
            if (i >= 0 && i < PORT_FORTUNE_COUNT) {
                snprintf(sFile.fortunes[i], sizeof(sFile.fortunes[i]), "%s", v);
            }
        } else if (!strncmp(line, "loadout", 7)) {
            i = atoi(line + 7);
            if (i >= 0 && i < PORT_LOADOUT_COUNT) {
                snprintf(sFile.loadouts[i].name, PORT_LOADOUT_NAME, "%s", v);
            }
        } else if (!strncmp(line, "badges", 6)) {
            PortLoadout* l;
            i = atoi(line + 6);
            if (i < 0 || i >= PORT_LOADOUT_COUNT) {
                continue;
            }
            l = &sFile.loadouts[i];
            while (*v != '\0' && l->count < PORT_LOADOUT_MAX) {
                char* end;
                const long id = strtol(v, &end, 10);
                if (end == v) {
                    v++; /* (not a number: a space, a stray letter in a hand-edited file) skipped */
                    continue;
                }
                v = end;
                if (id >= PORT_NOTES_BADGE_MIN && id < PORT_NOTES_BADGE_MAX) {
                    l->badges[l->count++] = (short)id;
                }
                v += *v == ',';
            }
        }
    }
    fclose(f);
    if (sNewIn == slot) {
        fileEmpty();
    }
}

/* the file in the slot being played, read once per slot; FALSE when no game runs */
int portFileNotesLoad(void) {
    int slot;
    if (!portFileNotesPlaying(&slot)) {
        return 0;
    }
    if (sFile.slot != slot) {
        fileRead(slot);
        if (sFile.slot < 0) {
            return 0;
        }
    }
    if (!sFile.hadKnown) {
        portFileNotesHad(); /* (a file from before 0.7.1, or a new one, played for the first time) */
    }
    return 1;
}

/* Emptied at the first look that can read it, once the new game is loaded: until then the slot may have the last file's
 * own yet, on its way into Save files with that file (a record of it held by another program) */
void portFileNotesNewGame(int slot) {
    sFile.slot = -1;
    sNewIn = slot;
}

static void fileEmpty(void) {
    sNewIn = -1;
    memset(sFile.heard, 0, sizeof(sFile.heard)); /* the loadouts stay: they are the player's */
    memset(sFile.seen, 0, sizeof(sFile.seen));
    memset(sFile.inn, 0, sizeof(sFile.inn));
    memset(sFile.art, 0, sizeof(sFile.art));
    memset(sFile.troubleHint, 0, sizeof(sFile.troubleHint));
    memset(sFile.fortunes, 0, sizeof(sFile.fortunes));
    sFile.stock = 0;
    sFile.tattles = 0;
    sFile.hadKnown = 1; /* (a new game had nothing open before) */
    sFile.hadPieces = sFile.hadSprites = 0;
    sFile.hadChapters = 0;
    fileWrite();
}

/* --- Partner chats at inns heard on this file (inn_chats_pc.c) --- */

int portInnChatHeard(int id, int mark) {
    int was;
    if (id < 0 || id >= 64 || !fileLoad()) {
        return 1;
    }
    was = (sFile.inn[id / 32] >> (id % 32)) & 1;
    if (mark && !was) {
        sFile.inn[id / 32] |= 1u << (id % 32);
        fileWrite();
    }
    return was;
}

/* --- Scenes seen on this file (Skip repeated scenes, qol_pc.c) --- */

int portSceneSeen(int id, int mark) {
    int was;
    if (id < 0 || id >= 64) {
        return 0;
    }
    if (mark) {
        portSceneSeenEver(id, 1); /* (every mark also counts for the whole device) */
    }
    if (!fileLoad()) {
        return 0;
    }
    was = (sFile.seen[id / 32] >> (id % 32)) & 1;
    if (mark && !was) {
        sFile.seen[id / 32] |= 1u << (id % 32);
        fileWrite();
    }
    return was;
}

/* --- Merluvlee's readings on this file (Notes, qol_pc.c) --- */

void portFortuneRecord(const char* label) {
    int i;
    if (label == NULL || label[0] == '\0' || strlen(label) >= sizeof(sFile.fortunes[0]) || !fileLoad()) {
        return;
    }
    for (i = 0; i < PORT_FORTUNE_COUNT - 1 && strcmp(sFile.fortunes[i], label) != 0; i++) {
    }
    memmove(sFile.fortunes[1], sFile.fortunes[0], (size_t)i * sizeof(sFile.fortunes[0]));
    snprintf(sFile.fortunes[0], sizeof(sFile.fortunes[0]), "%s", label);
    fileWrite();
}

/* --- A Trouble's hint bought on this file (port/include/port/troubles_more.h) --- */

int portTroubleHintKept(int id, int set, int step) {
    if (id < 1 || id > 30 || !fileLoad()) {
        return 0;
    }
    if (set && sFile.troubleHint[id] != step) {
        sFile.troubleHint[id] = (unsigned char)step;
        fileWrite();
    }
    return sFile.troubleHint[id];
}

int portTattleHeard(const char* tag, int mark) {
    unsigned int h = 2166136261u;
    const char* p;
    int i;
    if (tag == NULL || tag[0] == '\0' || !fileLoad()) {
        return 1;
    }
    for (p = tag; *p != '\0'; p++) {
        h = (h ^ (unsigned char)*p) * 16777619u; /* FNV-1a */
    }
    for (i = 0; i < sFile.tattles; i++) {
        if (sFile.tattle[i] == h) {
            return 1;
        }
    }
    if (mark && sFile.tattles < PORT_TATTLE_MAX) {
        sFile.tattle[sFile.tattles++] = h;
        fileWrite();
    }
    return 0;
}

int portFileStock(int set, int value) {
    if (!fileLoad()) {
        return -1;
    }
    if (set && sFile.stock != value) {
        sFile.stock = value;
        fileWrite();
    }
    return sFile.stock;
}

int portFortuneGet(int i, char* label, int size) {
    if (i < 0 || i >= PORT_FORTUNE_COUNT || size <= 0 || !fileLoad() || sFile.fortunes[i][0] == '\0') {
        return 0;
    }
    snprintf(label, (size_t)size, "%s", sFile.fortunes[i]);
    return 1;
}

/* the scenes seen on any file of this device (a replay's story scenes), read once */
static unsigned int sEver[2];
static int sEverRead;

static void everPath(char* out, size_t size) {
    const char* v = portFileNotesRelease();
    snprintf(out, size, "%s/gameplus_%s_seen.txt", portPracticeUserDir(), v);
}

/* what the list has, with what was seen before it could be read (another program held it) */
static void everRead(void) {
    char path[512];
    unsigned a = 0, b = 0;
    FILE* f;
    if (sEverRead) {
        return;
    }
    everPath(path, sizeof(path));
    f = portKeptOpen(path, "r", &sEverRead);
    if (f != NULL) {
        if (fscanf(f, "seen=%x,%x", &a, &b) >= 1) {
            sEver[0] |= a;
            sEver[1] |= b;
        }
        fclose(f);
    }
}

/* (not over one that couldn't be read yet, and again when a full disk took none: a scene is seen once) */
static void everWrite(void) {
    char path[512];
    FILE* f;
    everRead();
    everPath(path, sizeof(path));
    f = sEverRead ? portFileWriteOpen(path, "w") : NULL;
    if (f != NULL) {
        fprintf(f, "seen=%08x,%08x\n", (unsigned)sEver[0], (unsigned)sEver[1]);
    }
    if (f == NULL || !portFileWriteClose(f, path)) {
        portRecordOwedDevice(everWrite);
    }
}

int portSceneSeenEver(int id, int mark) {
    int was;
    if (id < 0 || id >= 64) {
        return 0;
    }
    everRead();
    was = (sEver[id / 32] >> (id % 32)) & 1;
    if (mark && !was && !portReplayApart()) {
        sEver[id / 32] |= 1u << (id % 32);
        everWrite();
    }
    return was;
}

/* --- Badge loadouts --- */

int portLoadoutGet(int i, char* name, int nameSize) {
    if (i < 0 || i >= PORT_LOADOUT_COUNT || !fileLoad()) {
        return -1;
    }
    if (name != NULL) {
        snprintf(name, nameSize, "%s", sFile.loadouts[i].name);
    }
    return sFile.loadouts[i].count;
}

void portLoadoutRename(int i, const char* name) {
    char* n;
    if (i < 0 || i >= PORT_LOADOUT_COUNT || !fileLoad()) {
        return;
    }
    n = sFile.loadouts[i].name;
    snprintf(n, PORT_LOADOUT_NAME, "%s", name);
    n[strcspn(n, "\r\n")] = '\0';
    fileWrite();
}

int portLoadoutStore(int i) {
    PortLoadout* l;
    if (i < 0 || i >= PORT_LOADOUT_COUNT || !fileLoad()) {
        return 0;
    }
    l = &sFile.loadouts[i];
    l->count = portLoadoutWornNow(l->badges, PORT_LOADOUT_MAX);
    if (l->name[0] == '\0') {
        snprintf(l->name, PORT_LOADOUT_NAME, "Loadout %d", i + 1);
    }
    fileWrite();
    printf("[gameplus] loadout %d stored: %d badges\n", i + 1, l->count);
    fflush(stdout);
    return l->count;
}

int portLoadoutBadges(int i, short* out, int max) {
    int k;
    if (i < 0 || i >= PORT_LOADOUT_COUNT || !fileLoad()) {
        return -1;
    }
    for (k = 0; k < sFile.loadouts[i].count && k < max; k++) {
        out[k] = sFile.loadouts[i].badges[k];
    }
    return k;
}

int portLoadoutPut(int i, const char* name, const short* ids, int count) {
    PortLoadout* l;
    int k;
    if (i < 0 || i >= PORT_LOADOUT_COUNT || !fileLoad()) {
        return -1;
    }
    l = &sFile.loadouts[i];
    l->count = 0;
    for (k = 0; k < count && l->count < PORT_LOADOUT_MAX; k++) {
        if (ids[k] != 0) {
            l->badges[l->count++] = ids[k];
        }
    }
    if (name != NULL && name[0] != '\0') {
        snprintf(l->name, PORT_LOADOUT_NAME, "%s", name);
        l->name[strcspn(l->name, "\r\n")] = '\0';
    } else if (l->name[0] == '\0') {
        snprintf(l->name, PORT_LOADOUT_NAME, "Loadout %d", i + 1);
    }
    fileWrite();
    printf("[gameplus] loadout %d put from a code: %d badges\n", i + 1, l->count);
    fflush(stdout);
    return l->count;
}

static int sWearPending = -1; /* a loadout asked for in the Start menu, worn once it is closed */

void portLoadoutFrame(void) {
    char msg[128];
    const int i = sWearPending;
    portFileNotesFrame();
    if (i < 0) {
        return;
    }
    if (portLoadoutField() == 0) {
        sWearPending = -1; /* (a battle or the title came first: dropped) */
        return;
    }
    if (portLoadoutField() != 2) {
        return;
    }
    sWearPending = -1;
    portLoadoutWear(i, msg, sizeof(msg));
    portLoadoutSay(msg);
}

int portLoadoutCost(int i, int* found) {
    int cost, n;
    if (i < 0 || i >= PORT_LOADOUT_COUNT || !fileLoad()) {
        return -1;
    }
    n = portLoadoutFind(sFile.loadouts[i].badges, sFile.loadouts[i].count, &cost, 0);
    if (found != NULL) {
        *found = n;
    }
    return cost;
}

int portLoadoutWearNow(int i, int* cost, int* found) {
    const PortLoadout* l;
    if (i < 0 || i >= PORT_LOADOUT_COUNT || !fileLoad()) {
        return PORT_LOADOUT_NO_GAME;
    }
    l = &sFile.loadouts[i];
    if (l->count == 0) {
        return PORT_LOADOUT_EMPTY;
    }
    *found = portLoadoutFind(l->badges, l->count, cost, 0);
    if (*cost > portLoadoutMaxBp()) {
        return PORT_LOADOUT_TOO_MANY_BP;
    }
    portLoadoutFind(l->badges, l->count, cost, 1);
    printf("[gameplus] loadout %d worn from the Badges page: %d of %d badges, %d BP\n", i + 1, *found, l->count,
           *cost);
    fflush(stdout);
    return PORT_LOADOUT_WORN;
}

int portLoadoutWear(int i, char* msg, int msgSize) {
    const PortLoadout* l;
    int cost = 0, found = 0;
    if (i < 0 || i >= PORT_LOADOUT_COUNT || !fileLoad()) {
        snprintf(msg, msgSize, "No game is being played.");
        return 0;
    }
    if (portLoadoutField() == 1 && sFile.loadouts[i].count > 0) {
        /* the Start menu is open (or a scene runs): worn once the game is free again (portLoadoutFrame) */
        sWearPending = i;
        snprintf(msg, msgSize, "Worn once the menu is closed.");
        return 1;
    }
    if (portLoadoutField() != 2) {
        snprintf(msg, msgSize, "In the field only, with the game's menus closed.");
        return 0;
    }
    l = &sFile.loadouts[i];
    if (l->count == 0) {
        snprintf(msg, msgSize, "This loadout is empty: store the badges worn now first.");
        return 0;
    }
    found = portLoadoutFind(l->badges, l->count, &cost, 0);
    if (cost > portLoadoutMaxBp()) {
        snprintf(msg, msgSize, "Needs %d BP; Mario has %d. Nothing changed.", cost, portLoadoutMaxBp());
        return 0;
    }
    portLoadoutFind(l->badges, l->count, &cost, 1);
    if (found < l->count) {
        snprintf(msg, msgSize, "Wearing %d of %d (%d not in the bag), %d BP.", found, l->count, l->count - found, cost);
    } else {
        snprintf(msg, msgSize, "Wearing %s: %d badges, %d BP.", l->name, found, cost);
    }
    printf("[gameplus] loadout %d worn: %d badges, %d BP\n", i + 1, found, cost);
    fflush(stdout);
    return 1;
}

/* --- What it had as the chapters began to open pictures and tracks (port/chapter_goods.h) --- */

int portFileHadPieces(void) {
    return fileLoad() ? sFile.hadPieces : 0;
}

int portFileHadSprites(void) {
    return fileLoad() ? sFile.hadSprites : 0;
}

int portFileHadChapter(int group) {
    return group >= 0 && group < PORT_CHAPTER_GOODS && fileLoad() && ((sFile.hadChapters >> group) & 1);
}

int portArtSeen(int piece, int mark) {
    int was;
    if (piece < 0 || piece >= PORT_NOTES_ART_WORDS * 32 || !fileLoad()) {
        return 1;
    }
    was = (sFile.art[piece / 32] >> (piece % 32)) & 1;
    if (mark && !was) {
        sFile.art[piece / 32] |= 1u << (piece % 32);
        fileWrite();
    }
    return was;
}

/* --- The Jukebox's tracks heard --- */

int portJukeboxKnown(int id) {
    if (id <= 0 || id >= portBgmCount() || !portBgmOnDisc(id)) {
        return 0; /* (a nameless slot of the BGM table, or a name with no stream: listed, it played nothing) */
    }
    if (portJukeboxUnlocked(id)) { /* the Jukebox's rules (qol_pc.c) */
        return 1;
    }
    return id < PORT_NOTES_BGM_MOST * 32 && fileLoad() && (sFile.heard[id / 32] & (1u << (id % 32))) != 0;
}

void portFileNotesTrackHeard(int id) {
    if (id >= 0 && id < PORT_NOTES_BGM_MOST * 32 && fileLoad() && !(sFile.heard[id / 32] & (1u << (id % 32)))) {
        sFile.heard[id / 32] |= 1u << (id % 32);
        fileWrite();
    }
}
