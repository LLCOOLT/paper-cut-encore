/* Super Paper Mario's enemies in this game's battles (core/include/port/spm_foes.h): the table of who stands for whom, their
 * names and Tippi's Tattles from the player's own linked disc, who was met, and which of a model's animations goes with what
 * the enemy does. The fights and the drawing are each game's own (port/src/common/spm_foes_pc.c). The table holds file and
 * text names only. */
#include "port/bg_write.h" // (portLogFlushSoon: the log macros)
#include "port/spm_foes.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "port/enemy_variant.h"
#include "port/file_pc.h"
#include "port/gc_numbers.h"
#include "port/replay.h"
#include "port/settings.h"
#include "port/spm.h"
#include "port/statesync.h"

/* One Super Paper Mario enemy and the Thousand-Year Door enemy it fights as. */
typedef struct Foe {
    const char* english; /* its name (the log, tests, and the name when the disc's text has none) */
    int host;            /* BattleUnitType it fights as: its moves, HP and turns */
    const char* file;    /* the model under the disc's a/ */
    const char* prefix;  /* its animations' prefix there ("kuribo": kuribo_W_1; "" none: S_1) */
    int ename;           /* its name's and Tattle's number in the disc's text (ename_NNN, anna_ehelp_NNN) */
    int cousin;          /* 1: the same enemy in both games; 0: Super Paper Mario's own, on a host that suits it */
    int attack;          /* the host's attack, for the Tattle when its own text doesn't say (TTYD's numbers) */
    /* Paper Cut's twist for one of its own: added to each hit, taken off each hit on it, a status its hits give */
    int atkAdd, defAdd, move;
} Foe;

/* The cousins first, then Super Paper Mario's own. An enemy it has but whose body TTYD builds of parts no single
 * model can follow (the Pokey's segments) or that is a boss is not here. */
