/* Map edits: the store (core/include/port/map_edits.h, docs/MAP_EDITOR.md), shared by both games.
 *
 * It holds sets of things by room: the built-in ones (the remake's map
 * changes, added once), the mods' (maps/<room>.json, swapped in whole by the
 * mods' apply), the editor's live set for the room it edits and a level's.
 * What is placed of them, and when, is each game's own runtime (Paper Cut's:
 * port/src/common/map_edits_pc.c), which walks the store with
 * port/map_edits_store.h and answers portMapEditsRespawn. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "port/map_edits.h"
#include "port/map_edits_store.h"
#include "port/sound_shuffle.h" /* the game's music by name */

/* --- things (a thing with nothing set and the kinds' names: map_thing_pc.c) --- */

int portMapThingTargets(int type) {
    return (type >= PORT_MT_HIDE_COLLISION && type <= PORT_MT_EXIT) || type == PORT_MT_SHOW_COLLISION ||
           type == PORT_MT_SHOW_MODEL || type == PORT_MT_MOVE;
}

int portMapThingBlock(int type) {
    return type == PORT_MT_SAVE_BLOCK || type == PORT_MT_HEART_BLOCK || type == PORT_MT_BLOCK ||
           type == PORT_MT_BADGE_BLOCK || type == PORT_MT_BRICK || type == PORT_MT_HIDDEN_BLOCK;
}

/* --- the store --- */

typedef PortMapEntry Entry;

typedef struct Store {
    Entry* e;
    int n, cap;
} Store;

static Store sBuiltin; /* the remake's (added once, never cleared) */
static Store sRoomSet; /* the linked remake's for the room now (portMapEditsRoomSet) */
static Store sStores[2]; /* the mods': the one in use, the one filling */
static int sUse = -1, sFill = -1;
static Store sLive; /* the editor's set for one room */
static char sLiveSource[64], sLiveRoom[16];
static int sLiveOn;
static Store sLevel; /* a level's set (levels.h): its rooms show its things only while it is on */
static int sLevelOn;
static unsigned char* sLevelGone; /* by serial - 1: taken or beaten since the level's reset */
static int sLevelGoneCap;
static int sTakenItems, sTakenCoins, sBeaten;
static char sError[256];

static void storeAdd(Store* s, const char* source, const char* room, const PortMapThing* t) {
    Entry* e;
    if (s->n == s->cap) {
        const int cap = s->cap ? s->cap * 2 : 64;
        Entry* grown = (Entry*)realloc(s->e, sizeof(Entry) * (size_t)cap);
        if (grown == NULL) {
            return;
        }
        s->e = grown;
        s->cap = cap;
    }
    e = &s->e[s->n++];
    e->serial = 0;
    snprintf(e->source, sizeof(e->source), "%s", source != NULL ? source : "");
    snprintf(e->room, sizeof(e->room), "%s", room != NULL ? room : "");
    e->t = *t;
}

void portMapEditsAddBuiltin(const char* source, const char* room, const PortMapThing* thing) {
    storeAdd(&sBuiltin, source, room, thing);
}

void portMapEditsBegin(void) {
    sFill = (sUse + 1) % 2; /* (the one in use stays till the commit: slots hold copies) */
    sStores[sFill].n = 0;
}

void portMapEditsAdd(const char* source, const char* room, const PortMapThing* thing) {
    if (sFill < 0) {
        portMapEditsBegin();
    }
    storeAdd(&sStores[sFill], source, room, thing);
}

void portMapEditsCommit(void) {
    if (sFill >= 0) {
        sUse = sFill;
        sFill = -1;
    }
}

/* the set entry in use for (source, room): the editor's live set replaces the mods' one */
static int liveCovers(const Entry* e) {
    return sLiveOn && strcmp(e->source, sLiveSource) == 0 && strcmp(e->room, sLiveRoom) == 0;
}

int portMapEditsLevelHas(const char* room) {
    int i;
    for (i = 0; room != NULL && i < sLevel.n; i++) {
        if (strcmp(sLevel.e[i].room, room) == 0) {
            return 1;
        }
    }
    return 0;
}

