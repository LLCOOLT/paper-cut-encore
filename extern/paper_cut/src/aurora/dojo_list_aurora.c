/* The dojo (core/include/port/dojo.h): the Glitz Pit's fighters to practise on, the story's bosses and which of their
 * attacks can be practised (the ones in their Guard notes). The fight itself, and the names as the game says them: the
 * game's side (core/include/port/dojo_list.h; Paper Cut's: port/src/aurora/dojo_aurora.c). */
#include "port/dojo.h"
#include "port/dojo_list.h"
#include "port/gc_numbers.h"
#include "port/guard_notes.h"

#include <stdio.h>
#include <string.h>

/* roughly in the order the Pit's ranking meets them: their unit kinds' names (btl_un_*) and the English when no game
 * runs */
static const PortDojoDummy kDummies[] = {
    {"btl_un_kuriboo", "Goomba"},
    {"btl_un_hinnya", "Spinia"},
    {"btl_un_hannya", "Spania"},
    {"btl_un_togezo", "Spiny"},
    {"btl_un_nokonoko_fighter", "KP Koopa"},
    {"btl_un_patapata_fighter", "KP Paratroopa"},
    {"btl_un_sambo", "Pokey"},
    {"btl_un_honenoko", "Dull Bones"},
    {"btl_un_basabasa", "Swooper"},
    {"btl_un_bomhei", "Bob-omb"},
    {"btl_un_borodo", "Bandit"},
    {"btl_un_borodo_king", "Big Bandit"},
    {"btl_un_togedaruma", "Bristle"},
    {"btl_un_chorobon", "Fuzzy"},
    {"btl_un_green_chorobon", "Green Fuzzy"},
    {"btl_un_flower_chorobon", "Flower Fuzzy"},
    {"btl_un_crimson_togemet", "Red Spike Top"},
    {"btl_un_hyper_sinnosuke", "Hyper Bald Cleft"},
    {"btl_un_iron_sinemon", "Iron Cleft"},
    {"btl_un_hammer_bros", "Hammer Bro"},
    {"btl_un_boomerang_bros", "Boomerang Bro"},
    {"btl_un_fire_bros", "Fire Bro"},
    {"btl_un_jyugem", "Lakitu"},
    {"btl_un_kamec_red", "Red Magikoopa"},
    {"btl_un_kamec_white", "White Magikoopa"},
    {"btl_un_kamec_green", "Green Magikoopa"},
    {"btl_un_piders", "Pider"},
    {"btl_un_burst_wanwan", "Red Chomp"},
    {"btl_un_monochrome_pakkun", "Pale Piranha"},
    {"btl_un_monochrome_kurokumorn", "Dark Puff"},
    {"btl_un_ura_noko", "Shady Koopa"},
    {"btl_un_ura_pata", "Shady Paratroopa"},
    {"btl_un_togenoko_ace", "Dark Koopatrol"},
    {"btl_un_dark_keeper", "Dark Craw"},
};
#define DUMMY_COUNT PORT_DOJO_DUMMIES
_Static_assert(sizeof(kDummies) / sizeof(kDummies[0]) == PORT_DOJO_DUMMIES, "the fighters");

/* The story's bosses in the boss rush's order: the name with no game (a portTr key for a group the game has no one name
 * for), and the Tattle Log kinds whose moves are its own (0 ends). */
static const PortDojoBossInfo kBosses[] = {
    {"Lord Crump", 1, {GC_UNIT_LORD_CRUMP_PROLOGUE}},
    {"Blooper", 1, {GC_UNIT_BLOOPER, GC_UNIT_BLOOPER_LEFT_TENTACLE, GC_UNIT_BLOOPER_RIGHT_TENTACLE}},
    {"Gold Fuzzy", 1, {GC_UNIT_GOLD_FUZZY, GC_UNIT_FUZZY_HORDE}},
    {"Hooktail", 1, {GC_UNIT_HOOKTAIL}},
    {"The Shadow Sirens", 3, {GC_UNIT_BELDAM_CHAPTER2, GC_UNIT_MARILYN_CHAPTER2, GC_UNIT_VIVIAN_CHAPTER2}},
    {"Magnus von Grapple", 1, {GC_UNIT_MAGNUS, GC_UNIT_X_FIST}},
    {"Macho Grubba", 1, {GC_UNIT_MACHO_GRUBBA}},
    {"Doopliss", 1, {GC_UNIT_DOOPLISS_CHAPTER4_FIGHT1, GC_UNIT_DOOPLISS_CHAPTER4_INVINCIBLE, GC_UNIT_DOOPLISS_CHAPTER4_FIGHT2}},
    {"Cortez", 1, {GC_UNIT_CORTEZ, GC_UNIT_CORTEZ_BONE_PILE, GC_UNIT_CORTEZ_SWORD, GC_UNIT_CORTEZ_HOOK, GC_UNIT_CORTEZ_RAPIER, GC_UNIT_CORTEZ_SABER}},
    {"Lord Crump and the X-Nauts", 2, {GC_UNIT_LORD_CRUMP_CHAPTER5, GC_UNIT_X_NAUTS_CRUMP_FORMATION1, GC_UNIT_X_NAUTS_CRUMP_FORMATION2, GC_UNIT_X_NAUTS_CRUMP_FORMATION3}},
    {"Smorg", 1, {GC_UNIT_SMORG, GC_UNIT_SMORG_MIASMA_TENTACLE_A, GC_UNIT_SMORG_MIASMA_TENTACLE_B, GC_UNIT_SMORG_MIASMA_TENTACLE_C, GC_UNIT_SMORG_MIASMA_CLAW}},
    {"Magnus von Grapple 2.0", 1, {GC_UNIT_MAGNUS2_0, GC_UNIT_X_PUNCH}},
    {"Gloomtail", 1, {GC_UNIT_GLOOMTAIL}},
    {"Sir Grodus", 1, {GC_UNIT_GRODUS, GC_UNIT_GRODUS_X}},
    {"Bowser and Kammy", 2, {GC_UNIT_BOWSER_CHAPTER8, GC_UNIT_KAMMY_KOOPA}},
    {"The Shadow Queen", 1, {GC_UNIT_SHADOW_QUEEN_PEACH, GC_UNIT_SHADOW_QUEEN_INVINCIBLE, GC_UNIT_SHADOW_QUEEN_DEMON, GC_UNIT_SHADOW_QUEEN_LEFT_RIGHT_HAND, GC_UNIT_SHADOW_QUEEN_DEAD_HANDS}},
};
#define BOSS_COUNT PORT_DOJO_BOSSES
_Static_assert(sizeof(kBosses) / sizeof(kBosses[0]) == PORT_DOJO_BOSSES, "the bosses");