static const Foe kFoes[] = {
    /* cousins */
    {"Goomba", GC_UNIT_GOOMBA, "e_kuribo", "kuribo", 0, 1, 1},
    {"Paragoomba", GC_UNIT_PARAGOOMBA, "e_kuribo", "pata_kuribo", 3, 1, 1},
    {"Spiked Goomba", GC_UNIT_SPIKY_GOOMBA, "e_kuribo", "toge_kuribo", 1, 1, 2},
    {"Headbonk Goomba", GC_UNIT_HYPER_GOOMBA, "e_z_kuribo", "z_kuribo", 5, 1, 1},
    {"Gloomba", GC_UNIT_GLOOMBA, "e_kuribo_y", "kuribo", 4, 1, 3},
    {"Koopa Troopa", GC_UNIT_KOOPA_TROOPA, "e_nokoteki", "NKT", 8, 1, 2},
    {"Paratroopa", GC_UNIT_PARATROOPA, "e_nokoteki", "PTP", 16, 1, 2},
    {"Koopatrol", GC_UNIT_KOOPATROL, "e_togenoko", "", 12, 1, 4},
    {"Buzzy Beetle", GC_UNIT_BUZZY_BEETLE, "e_met", "MET", 22, 1, 2},
    {"Spike Top", GC_UNIT_SPIKE_TOP, "e_met", "TMT", 24, 1, 2},
    {"Parabuzzy", GC_UNIT_PARABUZZY, "e_met", "PMT", 28, 1, 3},
    {"Spiky Parabuzzy", GC_UNIT_SPIKY_PARABUZZY, "e_met", "PTM", 29, 1, 3},
    {"Spiny", GC_UNIT_SPINY, "e_togezo", "TGZ", 31, 1, 3},
    {"Lakitu", GC_UNIT_LAKITU, "e_jugemu", "JGM", 34, 1, 2},
    {"Dull Bones", GC_UNIT_DULL_BONES, "e_karon_g", "KRN", 36, 1, 2},
    {"Dry Bones", GC_UNIT_DRY_BONES, "e_karon", "KRN", 38, 1, 5},
    {"Hammer Bro", GC_UNIT_HAMMER_BRO, "e_burosu_h", "BRO", 40, 1, 4},
    {"Boomerang Bro", GC_UNIT_BOOMERANG_BRO, "e_burosu_b", "BRO", 42, 1, 4},
    {"Fire Bro", GC_UNIT_FIRE_BRO, "e_burosu_f", "BRO", 44, 1, 3},
    {"Magikoopa", GC_UNIT_MAGIKOOPA, "e_kamek", "KMK", 52, 1, 4},
    {"Magikoopa", GC_UNIT_MAGIKOOPA_CLONE, "e_kamek", "KMK", 52, 1, 4},
    {"Piranha Plant", GC_UNIT_PIRANHA_PLANT, "e_pakflwr", "PKF", 71, 1, 9},
    {"Frost Piranha", GC_UNIT_FROST_PIRANHA, "e_pakflwr_i", "PKF", 76, 1, 5},
    {"Bullet Bill", GC_UNIT_BULLET_BILL, "e_kilr", "KIL", 135, 1, 4},
    {"Bill Blaster", GC_UNIT_BILL_BLASTER, "e_killtai", "KTA", 136, 1, 1},
    {"Boo", GC_UNIT_BOO, "e_teresa", "", 115, 1, 3},
    {"Dark Boo", GC_UNIT_DARK_BOO, "e_teresa_p", "", 116, 1, 5},
    {"Atomic Boo", GC_UNIT_ATOMIC_BOO, "e_atmic_trs", "", 406, 1, 4},
    {"Fuzzy", GC_UNIT_FUZZY, "e_chorobon", "CBN", 85, 1, 1},
    {"Pink Fuzzy", GC_UNIT_FLOWER_FUZZY, "e_chorobon_f", "CBN", 86, 1, 3},
    {"Bald Cleft", GC_UNIT_BALD_CLEFT, "e_sinnosuke", "SIS", 128, 1, 3},
    {"Moon Cleft", GC_UNIT_MOON_CLEFT, "e_sinemon", "SIN", 129, 1, 5},
    {"Swooper", GC_UNIT_SWOOPER, "e_basabasa", "", 95, 1, 3},
    {"Ruff Puff", GC_UNIT_RUFF_PUFF, "e_kmoon", "", 103, 1, 4},
    {"Spania", GC_UNIT_SPANIA, "e_hannya", "", 108, 1, 3},
    {"Crazee Dayzee", GC_UNIT_CRAZEE_DAYZEE, "e_pansy", "pansy", 79, 1, 2},
    {"Amazy Dayzee", GC_UNIT_AMAZY_DAYZEE, "e_pansy_k", "pansy_k", 81, 1, 20},
    {"Lava Bubble", GC_UNIT_LAVA_BUBBLE, "e_bubble", "", 119, 1, 4},
    {"Chain Chomp", GC_UNIT_CHAIN_CHOMP, "e_wanwan", "WAN", 120, 1, 6},
    {"Red Chomp", GC_UNIT_RED_CHOMP, "e_wanwan_r", "WAN", 121, 1, 5},
    /* Super Paper Mario's own: on the host whose moves suit it, with a twist of its own */
    {"Squiglet", GC_UNIT_GOOMBA, "e_octa2", "", 139, 0, 1},
    {"Squig", GC_UNIT_HYPER_GOOMBA, "e_octar", "", 140, 0, 1, 0, 1, PORT_VARIANT_MOVE_NONE},
    {"Squog", GC_UNIT_GLOOMBA, "e_octa3", "", 142, 0, 3, 0, 1, PORT_VARIANT_MOVE_NONE},
    {"Sproing-Oing", GC_UNIT_PARAGOOMBA, "e_tekti", "", 146, 0, 1, 0, 0, PORT_VARIANT_MOVE_DIZZY},
    {"Boing-Oing", GC_UNIT_HYPER_PARAGOOMBA, "e_tekt2", "", 148, 0, 1, 1, 0, PORT_VARIANT_MOVE_DIZZY},
    {"Cherbil", GC_UNIT_DARK_PUFF, "e_cheririn", "", 409, 0, 2, 0, 0, PORT_VARIANT_MOVE_SLEEP},
    {"Poison Cherbil", GC_UNIT_POISON_PUFF, "e_cheririn_g", "", 411, 0, 4},
    {"Ice Cherbil", GC_UNIT_ICE_PUFF, "e_cheririn_b", "", 410, 0, 4},
    {"Growmeba", GC_UNIT_GREEN_FUZZY, "e_gii", "", 169, 0, 3},
    {"Tileoid G", GC_UNIT_BRISTLE, "e_ntile", "", 172, 0, 1},
    {"Tileoid R", GC_UNIT_DARK_BRISTLE, "e_ntl_r", "", 174, 0, 8},
    {"Ninjoe", GC_UNIT_X_NAUT, "e_ninja", "", 209, 0, 3, 0, 0, PORT_VARIANT_MOVE_DIZZY},
    {"Ninjohn", GC_UNIT_ELITE_X_NAUT, "e_nin_g", "", 212, 0, 5, 0, 0, PORT_VARIANT_MOVE_DIZZY},
    {"Skellobit", GC_UNIT_RED_BONES, "e_tesita_a1", "", 221, 0, 3, 1, 0, PORT_VARIANT_MOVE_NONE},
    {"Spiky Skellobit", GC_UNIT_DARK_BONES, "e_tesita_a2", "", 222, 0, 5, 1, 0, PORT_VARIANT_MOVE_NONE},
    {"Koopa Striker", GC_UNIT_KP_KOOPA, "e_k_shooter", "", 64, 0, 2, 1, 0, PORT_VARIANT_MOVE_NONE},
    {"Choppa", GC_UNIT_PARATROOPA, "e_lepat", "", 195, 0, 2},
    {"Jellien", GC_UNIT_SWOOPER, "e_u_kurage", "", 179, 0, 3, 0, 0, PORT_VARIANT_MOVE_ELECTRIC},
};
#define FOES ((int)(sizeof(kFoes) / sizeof(kFoes[0])))

