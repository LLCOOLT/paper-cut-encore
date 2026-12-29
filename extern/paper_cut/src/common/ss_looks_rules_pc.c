/* Which of the Thousand-Year Door's foes have a cousin among Sticker Star's models, and which of a cousin's animations goes
 * with what the foe plays (core/include/port/ss_looks.h). The table holds names only: nothing of either game. How a cousin is
 * drawn is each game's own (port/src/common/ss_looks_pc.c). */
#include "port/ss_looks.h"

#include <stdio.h>
#include <string.h>

#include "port/gc_numbers.h"
#include "port/settings.h"

/* Every foe with a cousin in Sticker Star's own models. A TTYD model that holds several (c_kuribo: Goomba, Paragoomba,
 * Spiky Goomba) is told apart by the prefix of the animation it plays. Foes it has no good match for (the Pokey, whose
 * body is shortened a segment at a time, with no Sticker Star animation to match; the X-Nauts, Shy Guys it never met) are
 * not in it: they stay as they are. */
const PortSsLook gPortSsLooks[PORT_SS_LOOKS] = {
    {"Goomba", "c_kuribo", "KUR", "e_kuribo_br", "KUR", 25.0f, GC_UNIT_GOOMBA},
    {"Paragoomba", "c_kuribo", "PTK", "e_kuribo_br", "PTK", 25.0f, GC_UNIT_PARAGOOMBA},
    /* (no Spiky Goomba: e_kuribo_toge is only the paper cone a Goomba wears there, not a foe of its own) */
    {"Koopa Troopa", "c_nokoteki", "NKT", "e_nokonoko_g", "NKT", 40.0f, GC_UNIT_KOOPA_TROOPA},
    {"Paratroopa", "c_nokoteki", "PTP", "e_nokonoko_g", "PTT", 40.0f, GC_UNIT_PARATROOPA},
    {"Boo", "c_teresa", "", "e_teresa", "TRS", 32.0f, GC_UNIT_BOO},
    {"Swooper", "c_basabasa", "BSA", "e_basbas", "BSA", 32.0f, GC_UNIT_SWOOPER},
    {"Bob-omb", "c_bomhey", "BOM", "e_bomhei", "BOM", 30.0f, GC_UNIT_BOB_OMB},
    {"Hammer Bro", "c_burosu_h", "BRO", "e_hammer_bros", "HBR", 44.0f, GC_UNIT_HAMMER_BRO},
    {"Fire Bro", "c_burosu_f", "BRO", "e_fire_bros", "FBR", 44.0f, GC_UNIT_FIRE_BRO},
    {"Boomerang Bro", "c_burosu_b", "BRO", "e_boomerang_bros", "BBR", 44.0f, GC_UNIT_BOOMERANG_BRO},
    {"Fuzzy", "c_chorobon", "CBN", "e_chorobon", "CBN", 32.0f, GC_UNIT_FUZZY},
    {"Magikoopa", "c_kamek", "KMK", "e_kamek_b", "KMK", 42.0f, GC_UNIT_MAGIKOOPA},
    {"Bullet Bill", "c_kilr", "KIL", "e_killer", "KLR", 26.0f, GC_UNIT_BULLET_BILL},
    {"Buzzy Beetle", "c_met", "MET", "e_met", "MET", 20.0f, GC_UNIT_BUZZY_BEETLE},
    {"Spike Top", "c_met", "TMT", "e_togemet", "TMT", 26.0f, GC_UNIT_SPIKE_TOP},
    {"Piranha Plant", "c_pakflwr", "PKF", "e_pakkun_flower", "PKF", 48.0f, GC_UNIT_PIRANHA_PLANT},
    {"Dull Bones", "c_karon_h", "KRN", "e_karon", "KRN", 40.0f, GC_UNIT_DULL_BONES},
    {"Chain Chomp", "c_wanwan", "WAN", "e_wanwan", "WAN", 36.0f, GC_UNIT_CHAIN_CHOMP},
    {"Lakitu", "c_jugemu", "JGM", "e_jugem_w", "JGM", 42.0f, GC_UNIT_LAKITU},
    {"Spiny", "c_togezo", "TGZ", "e_togezo_r", "TGZ", 30.0f, GC_UNIT_SPINY},
};

static int* sOn;

static int settingOn(void) {
    if (sOn == NULL) {
        sOn = portSettingsDeclare("ss_looks", 0, 0, 1); /* (ss_looks.cpp's row) */
    }
    return sOn != NULL && *sOn != 0;
}

int portSsLooksOn(void) {
    return settingOn() && portSsOn();
}

