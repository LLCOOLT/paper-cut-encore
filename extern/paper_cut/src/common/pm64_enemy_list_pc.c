/* Paper Mario 64 enemies (core/include/port/pm64_enemy.h): the table, their texts from the linked ROM, the
 * variants that make them and the ones met on this device. Sprite indices and animation numbers are the sprite
 * archive's; HP as PM64 has them, attack and defence our own fitting numbers on top of each host's. Their battle
 * draw as PM64 sprites: port/src/common/pm64_enemy_pc.c. */
#include "port/enemy_variant.h"
#include "port/file_pc.h"
#include "port/file_write.h"
#include "port/gc_numbers.h"
#include "port/pm64.h"
#include "port/pm64_enemy.h"
#include "port/pm64_enemy_list.h"
#include "port/pm64_foes.h"

#include "port/pm64_tattle.h"
#include "port/settings.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* english, name and Tattle messages, sprite, palette, idle, walk, hurt, host, hp, attack, defense, fly, touch.
 * fly and touch are PM64's own, not the host's: a TTYD Ember or Bullet Bill only floats and takes the hammer,
 * PM64's fly out of its reach; a TTYD Putrid or Frost Piranha is spiky on top, PM64's are stomped; a TTYD Spiny
 * or Pokey also hurts the hammer, PM64's only a jump. Defence stays the host's (pm64_foes_pc.c), and a host's
 * script may still change its touch as it moves (a Lakitu holding a Spiny egg, a Ruff Puff charged). */