/* each entry of the room (every source, or one), in order: the built-in, the mods', the editor's; a level's
   room while the level is on: the level's only */
int portMapStoreEach(const char* source, const char* room, PortMapEntryFn fn, void* user) {
    const Store* stores[4];
    int s, i;
    if (sLevelOn && portMapEditsLevelHas(room)) {
        for (i = 0; i < sLevel.n; i++) {
            const Entry* e = &sLevel.e[i];
            if (strcmp(e->room, room) == 0 && (source == NULL || strcmp(e->source, source) == 0) && fn(e, user)) {
                return 1;
            }
        }
        return 0;
    }
    stores[0] = &sBuiltin;
    stores[1] = sUse >= 0 ? &sStores[sUse] : NULL;
    stores[2] = sLiveOn ? &sLive : NULL;
    stores[3] = &sRoomSet;
    for (s = 0; s < 4; s++) {
        for (i = 0; stores[s] != NULL && i < stores[s]->n; i++) {
            const Entry* e = &stores[s]->e[i];
            if (strcmp(e->room, room) != 0 || (source != NULL && strcmp(e->source, source) != 0)) {
                continue;
            }
            if (s == 1 && liveCovers(e)) {
                continue;
            }
            if (fn(e, user)) {
                return 1;
            }
        }
    }
    return 0;
}

typedef struct CountCtx {
    int want, n;
    const PortMapThing* found;
} CountCtx;

static int countFn(const Entry* e, void* user) {
    CountCtx* c = (CountCtx*)user;
    if (c->n++ == c->want) {
        c->found = &e->t;
        return 1;
    }
    return 0;
}

int portMapEditsCount(const char* source, const char* room) {
    CountCtx c = {-1, 0, NULL};
    portMapStoreEach(source, room, countFn, &c);
    return c.n;
}

const PortMapThing* portMapEditsGet(const char* source, const char* room, int i) {
    CountCtx c = {i, 0, NULL};
    portMapStoreEach(source, room, countFn, &c);
    return c.found;
}

void portMapEditsSetLive(const char* source, const char* room, const PortMapThing* things, int count) {
    int i;
    sLive.n = 0;
    sLiveOn = source != NULL && room != NULL;
    if (sLiveOn) {
        snprintf(sLiveSource, sizeof(sLiveSource), "%s", source);
        snprintf(sLiveRoom, sizeof(sLiveRoom), "%s", room);
        for (i = 0; i < count; i++) {
            storeAdd(&sLive, source, room, &things[i]);
        }
    }
    portMapEditsRespawn();
}

const char* portMapEditsLastError(void) {
    return sError;
}

void portMapStoreFail(const char* source, const char* what) {
    if (what == NULL) {
        sError[0] = '\0';
        return;
    }
    snprintf(sError, sizeof(sError), "%s: %s", source, what);
    printf("[map edits] %s\n", sError);
    fflush(stdout);
}

/* --- the room's own set --- */

void portMapStoreRoomSetClear(void) {
    sRoomSet.n = 0;
}

void portMapStoreRoomSetAdd(const char* source, const char* room, const PortMapThing* thing) {
    storeAdd(&sRoomSet, source, room, thing);
}

/* --- what was taken and beaten in a level --- */

static void markGone(int serial) {
    if (serial > 0 && serial - 1 < sLevelGoneCap && sLevelGone != NULL) {
        sLevelGone[serial - 1] = 1;
    }
}

int portMapStoreGone(int serial) {
    return serial > 0 && serial - 1 < sLevelGoneCap && sLevelGone != NULL && sLevelGone[serial - 1];
}

void portMapStoreTaken(int type, int serial) {
    if (type == PORT_MT_ENEMY) {
        sBeaten++;
    } else if (type == PORT_MT_COIN) {
        sTakenCoins++;
    } else {
        sTakenItems++;
    }
    markGone(serial);
}

/* --- a level's set --- */

void portMapEditsLevelClear(void) {
    sLevel.n = 0;
    sLevelOn = 0;
    /* (the serials name another set's things from now: what was taken is forgotten with them) */
    if (sLevelGone != NULL) {
        memset(sLevelGone, 0, (size_t)sLevelGoneCap);
    }
}

