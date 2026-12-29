/* How strong Paper Mario 64's enemies are in this game's chapters, and which of the game's enemies each is the cousin of
 * (core/include/port/pm64_foes.h, pm64_enemy.h). Which fights they come to: port/src/common/pm64_foes_pc.c.
 *
 * The scaling rule. Each PM64 enemy has a home chapter (where PM64 first puts it). Its HP and attack are
 * PM64's, times the ratio of a typical TTYD enemy's in the chapter it's met in to a typical PM64 enemy's in
 * its home chapter, rounded, at least 1:
 *
 *   HP     = round(PM64 HP     x kTtydHp[chapter]  / kPm64Hp[home])
 *   Attack = round(PM64 attack x kTtydAtk[chapter] / kPm64Atk[home])
 *            (at most round(1.3 x kTtydAtk[chapter]))
 *
 * (the tables below; a Goomba in Petal Meadows stays 2 HP, 1 attack, a Dry Bones in the Palace of Shadow is
 * 10 HP, 4 attack). The attack is what each of its hits does: the cousin's own move damage moved to it
 * (never below 1). Defence, statuses, coins, Star Points and items stay the TTYD cousin's, so its moves,
 * its weak spots and the area's rewards are TTYD's. */
#include <string.h>

#include "port/enemy_variant.h"
#include "port/gc_numbers.h"
#include "port/pm64_enemy.h"
#include "port/pm64_enemy_list.h"
#include "port/pm64_foes.h"

/* typical HP and attack of an ordinary enemy, chapter 0 (prologue) to 8 */
static const float kTtydHp[9] = {2, 3, 4, 5, 6, 7, 8, 9, 12};
static const float kTtydAtk[9] = {1.0f, 1.2f, 1.8f, 2.4f, 3.0f, 3.4f, 3.8f, 4.4f, 5.2f};
static const float kPm64Hp[9] = {3, 3, 4, 6, 7, 9, 8, 11, 10};
static const float kPm64Atk[9] = {1, 1, 2, 2, 3, 3, 3, 4, 5};

/* PM64's attack and home chapter, by the PM64 enemy's English name (pm64_enemy_pc.c's table) */
static const struct {
    const char* name;
    int attack, home;
} kPm64[] = {
    {"Goomba", 1, 1},          {"Spiked Goomba", 2, 1},    {"Paragoomba", 1, 1},      {"Koopa Troopa", 1, 1},
    {"Paratroopa", 1, 1},      {"Fuzzy", 1, 1},            {"Bob-omb", 1, 1},         {"Bullet Bill", 2, 1},
    {"Bill Blaster", 0, 1},    {"Monty Mole", 2, 2},       {"Cleft", 2, 2},           {"Pokey", 2, 2},
    {"Bandit", 2, 2},          {"Pokey Mummy", 2, 2},      {"Buzzy Beetle", 2, 2},    {"Swooper", 3, 2},
    {"Stone Chomp", 3, 2},     {"Forest Fuzzy", 1, 3},     {"Hyper Goomba", 1, 3},    {"Hyper Paragoomba", 1, 3},
    {"Hyper Cleft", 3, 3},     {"Shy Guy", 2, 4},          {"Jungle Fuzzy", 2, 5},    {"Putrid Piranha", 3, 5},
    {"Lava Bubble", 4, 5},     {"Spike Top", 3, 5},        {"Lakitu", 2, 6},          {"Spiny", 3, 6},
    {"Crazee Dayzee", 2, 6},   {"Amazy Dayzee", 4, 6},     {"Ruff Puff", 4, 6},       {"Frost Piranha", 4, 7},
    {"Ember", 4, 8},           {"Dry Bones", 4, 8},        {"Bony Beetle", 3, 8},     {"Magikoopa", 3, 8},
    {"Koopatrol", 4, 8},       {"Hammer Bro", 4, 8},       {"Gloomba", 2, 5},         {"Paragloomba", 2, 5},
    {"Spiked Gloomba", 3, 5},  {"Dark Koopa", 3, 5},       {"Dark Paratroopa", 3, 5},
};