const Pm64EnemyInfo gPortPm64Enemies[] = {
    {"Goomba", 0x00, 0x00, 37, 0, 1, 2, 5, GC_UNIT_GOOMBA, 2, 0, 0, 0, 0},
    {"Spiked Goomba", 0x01, 0x01, 38, 0, 1, 2, 6, GC_UNIT_SPIKY_GOOMBA, 2, 0, 0, 0, PM64_TOUCH_SPIKE},
    {"Paragoomba", 0x02, 0x02, 39, 0, 1, 3, 6, GC_UNIT_PARAGOOMBA, 2, 0, 0, 1, 0},
    {"Koopa Troopa", 0x07, 0x07, 40, 1, 1, 3, 11, GC_UNIT_KOOPA_TROOPA, 4, 0, 0, 0, 0},
    {"Paratroopa", 0x08, 0x08, 41, 1, 1, 2, 7, GC_UNIT_PARATROOPA, 4, 0, 0, 1, 0},
    {"Fuzzy", 0x09, 0x09, 42, 0, 1, 2, 8, GC_UNIT_FUZZY, 3, 0, 0, 0, 0},
    {"Bob-omb", 0x0A, 0x0A, 43, 0, 2, 4, 14, GC_UNIT_BOB_OMB, 3, 0, 0, 0, 0},
    {"Bullet Bill", 0x0B, 0x0B, 44, 0, 1, 1, 5, GC_UNIT_BULLET_BILL, 2, 0, 0, 1, 0},
    {"Bill Blaster", 0x0C, 0x0C, 45, 0, 1, 1, 3, GC_UNIT_BILL_BLASTER, 5, 0, 0, 0, 0},
    {"Monty Mole", 0x14, 0x14, 46, 0, 1, 2, 5, GC_UNIT_BIG_BANDIT, 3, 0, 0, 0, 0},
    {"Cleft", 0x15, 0x15, 47, 0, 2, 6, 8, GC_UNIT_CLEFT, 2, 0, 0, 0, PM64_TOUCH_SPIKE},
    {"Pokey", 0x16, 0x16, 48, 0, 4, 8, 12, GC_UNIT_POKEY, 4, 0, 0, 0, PM64_TOUCH_SPIKE},
    {"Bandit", 0x17, 0x17, 49, 0, 1, 5, 9, GC_UNIT_BANDIT, 5, 0, 0, 0, 0},
    {"Pokey Mummy", 0x18, 0x18, 48, 1, 4, 8, 12, GC_UNIT_POISON_POKEY, 4, 0, 0, 0, PM64_TOUCH_SPIKE},
    {"Buzzy Beetle", 0x19, 0x19, 50, 0, 1, 3, 7, GC_UNIT_BUZZY_BEETLE, 3, 0, 0, 0, 0},
    {"Swooper", 0x1A, 0x1A, 51, 0, 2, 6, 21, GC_UNIT_SWOOPER, 4, 0, 0, 0, 0},
    {"Stone Chomp", 0x1E, 0x1E, 52, 0, 1, 1, 6, GC_UNIT_RED_CHOMP, 4, 0, 0, 0, 0},
    {"Forest Fuzzy", 0x20, 0x20, 42, 1, 1, 2, 8, GC_UNIT_GREEN_FUZZY, 6, 0, 0, 0, 0},
    {"Hyper Goomba", 0x21, 0x21, 37, 2, 1, 2, 5, GC_UNIT_HYPER_GOOMBA, 7, 0, 0, 0, 0},
    {"Hyper Paragoomba", 0x22, 0x22, 39, 2, 1, 3, 6, GC_UNIT_HYPER_PARAGOOMBA, 7, 0, 0, 1, 0},
    {"Hyper Cleft", 0x23, 0x23, 47, 1, 2, 6, 8, GC_UNIT_HYPER_CLEFT, 4, 0, 0, 0, PM64_TOUCH_SPIKE},
    {"Shy Guy", 0x27, 0x29, 58, 0, 1, 2, 12, GC_UNIT_GOOMBA_GLITZVILLE, 7, 1, 0, 0, 0},
    {"Jungle Fuzzy", 0x35, 0x37, 42, 3, 1, 2, 8, GC_UNIT_FLOWER_FUZZY, 7, 0, 0, 0, 0},
    {"Putrid Piranha", 0x37, 0x39, 53, 0, 1, 2, 14, GC_UNIT_PUTRID_PIRANHA, 12, 0, 0, 0, 0},
    {"Lava Bubble", 0x38, 0x3A, 69, 0, 1, 2, 7, GC_UNIT_LAVA_BUBBLE, 9, 0, 0, 1, PM64_TOUCH_FIRE},
    {"Spike Top", 0x39, 0x3B, 76, 0, 3, 6, 19, GC_UNIT_SPIKE_TOP, 4, 0, 0, 0, PM64_TOUCH_SPIKE},
    {"Lakitu", 0x3D, 0x42, 72, 0, 1, 2, 7, GC_UNIT_LAKITU, 12, 0, 0, 1, 0},
    {"Spiny", 0x3E, 0x43, 73, 0, 1, 3, 9, GC_UNIT_SPINY, 5, 0, 0, 0, PM64_TOUCH_SPIKE},
    {"Crazee Dayzee", 0x40, 0x45, 71, 0, 1, 2, 8, GC_UNIT_CRAZEE_DAYZEE, 8, 0, 0, 0, 0},
    {"Amazy Dayzee", 0x41, 0x46, 71, 1, 1, 2, 8, GC_UNIT_AMAZY_DAYZEE, 20, 0, 0, 0, 0},
    {"Ruff Puff", 0x44, 0x49, 124, 0, 1, 3, 6, GC_UNIT_RUFF_PUFF, 10, 0, 0, 1, 0},
    {"Frost Piranha", 0x4A, 0x50, 53, 1, 1, 2, 14, GC_UNIT_FROST_PIRANHA, 10, 0, 0, 0, 0},
    {"Ember", 0x59, 0x60, 69, 1, 1, 2, 7, GC_UNIT_EMBER, 8, 0, 0, 1, PM64_TOUCH_FIRE},
    {"Dry Bones", 0x5A, 0x61, 82, 0, 2, 3, 7, GC_UNIT_DRY_BONES, 8, 0, 0, 0, 0},
    {"Bony Beetle", 0x5B, 0x62, 84, 0, 4, 12, 24, GC_UNIT_RED_SPIKY_BUZZY, 8, 0, 0, 0, PM64_TOUCH_SPIKE},
    {"Magikoopa", 0x5C, 0x63, 85, 0, 1, 1, 4, GC_UNIT_MAGIKOOPA, 11, 0, 0, 0, 0},
    {"Koopatrol", 0x5D, 0x67, 88, 0, 1, 3, 11, GC_UNIT_KOOPATROL, 8, 0, 0, 0, PM64_TOUCH_SPIKE},
    {"Hammer Bro", 0x5E, 0x68, 89, 0, 2, 4, 14, GC_UNIT_HAMMER_BRO, 10, 0, 0, 0, 0},
    {"Gloomba", 0x6B, 0x79, 37, 4, 1, 2, 5, GC_UNIT_GLOOMBA, 7, 0, 0, 0, 0},
    {"Paragloomba", 0x6C, 0x7A, 39, 3, 1, 3, 6, GC_UNIT_PARAGLOOMBA, 7, 0, 0, 1, 0},
    {"Spiked Gloomba", 0x6D, 0x7B, 38, 1, 1, 2, 6, GC_UNIT_SPIKY_GLOOMBA, 7, 0, 0, 0, PM64_TOUCH_SPIKE},
    {"Dark Koopa", 0x6E, 0x7C, 40, 0, 1, 3, 11, GC_UNIT_DARK_KOOPA, 8, 0, 0, 0, 0},
    {"Dark Paratroopa", 0x6F, 0x7D, 41, 0, 1, 2, 7, GC_UNIT_DARK_PARATROOPA, 8, 0, 0, 1, 0},
};