void portMapEditsLevelAdd(const char* room, const PortMapThing* thing) {
    storeAdd(&sLevel, "level", room, thing);
    if (sLevel.n > 0) {
        sLevel.e[sLevel.n - 1].serial = sLevel.n;
    }
    if (sLevel.n > sLevelGoneCap) {
        const int cap = sLevel.cap > sLevel.n ? sLevel.cap : sLevel.n;
        unsigned char* grown = (unsigned char*)realloc(sLevelGone, (size_t)cap);
        if (grown != NULL) {
            memset(grown + sLevelGoneCap, 0, (size_t)(cap - sLevelGoneCap));
            sLevelGone = grown;
            sLevelGoneCap = cap;
        }
    }
}

void portMapEditsLevelOn(int on) {
    sLevelOn = on != 0;
    portMapEditsRespawn();
}

int portMapEditsLevelIsOn(void) {
    return sLevelOn;
}

void portMapEditsLevelReset(void) {
    if (sLevelGone != NULL) {
        memset(sLevelGone, 0, (size_t)sLevelGoneCap);
    }
    sTakenItems = sTakenCoins = sBeaten = 0;
    portMapEditsRespawn();
}

void portMapEditsLevelCounts(int* items, int* coins, int* beaten, int* enemies) {
    int i, n = 0;
    for (i = 0; i < sLevel.n; i++) {
        n += sLevel.e[i].t.type == PORT_MT_ENEMY;
    }
    *items = sTakenItems;
    *coins = sTakenCoins;
    *beaten = sBeaten;
    *enemies = n;
}

int portMapEditsLevelFind(int type, char room[16], PortMapThing* out) {
    int i;
    for (i = 0; i < sLevel.n; i++) {
        if (sLevel.e[i].t.type == type) {
            snprintf(room, 16, "%s", sLevel.e[i].room);
            *out = sLevel.e[i].t;
            return 1;
        }
    }
    return 0;
}

/* --- the lists that are only names --- */

const char* portMapEditsMusic(int i) {
    int k, n = 0;
    for (k = 0; k < portPsndBgmCount(); k++) {
        const char* name = portPsndBgmName(k);
        if (name != NULL && strncmp(name, "BGM_", 4) == 0) {
            if (n++ == i) {
                return name;
            }
        }
    }
    return NULL;
}

int portMapEditsMusicFind(const char* name) {
    int i;
    const char* m;
    for (i = 0; name != NULL && name[0] != '\0' && (m = portMapEditsMusic(i)) != NULL; i++) {
        if (strcmp(m, name) == 0) {
            return i;
        }
    }
    return -1;
}

/* townsfolk who stand and talk (their tribes' first models: each has its standing and talking animations) */
static const char* const kSafeModels[][2] = {
    {"c_kinopio", "A Toad"},           {"c_kinopio_b", "A blue Toad"},    {"c_kinopio_g", "A green Toad"},
    {"c_kinopiko", "A Toadette"},      {"c_kinopiko_p", "A pink Toadette"}, {"c_kokinopio", "A young Toad"},
    {"c_kino_ji", "An old Toad"},      {"c_nokonoko", "A Koopa"},         {"c_nokorin", "A Koopa girl"},
    {"c_kuribo_n", "A Goomba"},        {"c_bom_n", "A Bob-omb"},          {"c_puni", "A Puni"},
    {"c_flower", "A flower"},          {"c_f_mura", "A villager"},        {"c_bubusan", "A pig"},
    {"c_botta", "A shopkeeper"},
};
#define SAFE_MODELS ((int)(sizeof(kSafeModels) / sizeof(kSafeModels[0])))

const char* portMapEditsSafeModel(int i) {
    return i >= 0 && i < SAFE_MODELS ? kSafeModels[i][0] : NULL;
}

const char* portMapEditsSafeModelName(int i) {
    return i >= 0 && i < SAFE_MODELS ? kSafeModels[i][1] : NULL;
}