/* the TTYD cousin's usual hit, so the PM64 enemy's attack can stand in for it */
static int hostAttack(int kind) {
    switch (kind) {
    case GC_UNIT_GOOMBA: case GC_UNIT_PARAGOOMBA: case GC_UNIT_FUZZY: case GC_UNIT_HYPER_GOOMBA: case GC_UNIT_HYPER_PARAGOOMBA:
    case GC_UNIT_GOOMBA_GLITZVILLE: case GC_UNIT_LAKITU: case GC_UNIT_BILL_BLASTER:
        return 1;
    case GC_UNIT_SPIKY_GOOMBA: case GC_UNIT_KOOPA_TROOPA: case GC_UNIT_PARATROOPA: case GC_UNIT_BOB_OMB: case GC_UNIT_CLEFT:
    case GC_UNIT_BANDIT: case GC_UNIT_CRAZEE_DAYZEE: case GC_UNIT_SPIKE_TOP: case GC_UNIT_BUZZY_BEETLE:
        return 2;
    case GC_UNIT_POKEY: case GC_UNIT_POISON_POKEY: case GC_UNIT_SWOOPER: case GC_UNIT_GREEN_FUZZY: case GC_UNIT_FLOWER_FUZZY:
    case GC_UNIT_PUTRID_PIRANHA: case GC_UNIT_SPINY: case GC_UNIT_GLOOMBA: case GC_UNIT_PARAGLOOMBA: case GC_UNIT_HYPER_CLEFT:
    case GC_UNIT_BIG_BANDIT:
        return 3;
    case GC_UNIT_BULLET_BILL: case GC_UNIT_LAVA_BUBBLE: case GC_UNIT_RUFF_PUFF: case GC_UNIT_MAGIKOOPA: case GC_UNIT_KOOPATROL:
    case GC_UNIT_HAMMER_BRO: case GC_UNIT_SPIKY_GLOOMBA: case GC_UNIT_DARK_KOOPA: case GC_UNIT_DARK_PARATROOPA:
        return 4;
    case GC_UNIT_FROST_PIRANHA: case GC_UNIT_EMBER: case GC_UNIT_DRY_BONES: case GC_UNIT_RED_SPIKY_BUZZY: case GC_UNIT_RED_CHOMP:
        return 5;
    case GC_UNIT_AMAZY_DAYZEE:
        return 20;
    default:
        return 2;
    }
}

static int pm64Index(int i, int* attack, int* home) {
    const Pm64EnemyInfo* e = portPm64EnemyInfo(i);
    size_t k;
    *attack = 1;
    *home = 1;
    if (e == NULL) {
        return 0;
    }
    for (k = 0; k < sizeof(kPm64) / sizeof(kPm64[0]); k++) {
        if (strcmp(kPm64[k].name, e->english) == 0) {
            *attack = kPm64[k].attack;
            *home = kPm64[k].home;
            return 1;
        }
    }
    return 1;
}

int portPm64FoeHome(int i) {
    int atk, home;
    return pm64Index(i, &atk, &home) ? home : 1;
}

static int scaled(float v, float to, float from) {
    const int r = (int)(v * to / from + 0.5f);
    return r < 1 ? 1 : r;
}

/* an attack scaled to the chapter, at most 1.3 times the chapter's usual (a foe strong for its own chapter, as
 * Clubba's 3 in chapter 3, would otherwise come out far above the enemies beside it: 7 in chapter 7) */
static int attackScaled(float v, int chapter, int home) {
    const int r = scaled(v, kTtydAtk[chapter], kPm64Atk[home]);
    const int cap = (int)(kTtydAtk[chapter] * 1.3f + 0.5f);
    return r > cap ? cap : r;
}

int portPm64FoeHp(int i, int chapter) {
    const Pm64EnemyInfo* e = portPm64EnemyInfo(i);
    int atk, home;
    if (e == NULL || !pm64Index(i, &atk, &home)) {
        return 1;
    }
    chapter = chapter < 0 ? 0 : chapter > 8 ? 8 : chapter;
    return scaled((float)e->hp, kTtydHp[chapter], kPm64Hp[home]);
}

int portPm64FoeScale(int value, int home, int chapter, int attack) {
    chapter = chapter < 0 ? 0 : chapter > 8 ? 8 : chapter;
    home = home < 0 ? 0 : home > 8 ? 8 : home;
    if (value <= 0) {
        return 0;
    }
    return attack ? attackScaled((float)value, chapter, home)
                  : scaled((float)value, kTtydHp[chapter], kPm64Hp[home]);
}

int portPm64FoeAttack(int i, int chapter) {
    int atk, home;
    if (!pm64Index(i, &atk, &home)) {
        return 1;
    }
    chapter = chapter < 0 ? 0 : chapter > 8 ? 8 : chapter;
    return atk <= 0 ? 0 : attackScaled((float)atk, chapter, home);
}