_Static_assert(sizeof(gPortPm64Enemies) / sizeof(gPortPm64Enemies[0]) == PORT_PM64_ENEMIES, "the table is as long as pm64_enemy_list.h says");
#define ENEMIES PORT_PM64_ENEMIES

int portPm64EnemyCount(void) {
    return ENEMIES;
}

const Pm64EnemyInfo* portPm64EnemyInfo(int i) {
    return i >= 0 && i < ENEMIES ? &gPortPm64Enemies[i] : NULL;
}

int portPm64EnemyStandIn(int i) {
    return i >= 0 && i < ENEMIES && (gPortPm64Enemies[i].host == GC_UNIT_BIG_BANDIT || gPortPm64Enemies[i].host == GC_UNIT_GOOMBA_GLITZVILLE);
}

const char* portPm64EnemyName(int i, char* out, int size) {
    if (size <= 0) {
        return out;
    }
    out[0] = '\0';
    if (i < 0 || i >= ENEMIES) {
        return out;
    }
    if (portPm64MessageText(PM64_MSG(0x29, gPortPm64Enemies[i].nameMsg), portPm64GameLanguage(), out, (size_t)size) <= 0) {
        snprintf(out, (size_t)size, "%s", gPortPm64Enemies[i].english);
    }
    return out;
}

const char* portPm64EnemyTattle(int i, char* out, int size) {
    if (size <= 0) {
        return out;
    }
    out[0] = '\0';
    if (i >= 0 && i < ENEMIES) {
        portPm64TattleText(gPortPm64Enemies[i].tattleMsg, 0, 0, out, size);
    }
    return out;
}

int portPm64EnemyVariant(int i, PortEnemyVariant* out) {
    const Pm64EnemyInfo* e = portPm64EnemyInfo(i);
    if (e == NULL || portPm64Linked() == PM64_NONE) {
        return 0;
    }
    portEnemyVariantInit(out, e->host);
    out->pm64 = i + 1;
    out->attack = e->attack;
    out->defense = e->defense;
    snprintf(out->name, sizeof(out->name), "%s", e->english);
    return 1;
}

/* --- seen on this PC --- */

/* the enemies, then the newcomers (pm64_newcomers_pc.c): 0 not met, 1 met in a fight, 2 marked by hand (the
   Practice tab's editor; "<name> (marked)" in the file) */
#define NEWCOMERS_MAX 16
#define SEEN_SLOTS (ENEMIES + NEWCOMERS_MAX)

static unsigned char sSeen[SEEN_SLOTS];
static int sSeenRead;
static const char kMarked[] = " (marked)";

static int seenSlots(void) {
    const int n = portPm64NewcomerCount();
    return ENEMIES + (n < NEWCOMERS_MAX ? n : NEWCOMERS_MAX);
}