#define LOG(...) (printf("[spm-foes] " __VA_ARGS__), putchar('\n'), portLogFlushSoon())

static int* sOn;

static int settingOn(void) {
    if (sOn == NULL) {
        sOn = portSettingsDeclare("spm_foes", 1, 0, 1); /* (spm_foes.cpp's row) */
    }
    return sOn != NULL && *sOn != 0;
}

int portSpmFoesOn(void) {
    return settingOn() && portSpmLinked() && !portReplayActive() && !portStateSyncOn();
}

int portSpmFoeCount(void) {
    return FOES;
}

const char* portSpmFoeEnglish(int i) {
    return i >= 0 && i < FOES ? kFoes[i].english : "";
}

int portSpmFoeHost(int i) {
    return i >= 0 && i < FOES ? kFoes[i].host : 0;
}

int portSpmFoeCousin(int i) {
    return i >= 0 && i < FOES ? kFoes[i].cousin : 0;
}

int portSpmFoesPick(unsigned r) {
    const char* all = getenv("TTYD_SPM_FOES_ALL"); /* (tests: every fight) */
    if (all != NULL && all[0] == '1') {
        return 1;
    }
    return ((r >> 7) & 1u) == 0;
}

int portSpmFoeFor(int kind, unsigned pick) {
    const char* own = getenv("TTYD_SPM_FOES_OWN"); /* (tests: 1 Super Paper Mario's own first, 0 the cousin) */
    int i, n = 0, cousin = -1, mine = -1;
    for (i = 0; i < FOES; i++) {
        if (kFoes[i].host == kind) {
            n++;
            if (kFoes[i].cousin && cousin < 0) {
                cousin = i;
            } else if (!kFoes[i].cousin && mine < 0) {
                mine = i;
            }
        }
    }
    if (n == 0) {
        return -1;
    }
    if (own != NULL && own[0] == '1' && mine >= 0) {
        return mine;
    }
    if (own != NULL && own[0] == '0' && cousin >= 0) {
        return cousin;
    }
    pick %= (unsigned)n;
    for (i = 0; i < FOES; i++) {
        if (kFoes[i].host == kind && pick-- == 0) {
            return i;
        }
    }
    return -1;
}