/* --- at a depth (the play modes': port/include/port/pm64_enemy.h) --- */

int portPm64EnemyVariantAt(int i, int kind, int chapter, PortEnemyVariant* out) {
    const Pm64EnemyInfo* e = portPm64EnemyInfo(i);
    int hp, atk;
    if (e == NULL || !portPm64EnemyVariant(i, out)) {
        return 0;
    }
    kind = kind > 0 ? kind : e->host;
    hp = portPm64FoeHp(i, chapter);
    atk = portPm64FoeAttack(i, chapter);
    out->hpPercent = 100;
    out->hpAdd = hp - e->hp;
    out->attack = atk - hostAttack(kind);
    if (hostAttack(kind) + out->attack < 1) {
        out->attack = 1 - hostAttack(kind);
    }
    return 1;
}

void portPm64VariantNumbers(const PortEnemyVariant* v, int* hp, int* attack) {
    const Pm64EnemyInfo* e = v != NULL && v->pm64 > 0 ? portPm64EnemyInfo(v->pm64 - 1) : NULL;
    int atk, home;
    *hp = *attack = 0;
    if (e == NULL) {
        return;
    }
    *hp = e->hp * v->hpPercent / 100 + v->hpAdd;
    *hp = *hp < 1 ? 1 : *hp > 9999 ? 9999 : *hp;
    pm64Index(v->pm64 - 1, &atk, &home);
    if (atk > 0) { /* (a Bill Blaster never hits, its Bullet Bills do) */
        *attack = hostAttack(v->baseKind) + v->attack;
        *attack = *attack < 0 ? 0 : *attack;
    }
}

void portPm64EnemyDepthAdjust(PortEnemyVariant* v, int chapter) {
    const Pm64EnemyInfo* e;
    int i, raw, hp, atk;
    if (v == NULL || v->pm64 <= 0 || chapter < 0 || (e = portPm64EnemyInfo(v->pm64 - 1)) == NULL) {
        return;
    }
    i = v->pm64 - 1;
    raw = e->hp * v->hpPercent / 100;
    hp = portPm64FoeHp(i, chapter) * v->hpPercent / 100;
    v->hpAdd += hp - raw;
    /* (its own attack change kept over the depth's: the maker's default, the table's, is its host's hit) */
    atk = portPm64FoeAttack(i, chapter) - hostAttack(v->baseKind);
    v->attack += atk - e->attack;
    if (hostAttack(v->baseKind) + v->attack < 1) {
        v->attack = 1 - hostAttack(v->baseKind);
    }
}

int portPm64DepthOfLevel(int level) {
    /* Mario's level as the story has it by each chapter's end (PM64's and TTYD's alike: about 3 a chapter) */
    const int c = (level + 1) / 3;
    return c < 0 ? 0 : c > 8 ? 8 : c;
}

int portPm64FoesChapter(const char* map) {
    static const struct {
        const char area[4];
        int chapter;
    } kAreas[] = {
        {"tik", 0}, {"hei", 1}, {"nok", 1}, {"gon", 1}, {"win", 2}, {"mri", 2}, {"tou", 3}, {"usu", 4},
        {"gra", 4}, {"jin", 4}, {"muj", 5}, {"dou", 5}, {"hom", 6}, {"eki", 6}, {"rsh", 6}, {"pik", 6},
        {"bom", 7}, {"moo", 7}, {"aji", 7}, {"las", 8},
    };
    size_t k;
    if (map == NULL || strlen(map) < 4 || map[3] != '_' || map[4] == 'm') {
        return -1; /* (the play modes' own maps: "<area>_m0" ...) */
    }
    for (k = 0; k < sizeof(kAreas) / sizeof(kAreas[0]); k++) {
        if (strncmp(map, kAreas[k].area, 3) == 0) {
            return kAreas[k].chapter;
        }
    }
    return -1;
}

/* --- the cousins --- */

int portPm64CousinOf(int kind, int standIns, unsigned pick) {
    int k, options = 0;
    for (k = 0; k < PORT_PM64_ENEMIES; k++) {
        options += gPortPm64Enemies[k].host == kind && (standIns || !portPm64EnemyStandIn(k));
    }
    if (options == 0) {
        return -1;
    }
    options = (int)(pick % (unsigned)options);
    for (k = 0; k < PORT_PM64_ENEMIES; k++) {
        if (gPortPm64Enemies[k].host == kind && (standIns || !portPm64EnemyStandIn(k)) && options-- == 0) {
            return k;
        }
    }
    return -1;
}