static const char* slotName(int k) {
    return k < ENEMIES ? gPortPm64Enemies[k].english : portPm64NewcomerEnglish(k - ENEMIES);
}

static void seenPath(char* out, size_t size) {
    snprintf(out, size, "%s/pm64_tattles.txt", portSettingsUserPath());
}

static void seenRead(void) {
    char path[1024], line[96];
    FILE* f;
    if (sSeenRead) {
        return;
    }
    sSeenRead = 1;
    seenPath(path, sizeof(path));
    if ((f = portKeptOpen(path, "r", &sSeenRead)) == NULL) {
        return;
    }
    while (fgets(line, sizeof(line), f) != NULL) {
        size_t len = strcspn(line, "\r\n");
        int k, how = 1;
        line[len] = '\0';
        if (len > sizeof(kMarked) - 1 && strcmp(line + len - (sizeof(kMarked) - 1), kMarked) == 0) {
            line[len - (sizeof(kMarked) - 1)] = '\0';
            how = 2;
        }
        for (k = 0; k < seenSlots(); k++) {
            if (strcmp(line, slotName(k)) == 0 && (sSeen[k] == 0 || how == 1)) {
                sSeen[k] = (unsigned char)how;
            }
        }
    }
    fclose(f);
}

static int seenCount(void) {
    int k, met = 0;
    for (k = 0; k < seenSlots(); k++) {
        met += sSeen[k] != 0;
    }
    return met;
}

static void seenWrite(void) {
    char path[1024];
    FILE* f;
    int k;
    seenPath(path, sizeof(path));
    if ((f = portFileWriteOpen(path, "w")) == NULL) {
        return;
    }
    fprintf(f, "# Paper Mario 64 enemies met in battle (the Tattle Log's Paper Mario 64 page; \"(marked)\": by hand)\n");
    for (k = 0; k < seenSlots(); k++) {
        if (sSeen[k] != 0) {
            fprintf(f, "%s%s\n", slotName(k), sSeen[k] == 2 ? kMarked : "");
        }
    }
    portFileWriteCloseLater(f, path); /* (in a battle: never waited for) */
}

void portPm64EnemyMark(int k) {
    seenRead();
    if (k < 0 || k >= seenSlots() || sSeen[k] == 1) {
        return;
    }
    sSeen[k] = 1; /* (one marked by hand, met now in a fight: met) */
    printf("[pm64] tattle log: %s met (No. %d), %d of %d enemies\n", slotName(k), k + 1, seenCount(), seenSlots());
    fflush(stdout);
    seenWrite();
}

static void seenSet(int k, int on) {
    seenRead();
    if (k < 0 || k >= seenSlots() || (sSeen[k] != 0) == (on != 0)) {
        return;
    }
    sSeen[k] = on ? 2 : 0;
    printf("[pm64] tattle log edit: %s %s (No. %d), %d of %d\n", slotName(k), on ? "marked met" : "cleared", k + 1,
           seenCount(), seenSlots());
    fflush(stdout);
    seenWrite();
}

void portPm64EnemyMetNamed(const char* english) {
    static const char* sLast;
    int k;
    if (english == NULL || english == sLast) {
        return; /* (the same unit drawn frame after frame: looked up once) */
    }
    sLast = english;
    for (k = 0; k < seenSlots(); k++) {
        if (strcmp(slotName(k), english) == 0) {
            portPm64EnemyMark(k);
            return;
        }
    }
}

int portPm64EnemySeen(int i) {
    seenRead();
    return i >= 0 && i < ENEMIES && sSeen[i] != 0;
}

int portPm64EnemyMetInPlay(int i) {
    seenRead();
    return i >= 0 && i < ENEMIES && sSeen[i] == 1;
}

void portPm64EnemySetSeen(int i, int on) {
    if (i >= 0 && i < ENEMIES) {
        seenSet(i, on);
    }
}

int portPm64NewcomerSeen(int i) {
    seenRead();
    return i >= 0 && ENEMIES + i < seenSlots() && sSeen[ENEMIES + i] != 0;
}