/* --- the texts --- */

/* the disc's text in the game's language (Japanese only from a Japanese disc: the game's font), NULL none */
static const char* discText(const char* key) {
    const int lang = portSpmTextLanguage();
    const int jp = strcmp(portSpmRegion(), "Japan") == 0;
    if (lang == 0 && !jp) {
        return NULL; /* (the Japanese release's font has no room for another game's English: ours) */
    }
    return portSpmText(key, jp ? 0 : lang);
}

/* Tippi's Tattle from the disc made a variant's (plain text: its pages as blank lines, its lines run together, laid
 * out again by the battle as the game's Tattles are), the %d's filled: hp, then atk. 0 when it can't be. */
static int tattleOf(const char* src, int hp, int atk, char* out, size_t size) {
    size_t o = 0;
    int nums = 0;
    const char* p = src;
    while (*p == ' ' || *p == '\n') {
        p++;
    }
    while (*p != '\0' && o + 12 < size) {
        if (*p == '<') {
            const char* e = strchr(p, '>');
            if (e == NULL) {
                break;
            }
            if (!strncmp(p, "<p>", 3) && o > 0) {
                while (o > 0 && (out[o - 1] == ' ' || out[o - 1] == '\n')) {
                    o--;
                }
                out[o++] = '\n';
                out[o++] = '\n';
            }
            p = e + 1;
            continue;
        }
        if (p[0] == '%' && p[1] == 'd') {
            const int v = nums == 0 ? hp : atk;
            if (v < 0) {
                return 0;
            }
            o += (size_t)snprintf(out + o, size - o, "%d", v);
            nums++;
            p += 2;
            continue;
        }
        if (*p == '\n' || *p == '\r') {
            if (o > 0 && out[o - 1] != ' ' && out[o - 1] != '\n') {
                out[o++] = ' ';
            }
            p++;
            continue;
        }
        if ((unsigned char)*p < 0x20) {
            p++;
            continue;
        }
        out[o++] = *p++;
    }
    if (*p != '\0') {
        /* (too long for a variant's Tattle: cut at the last whole page) */
        size_t k = o;
        while (k > 1 && !(out[k - 1] == '\n' && out[k - 2] == '\n')) {
            k--;
        }
        if (k <= 2) {
            return 0;
        }
        o = k - 2;
    }
    while (o > 0 && (out[o - 1] == ' ' || out[o - 1] == '\n')) {
        o--;
    }
    out[o] = '\0';
    return o > 8;
}

/* a name of plain letters the game's font shows (a Japanese disc's: as it is), else NULL */
static const char* plainName(const char* v, int jp) {
    size_t k;
    if (v == NULL || v[0] == '\0') {
        return NULL;
    }
    for (k = 0; v[k] != '\0'; k++) {
        if ((!jp && (unsigned char)v[k] >= 0x80) || (unsigned char)v[k] < 0x20 || v[k] == '<' || k + 1 >= PORT_VARIANT_NAME_MAX) {
            return NULL;
        }
    }
    return v;
}

const char* portSpmFoeName(int i, char* out, int size) {
    char key[32];
    const char* name;
    if (out == NULL || size <= 0) {
        return "";
    }
    if (i < 0 || i >= FOES) {
        out[0] = '\0';
        return out;
    }
    snprintf(key, sizeof(key), "ename_%03d", kFoes[i].ename);
    name = portSpmLinked() ? plainName(discText(key), strcmp(portSpmRegion(), "Japan") == 0) : NULL;
    snprintf(out, (size_t)size, "%s", name != NULL ? name : kFoes[i].english);
    return out;
}

