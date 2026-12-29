/* The partner skins there are and each partner's choice (core/include/port/costume.h, docs/COSTUMES.md): the list that
 * skins_aurora.c and char_pack_pc.c fill at startup, and the settings that say who wears which. How one is drawn in a
 * partner's place is the game's own (the GameCube's: port/src/common/skin_pc.c). */
#include <stdio.h>
#include <string.h>
#include "port/char_pack.h"
#include "port/costume.h"
#include "port/lua_mods.h"
#include "port/replay.h"
#include "port/settings.h"
#include "port/tr.h"

#define SKINS 48
static struct {
    char name[48];
    char model[24];
    int party; /* a partner's character pack: the one partner it dresses (party.h's id); 0 any */
    int pack;  /* ... its pack (char_pack.h), -1 a skins/ folder's */
} sSkins[SKINS];
static int sSkinCount;

void portSkinAdd(const char* name, const char* model) {
    portSkinAddPack(name, model, 0, -1);
}

void portSkinAddPack(const char* name, const char* model, int party, int pack) {
    if (sSkinCount < SKINS) {
        snprintf(sSkins[sSkinCount].name, sizeof(sSkins[0].name), "%s", name);
        snprintf(sSkins[sSkinCount].model, sizeof(sSkins[0].model), "%s", model);
        sSkins[sSkinCount].party = party;
        sSkins[sSkinCount].pack = pack;
        sSkinCount++;
    }
}

int portSkinPack(int i) {
    return i >= 0 && i < sSkinCount ? sSkins[i].pack : -1;
}

int portSkinParty(int i) {
    return i >= 0 && i < sSkinCount ? sSkins[i].party : 0;
}

/* skin i may dress partner party (a partner's pack dresses its own partner alone) */
static int skinFits(int i, int party) {
    return i >= 0 && i < sSkinCount && (sSkins[i].party == 0 || sSkins[i].party == party);
}

int portSkinCountFor(int party) {
    int i, n = 0;
    for (i = 0; i < sSkinCount; i++) {
        n += skinFits(i, party);
    }
    return n;
}

int portSkinCount(void) {
    return sSkinCount;
}

const char* portSkinName(int i) {
    if (i >= 0 && i < sSkinCount && sSkins[i].pack >= 0) {
        /* a character pack's: its name in the menu language (UTF-8) */
        const char* n = portCharPackName(sSkins[i].pack, portTrLanguage() < 5 ? portTrLanguage() : 0, 0, 1);
        if (n != NULL) {
            return n;
        }
    }
    return i >= 0 && i < sSkinCount ? sSkins[i].name : "?";
}

const char* portSkinModel(int i) {
    return i >= 0 && i < sSkinCount ? sSkins[i].model : "";
}

/* --- the choice, per partner: the skin's name's hash (0: their own), so a
 * skin added or taken out doesn't move the others' */

static int nameHash(const char* s) {
    unsigned h = 2166136261u;
    for (; *s != '\0'; s++) {
        h = (h ^ (unsigned char)*s) * 16777619u;
    }
    h &= 0x7FFFFFFF;
    return h != 0 ? (int)h : 1;
}

static int* skinSetting(int party) {
    static int* sSet[8];
    static char sKeys[8][24];
    if (party < 1 || party > 7) {
        return NULL;
    }
    if (sSet[party] == NULL) {
        snprintf(sKeys[party], sizeof(sKeys[party]), "partner_skin_%d", party);
        sSet[party] = portSettingsDeclare(sKeys[party], 0, 0, 0x7FFFFFFF);
    }
    return sSet[party];
}

/* Online and in replays, none: a skin is the user folder's own (the other
 * player may not have it), and its stand-in is a pose in the game's pool and
 * heap whose draw steps the partner's paper turn (luigi_pc.c), which the game
 * waits on. */
static int skinsOff(void) {
    return portReplayActive();
}

int portSkinOf(int party) {
    const int* set = skinSetting(party);
    const int lua = portLuaSkinChoice(party); /* a Lua mod's choice wins while it runs (looks.set_skin) */
    int i;
    if (skinsOff()) {
        return -1; /* a mod's look choice too: a skin's pose is per machine */
    }
    if (lua != -2) {
        return lua >= 0 && lua < sSkinCount ? lua : -1;
    }
    if (set == NULL || *set == 0) {
        return -1;
    }
    for (i = 0; i < sSkinCount; i++) {
        if (nameHash(sSkins[i].name) == *set && skinFits(i, party)) {
            return i;
        }
    }
    return -1;
}

void portSkinStep(int party, int dir) {
    int* set = skinSetting(party);
    int k, n;
    if (set == NULL || portSkinCountFor(party) == 0 || skinsOff()) {
        return; /* (the list is this player's own: the same input would step each to another) */
    }
    /* their own (-1), then each skin that fits them (a partner's pack: its own partner's alone) */
    k = portSkinOf(party);
    for (n = 0; n <= sSkinCount; n++) {
        k += dir;
        k = (k + 1 + sSkinCount + 1) % (sSkinCount + 1) - 1;
        if (k < 0 || skinFits(k, party)) {
            break;
        }
    }
    *set = k < 0 ? 0 : nameHash(sSkins[k].name);
    portSettingsSave();
}