int portPm64NewcomerMetInPlay(int i) {
    seenRead();
    return i >= 0 && ENEMIES + i < seenSlots() && sSeen[ENEMIES + i] == 1;
}

void portPm64NewcomerSetSeen(int i, int on) {
    if (i >= 0 && ENEMIES + i < seenSlots()) {
        seenSet(ENEMIES + i, on);
    }
}

/* --- the PM64 bosses tattled (each its own Tattle Log entry: pm64_bosses_aurora.c), by key, in
   <user>/pm64_boss_tattles.txt (a line each) --- */
#define BOSS_KEYS 96

static char sBossKey[BOSS_KEYS][48];
static int sBossKeys = -1;

static void bossKeysPath(char* out, size_t size) {
    snprintf(out, size, "%s/pm64_boss_tattles.txt", portSettingsUserPath());
}

static int sBossKeysRead;

static int bossKeysWrite(void) {
    char path[1024];
    FILE* f;
    int i;
    bossKeysPath(path, sizeof(path));
    if ((f = portFileWriteOpen(path, "w")) == NULL) {
        return 0;
    }
    fprintf(f, "# Paper Mario 64 bosses tattled (each one's own Tattle Log entry)\n");
    for (i = 0; i < sBossKeys; i++) {
        fprintf(f, "%s\n", sBossKey[i]);
    }
    return portFileWriteClose(f, path);
}

/* (it couldn't be read before: those tattled meanwhile stay, the file's others after them) */
static void bossKeysRead(void) {
    char path[1024], line[64];
    int met, i;
    FILE* f;
    if (sBossKeysRead) {
        return;
    }
    met = sBossKeys = sBossKeys < 0 ? 0 : sBossKeys;
    bossKeysPath(path, sizeof(path));
    if ((f = portKeptOpen(path, "r", &sBossKeysRead)) == NULL) {
        return;
    }
    while (sBossKeys < BOSS_KEYS && fgets(line, sizeof(line), f) != NULL) {
        const size_t n = strcspn(line, "\r\n");
        int c = n == sizeof(line) - 1 ? 0 : '\n';
        /* (a line longer than this, as the file's heading is: its end is no key. Read as one, "y)", it was written back
           and one more came each time, until none of the bosses' own had room) */
        while (c != '\n' && c != EOF) {
            c = fgetc(f);
        }
        if (n == 2 && line[0] == 'y' && line[1] == ')') {
            line[0] = '#'; /* (one an older version wrote: not taken, so the next write leaves it out) */
        }
        line[n] = '\0';
        for (i = 0; i < met && strcmp(sBossKey[i], line) != 0; i++) {
        }
        if (n > 0 && line[0] != '#' && i == met) {
            snprintf(sBossKey[sBossKeys++], sizeof(sBossKey[0]), "%s", line);
        }
    }
    fclose(f);
    if (met > 0) {
        bossKeysWrite();
    }
}

int portPm64BossTattledKey(const char* key) {
    int i;
    bossKeysRead();
    for (i = 0; key != NULL && i < sBossKeys; i++) {
        if (strcmp(sBossKey[i], key) == 0) {
            return 1;
        }
    }
    return 0;
}

int portPm64BossTattleMarkKey(const char* key) {
    if (key == NULL || key[0] == '\0' || portPm64BossTattledKey(key) || sBossKeys >= BOSS_KEYS) {
        return 0;
    }
    snprintf(sBossKey[sBossKeys++], sizeof(sBossKey[0]), "%s", key);
    (void)bossKeysWrite();
    return 1;
}

int portPm64BossTattleClearKey(const char* key) {
    int i, at = -1;
    bossKeysRead();
    for (i = 0; key != NULL && i < sBossKeys; i++) {
        if (strcmp(sBossKey[i], key) == 0) {
            at = i;
        }
    }
    if (at < 0) {
        return 0;
    }
    memmove(sBossKey[at], sBossKey[at + 1], sizeof(sBossKey[0]) * (size_t)(sBossKeys - at - 1));
    sBossKeys--;
    (void)bossKeysWrite();
    return 1;
}