const char* portSpmFoeTattle(int i, int hp, int atk, char* out, int size) {
    char key[32];
    const char* src;
    if (out == NULL || size <= 0) {
        return "";
    }
    out[0] = '\0';
    if (i < 0 || i >= FOES || !portSpmLinked()) {
        return out;
    }
    snprintf(key, sizeof(key), "anna_ehelp_%03d", kFoes[i].ename);
    src = discText(key);
    if (src == NULL || !tattleOf(src, hp, atk, out, (size_t)size)) {
        out[0] = '\0';
    }
    return out;
}

void portSpmFoeTwist(int i, int* atkAdd, int* defAdd) {
    *atkAdd = i >= 0 && i < FOES ? kFoes[i].atkAdd : 0;
    *defAdd = i >= 0 && i < FOES ? kFoes[i].defAdd : 0;
}

int portSpmFoeOfCard(int card) {
    const int i = card - PORT_CARDS_SPM;
    int k;
    if (i < 0 || i >= FOES) {
        return -1;
    }
    for (k = 0; k < i; k++) {
        if (!strcmp(kFoes[k].english, kFoes[i].english)) {
            return -1; /* (one card a name: the Magikoopa's clone is the Magikoopa's) */
        }
    }
    return i;
}

/* --- met in battle: <user>/spm_foes_seen.txt, an English name a line --- */

static unsigned char sSeen[FOES > 0 ? FOES : 1];
static int sSeenRead;

static void seenPath(char* out, size_t size) {
    snprintf(out, size, "%s/spm_foes_seen.txt", portSettingsUserPath());
}

static void seenRead(void) {
    char path[1100], line[96];
    FILE* f;
    int i;
    if (sSeenRead) {
        return;
    }
    sSeenRead = 1;
    seenPath(path, sizeof(path));
    if ((f = portFopen(path, "rb")) == NULL) {
        return;
    }
    while (fgets(line, sizeof(line), f) != NULL) {
        line[strcspn(line, "\r\n")] = '\0';
        for (i = 0; i < FOES; i++) {
            if (!strcmp(kFoes[i].english, line)) {
                sSeen[i] = 1;
            }
        }
    }
    fclose(f);
}

int portSpmFoeSeen(int i) {
    int k;
    seenRead();
    if (i < 0 || i >= FOES) {
        return 0;
    }
    for (k = 0; k < FOES; k++) {
        if (sSeen[k] && !strcmp(kFoes[k].english, kFoes[i].english)) {
            return 1;
        }
    }
    return 0;
}

void portSpmFoeMarkSeen(int i) {
    char path[1100];
    FILE* f;
    seenRead();
    if (i < 0 || i >= FOES || sSeen[i] || portReplayActive()) {
        return;
    }
    sSeen[i] = 1;
    seenPath(path, sizeof(path));
    if ((f = portFopen(path, "ab")) != NULL) {
        fprintf(f, "%s\n", kFoes[i].english);
        fclose(f);
    }
    LOG("%s met: its card is the player's now", kFoes[i].english);
}

int portSpmFoeMove(int i) {
    return i >= 0 && i < FOES ? kFoes[i].move : 0;
}

int portSpmFoeAttack(int i) {
    return i >= 0 && i < FOES ? kFoes[i].attack : 0;
}

const char* portSpmFoeFile(int i) {
    return i >= 0 && i < FOES ? kFoes[i].file : "";
}

/* --- the animations --- */

/* "KUR_W_1" -> letter 'W', rest "1"; "S_1" -> 'S', "1"; 0 if the name isn't of that shape */
static int splitName(const char* name, char* letter, const char** rest) {
    const char* p;
    if (name == NULL) {
        return 0;
    }
    if (name[0] >= 'A' && name[0] <= 'Z' && name[1] == '_' && name[2] >= '0' && name[2] <= '9') {
        *letter = name[0];
        *rest = name + 2;
        return 1;
    }
    for (p = name; *p != '\0'; p++) {
        if (p[0] == '_' && p[1] >= 'A' && p[1] <= 'Z' && p[2] == '_' && p[3] >= '0' && p[3] <= '9') {
            *letter = p[1];
            *rest = p + 3;
            return 1;
        }
    }
    return 0;
}