int portSsLooksFoeCount(void) {
    return PORT_SS_LOOKS;
}

const char* portSsLooksFoeName(int i) {
    return i >= 0 && i < PORT_SS_LOOKS ? gPortSsLooks[i].english : "";
}

/* --- the animation table --- */

/* "KUR_W_1" -> prefix "KUR", letter 'W', rest "1"; "S_1" -> "", 'S', "1"; 0 if the name isn't of that shape */
int portSsLookSplitName(const char* name, char* prefix, size_t prefixSize, char* letter, const char** rest) {
    const char* p = name;
    const char* last = NULL;
    size_t n = strlen(name);
    /* the letter is the one between the last two underscores whose second is followed by a digit: "TOG_KUR_D_1" */
    for (; *p != '\0'; p++) {
        if (p[0] == '_' && p[1] >= 'A' && p[1] <= 'Z' && p[2] == '_' && p[3] >= '0' && p[3] <= '9') {
            last = p;
            break;
        }
    }
    if (last == NULL && n >= 3 && name[0] >= 'A' && name[0] <= 'Z' && name[1] == '_' && name[2] >= '0' && name[2] <= '9') {
        prefix[0] = '\0';
        *letter = name[0];
        *rest = name + 2;
        return 1;
    }
    if (last == NULL) {
        return 0;
    }
    n = (size_t)(last - name);
    if (n >= prefixSize) {
        return 0;
    }
    memcpy(prefix, name, n);
    prefix[n] = '\0';
    *letter = last[1];
    *rest = last + 3;
    return 1;
}

/* Which Sticker Star letters stand for a TTYD one, in the order tried. An attack has no stand-in but an attack: a foe
 * whose model has none attacks as the game draws it. The letters with no entry stand for only themselves. */
static const char* lettersFor(char l) {
    switch (l) {
        case 'S': return "S";
        case 'N': return "NS";
        case 'W': return "WR";
        case 'R': return "RW";
        case 'T': return "TNS";
        case 'D': return "D";
        case 'K': return "KD";
        case 'I': return "IXD";
        case 'X': return "XDS";
        case 'Y': return "YNS";
        case 'Q': return "QS";
        case 'Z': return "ZS";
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

/* the model's animation for prefix + letter + number rest: the same number, the number without its trailing letters,
   number 1, else the first of that letter */
static const char* findAnim(const PortSsAnimInfo* anims, int count, const char* ssPrefix, char letter, const char* rest) {
    char want[72];
    char digits[16];
    size_t n = 0;
    int i, first = -1;
    while (rest[n] >= '0' && rest[n] <= '9' && n < sizeof(digits) - 1) {
        digits[n] = rest[n];
        n++;
    }
    digits[n] = '\0';
    {
        const char* tries[3] = {rest, digits, "1"};
        int t;
        for (t = 0; t < 3; t++) {
            snprintf(want, sizeof(want), "%s%s%c_%s", ssPrefix, ssPrefix[0] != '\0' ? "_" : "", letter, tries[t]);
            for (i = 0; i < count; i++) {
                if (eqNoCase(anims[i].name, want)) {
                    return anims[i].name;
                }
            }
        }
    }
    snprintf(want, sizeof(want), "%s%s%c_", ssPrefix, ssPrefix[0] != '\0' ? "_" : "", letter);
    for (i = 0; i < count; i++) {
        if (startsNoCase(anims[i].name, want) && (first < 0 || strcmp(anims[i].name, anims[first].name) < 0)) {
            first = i;
        }
    }
    return first >= 0 ? anims[first].name : NULL;
}

/* the Sticker Star animation (of a model's anims) a TTYD animation of foe f is drawn as; NULL none */
const char* portSsLookAnim(const PortSsLook* f, const PortSsAnimInfo* anims, int count, const char* ttydAnim) {
    char prefix[24];
    char letter;
    const char* rest;
    const char* order;
    const char* a;
    if (!portSsLookSplitName(ttydAnim, prefix, sizeof(prefix), &letter, &rest) || strcmp(prefix, f->prefix) != 0) {
        return NULL;
    }
    if (letter == 'A') {
        return findAnim(anims, count, f->ssPrefix, 'A', rest);
    }
    order = lettersFor(letter);
    if (order == NULL) {
        return findAnim(anims, count, f->ssPrefix, letter, rest);
    }
    for (; *order != '\0'; order++) {
        if ((a = findAnim(anims, count, f->ssPrefix, *order, rest)) != NULL) {
            return a;
        }
    }
    return NULL;
}