const PortDojoDummy* portDojoDummyAt(int i) {
    return &kDummies[i];
}

const PortDojoBossInfo* portDojoBossAt(int b) {
    return &kBosses[b];
}

int portDojoBossHasKind(int b, int kind) {
    int i;
    for (i = 0; i < 7 && kBosses[b].kinds[i] != 0; i++) {
        if (kBosses[b].kinds[i] == kind) {
            return 1;
        }
    }
    return 0;
}

int portDojoDummyCount(void) {
    return DUMMY_COUNT;
}

const char* portDojoDummyName(int i) {
    const char* name;
    if (i < 0 || i >= DUMMY_COUNT) {
        return "";
    }
    name = portDojoGameName(PORT_DOJO_NAME_DUMMY, i);
    return name[0] != '\0' ? name : kDummies[i].english;
}

const char* portDojoPartnerName(int party) {
    static const char* const kEnglish[8] = {"", "Goombella", "Koops", "Bobbery", "Yoshi", "Flurrie", "Vivian", "Ms. Mowz"};
    const char* name;
    if (party < 1 || party > 7) {
        return "";
    }
    name = portDojoGameName(PORT_DOJO_NAME_PARTNER, party);
    return name[0] != '\0' ? name : kEnglish[party];
}

const char* portDojoTypeLabel(int type) {
    const char* name = type >= 0 && type < PORT_DOJO_TYPES ? portDojoGameName(PORT_DOJO_NAME_TYPE, type) : "";
    return name[0] != '\0' ? name : NULL;
}

int portDojoBossMoves(int b, PortGuardNote* out, int max) {
    const int all = portGuardNotesAll();
    int i, j, n = 0;
    if (b < 0 || b >= BOSS_COUNT) {
        return 0;
    }
    for (i = 0; i < all && n < max; i++) {
        PortGuardNote g;
        int dup = 0;
        if (!portGuardNotesAt(i, &g) || !portDojoBossHasKind(b, g.kind)) {
            continue;
        }
        for (j = 0; j < n; j++) {
            if (out[j].signature == g.signature ||
                (out[j].english != NULL && g.english != NULL && strcmp(out[j].english, g.english) == 0)) {
                dup = 1;
                break;
            }
        }
        if (!dup) {
            out[n++] = g;
        }
    }
    return n;
}

int portDojoBossCount(void) {
    return BOSS_COUNT;
}

const char* portDojoBossName(int b) {
    const char* name;
    if (b < 0 || b >= BOSS_COUNT) {
        return "";
    }
    name = portDojoGameName(PORT_DOJO_NAME_BOSS, b);
    return name[0] != '\0' ? name : kBosses[b].english;
}

int portDojoBossMoveCount(int b) {
    PortGuardNote moves[PORT_DOJO_BOSS_MOVES];
    return portDojoBossMoves(b, moves, PORT_DOJO_BOSS_MOVES);
}

const char* portDojoBossMoveName(int b, int i) {
    static char sName[8][64];
    static int sAt;
    PortGuardNote moves[PORT_DOJO_BOSS_MOVES];
    const int n = portDojoBossMoves(b, moves, PORT_DOJO_BOSS_MOVES);
    char* out;
    if (i < 0 || i >= n) {
        return "";
    }
    out = sName[sAt++ & 7];
    snprintf(out, 64, "%s", portGuardNoteTitleUtf8(&moves[i]));
    return out;
}

int portDojoBossStep(int b, int dir) {
    int k;
    for (k = 0; k < BOSS_COUNT; k++) {
        const int at = ((b + (dir == 0 ? k : dir * (k + 1))) % BOSS_COUNT + BOSS_COUNT) % BOSS_COUNT;
        if (portDojoBossMoveCount(at) > 0) {
            return at;
        }
    }
    return -1;
}