/* the letters tried for a Thousand-Year Door one, in order; standing is always the last resort */
static const char* lettersFor(char l) {
    switch (l) {
        case 'S': return "SZ";
        case 'N': return "NS";
        case 'W': return "WRJ";
        case 'R': return "RWJ";
        case 'J': return "JRW";
        case 'A': return "AJRW";
        case 'T': return "TNS";
        case 'D': return "DQ";
        case 'K': return "KDQ";
        case 'I': return "IXD";
        case 'X': return "XDQ";
        case 'Y': return "YNQ";
        case 'Q': return "QY";
        case 'Z': return "ZS";
        case 'H': return "HWJ";
        case 'O': return "OAJ";
        default: return NULL;
    }
}

static int eqNoCase(const char* a, const char* b) {
    for (; *a != '\0' && *b != '\0'; a++, b++) {
        if ((*a | 0x20) != (*b | 0x20)) {
            return 0;
        }
    }
    return *a == *b;
}

static int startsNoCase(const char* a, const char* prefix) {
    for (; *prefix != '\0'; a++, prefix++) {
        if (*a == '\0' || (*a | 0x20) != (*prefix | 0x20)) {
            return 0;
        }
    }
    return 1;
}

/* the model's prefix + letter + rest: the same number, its digits alone, number 1, else the first of that letter */
static const char* findAnim(const char (*anims)[PORT_SPM_ANIM_NAME], int count, const char* prefix, char letter, const char* rest) {
    char want[72], digits[16];
    size_t n = 0;
    int i, t, first = -1;
    const char* tries[3];
    while (rest[n] >= '0' && rest[n] <= '9' && n < sizeof(digits) - 1) {
        digits[n] = rest[n];
        n++;
    }
    digits[n] = '\0';
    tries[0] = rest;
    tries[1] = digits;
    tries[2] = "1";
    for (t = 0; t < 3; t++) {
        snprintf(want, sizeof(want), "%s%s%c_%s", prefix, prefix[0] != '\0' ? "_" : "", letter, tries[t]);
        for (i = 0; i < count; i++) {
            if (eqNoCase(anims[i], want)) {
                return anims[i];
            }
        }
    }
    snprintf(want, sizeof(want), "%s%s%c_", prefix, prefix[0] != '\0' ? "_" : "", letter);
    for (i = 0; i < count; i++) {
        if (startsNoCase(anims[i], want) && (first < 0 || strcmp(anims[i], anims[first]) < 0)) {
            first = i;
        }
    }
    return first >= 0 ? anims[first] : NULL;
}

/* the disc's animation the host's ttydAnim is drawn as: never none (standing, else the first of its own) */
const char* portSpmFoeAnim(int foe, const char (*anims)[PORT_SPM_ANIM_NAME], int count, const char* ttydAnim) {
    const char* const prefix = foe >= 0 && foe < FOES ? kFoes[foe].prefix : "";
    char letter = 'S';
    const char* rest = "1";
    const char* order;
    const char* a;
    int i;
    if (!splitName(ttydAnim, &letter, &rest)) {
        letter = 'S';
        rest = "1";
    }
    order = lettersFor(letter);
    if (order == NULL && (a = findAnim(anims, count, prefix, letter, rest)) != NULL) {
        return a;
    }
    for (; order != NULL && *order != '\0'; order++) {
        if ((a = findAnim(anims, count, prefix, *order, rest)) != NULL) {
            return a;
        }
    }
    if ((a = findAnim(anims, count, prefix, 'S', "1")) != NULL) {
        return a;
    }
    for (i = 0; i < count; i++) {
        if (prefix[0] == '\0' || startsNoCase(anims[i], prefix)) {
            return anims[i];
        }
    }
    return count > 0 ? anims[0] : NULL;
}
