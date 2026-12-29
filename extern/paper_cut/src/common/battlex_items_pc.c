/* Paper Cut's own badges and dishes (core/include/port/battlex.h): the badge set, Zess T.'s new dishes and the badge
 * maker's slots in the settings: their names, prices and what each badge grants. They come into the game's item table
 * in port/src/common/battlex_pc.c. */
#include "port/battlex.h"
#include "port/battlex_items.h"
#include "port/gc_numbers.h"
#include "port/luigi_challenge.h"
#include "port/name_clean.h"
#include "port/nostalgic.h"
#include "port/settings.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifndef PORT_HOST_DATA
#define PORT_HOST_DATA
#endif

/* --- the Paper Cut badge set --- */

const PortPcBadge gPortBadgeSet[PORT_BADGE_SET_COUNT] = {
    {"Glass Cannon", "Mario's attack goes up by 2, but he takes double damage.",
     {GC_ITEM_POWER_PLUS, GC_ITEM_POWER_PLUS, GC_ITEM_DOUBLE_PAIN}, GC_ITEM_POWER_PLUS},
    {"Paper Armor", "Mario's defence goes up by 2, but his attack drops by 1.",
     {GC_ITEM_DEFEND_PLUS, GC_ITEM_P_DOWN_D_UP}, GC_ITEM_DEFEND_PLUS},
    {"Second Wind", "Now and then, Mario gets back 1 HP and 1 FP at the start of a turn.",
     {GC_ITEM_HAPPY_HEART, GC_ITEM_HAPPY_FLOWER}, GC_ITEM_HAPPY_HEART},
    {"Charmed Life", "Enemies miss Mario more often, far more when he's in Danger.",
     {GC_ITEM_PRETTY_LUCKY, GC_ITEM_CLOSE_CALL}, GC_ITEM_PRETTY_LUCKY},
    {"Leech Fold", "Mario's attacks heal him 1 HP and 1 FP, but hit 2 weaker.",
     {GC_ITEM_HP_DRAIN_BADGE, GC_ITEM_FP_DRAIN}, GC_ITEM_HP_DRAIN_BADGE},
    {"Showstopper", "Appeals fill far more Star Power, and items used give coins back.",
     {GC_ITEM_SUPER_APPEAL, GC_ITEM_SUPER_APPEAL, GC_ITEM_REFUND}, GC_ITEM_SUPER_APPEAL},
    {"Rush Hour", "Mario's attack goes up by 2 in Danger and by 5 in Peril.",
     {GC_ITEM_POWER_RUSH, GC_ITEM_MEGA_RUSH}, GC_ITEM_MEGA_RUSH},
    {"Charge Kit", "Charge and Super Charge in Mario's Tactics menu.",
     {GC_ITEM_CHARGE, GC_ITEM_SUPER_CHARGE}, GC_ITEM_CHARGE},
    {"Stomp Kit", "Power Jump and Multibounce, one badge.",
     {GC_ITEM_POWER_JUMP, GC_ITEM_MULTIBOUNCE}, GC_ITEM_MULTIBOUNCE},
    {"Hammer Kit", "Power Smash and Hammer Throw, one badge.",
     {GC_ITEM_POWER_SMASH, GC_ITEM_HAMMER_THROW}, GC_ITEM_POWER_SMASH},
    {"Treasure Nose", "More hearts, flowers and items from enemies Mario beats.",
     {GC_ITEM_HEART_FINDER, GC_ITEM_FLOWER_FINDER, GC_ITEM_ITEM_HOG}, GC_ITEM_ITEM_HOG},
    {"Paper Shield P", "The partner's defence goes up by 1; enemies miss them more in Danger.",
     {GC_ITEM_DEFEND_PLUS_P, GC_ITEM_CLOSE_CALL_P}, GC_ITEM_DEFEND_PLUS_P},
};

const PortPcDish gPortDishes[PORT_DISH_COUNT] = {
    {"Glass Cannon Cake", "Attack +2 for 3 turns, but defence -1. Restores 5 HP.", GC_ITEM_POWER_PUNCH, GC_ITEM_CAKE_MIX,
     GC_ITEM_MOUSSE_CAKE, 5, 0, 2, 3, -1, 3},
    {"Paper Armor Stew", "Defence +2 for 3 turns. Restores 5 HP.", GC_ITEM_COURAGE_SHELL, GC_ITEM_DRIED_SHROOM,
     GC_ITEM_SHROOM_BROTH, 5, 0, 0, 0, 2, 3},
    {"Second Wind Tea", "Restores 2 HP and 2 FP each turn for 5 turns.", GC_ITEM_TURTLEY_LEAF, GC_ITEM_TASTY_TONIC,
     GC_ITEM_KOOPA_TEA, 0, 0, 0, 0, 0, 0, 2, 2, 5},
    {"Charmed Crepe", "Makes you hard to hit for 3 turns. Restores 5 HP.", GC_ITEM_CAKE_MIX, GC_ITEM_DIZZY_DIAL,
     GC_ITEM_SHROOM_CREPE, 5, 0, 0, 0, 0, 0, 0, 0, 0, 0, 3},
    {"Leech Linguine", "Restores 10 HP and 5 FP, then 1 HP a turn for 4 turns.", GC_ITEM_FRESH_PASTA,
     GC_ITEM_HP_DRAIN_ITEM, GC_ITEM_SPAGHETTI, 10, 5, 0, 0, 0, 0, 1, 0, 4},
    {"Encore Parfait", "Lets you move twice a turn for 2 turns.", GC_ITEM_PEACHY_PEACH, GC_ITEM_STOPWATCH,
     GC_ITEM_FRUIT_PARFAIT, 0, 5, 0, 0, 0, 0, 0, 0, 0, 0, 0, 2},
    {"Rush Hour Curry", "Attack +3 for 2 turns. Restores 3 HP.", GC_ITEM_HOT_SAUCE, GC_ITEM_POWER_PUNCH, GC_ITEM_SPICY_SOUP,
     3, 0, 3, 2},
    {"Charge Cookies", "Charges your next attack by 3. Restores 5 FP.", GC_ITEM_CAKE_MIX, GC_ITEM_THUNDER_BOLT,
     GC_ITEM_ZESS_COOKIE, 0, 5, 0, 0, 0, 0, 0, 0, 0, 3},
    {"Stomp Stew", "Attack +1 for 4 turns. Restores 10 HP.", GC_ITEM_SUPER_SHROOM, GC_ITEM_POWER_PUNCH, GC_ITEM_SHROOM_ROAST,
     10, 0, 1, 4},
    {"Thorny Hash", "Enemies that hit you take the damage back for 3 turns.", GC_ITEM_COCONUT, GC_ITEM_POWER_PUNCH,
     GC_ITEM_COCONUT_BOMB, 5, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 3},
    {"Treasure Tart", "Restores 15 HP and 15 FP.", GC_ITEM_GOLDEN_LEAF, GC_ITEM_CAKE_MIX, GC_ITEM_PEACH_TART, 15, 15},
    {"Ghost Gelato", "Makes you invisible for 2 turns. Restores 5 FP.", GC_ITEM_ICE_STORM, GC_ITEM_BOOS_SHEET,
     GC_ITEM_ICICLE_POP, 0, 5, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 2},
    {"Iron Omelette", "Defence +3 for 2 turns. Restores 5 HP.", GC_ITEM_MYSTIC_EGG, GC_ITEM_COURAGE_SHELL,
     GC_ITEM_OMELETTE_MEAL, 5, 0, 0, 0, 3, 2},
    {"Paper Plane Pie", "Makes you hard to hit for 3 turns. Restores 5 FP.", GC_ITEM_REPEL_CAPE, GC_ITEM_CAKE_MIX,
     GC_ITEM_HEARTFUL_CAKE, 0, 5, 0, 0, 0, 0, 0, 0, 0, 0, 3},
    {"Heartbeat Jelly", "Restores 20 HP and 20 FP, then 3 HP a turn for 3 turns.", GC_ITEM_JAMMIN_JELLY,
     GC_ITEM_GOLDEN_LEAF, GC_ITEM_JELLY_ULTRA, 20, 20, 0, 0, 0, 0, 3, 0, 3},
    {"Slow Simmer", "Restores 3 HP and 3 FP each turn for 5 turns.", GC_ITEM_SLOW_SHROOM, GC_ITEM_KEEL_MANGO,
     GC_ITEM_HONEY_CANDY, 0, 0, 0, 0, 0, 0, 3, 3, 5},
    /* 0.5.0 (port/include/port/postgame_extra.h) */
    {"Hottest Dog", "So spicy it burns! Restores 15 HP and 5 FP. Attack +2 for 3 turns.", GC_ITEM_HOT_DOG,
     GC_ITEM_FIRE_FLOWER, GC_ITEM_HOT_DOG, 15, 5, 2, 3},
};

static int clampi(int v, int lo, int hi) {
    return v < lo ? lo : v > hi ? hi : v;
}

static char sCustomName[PORT_BADGE_CUSTOM_COUNT][32] PORT_HOST_DATA; /* (badges.txt's: not game state) */

int portBadgeMakerCost(const short grants[PORT_BADGE_GRANTS]) {
    int i, n = 0, sum = 0;
    for (i = 0; i < PORT_BADGE_GRANTS; i++) {
        if (grants[i] >= GC_BADGE_MIN && grants[i] < GC_BADGE_MAX) {
            sum += portBadgeRealCost(grants[i]);
            n++;
        }
    }
    return n == 0 ? 0 : clampi(sum - (n - 1), 1, 99);
}

int portBadgeMakerPrice(int bp) {
    return 20 + 15 * bp;
}

const char* portItemName(int id) {
    if (id >= PORT_BADGE_SET_MIN && id < PORT_BADGE_SET_MIN + PORT_BADGE_SET_COUNT) {
        return gPortBadgeSet[id - PORT_BADGE_SET_MIN].name;
    }
    if (id >= PORT_BADGE_CUSTOM_MIN && id < PORT_BADGE_CUSTOM_MIN + PORT_BADGE_CUSTOM_COUNT) {
        return sCustomName[id - PORT_BADGE_CUSTOM_MIN];
    }
    if (id >= PORT_DISH_MIN && id < PORT_DISH_MIN + PORT_DISH_COUNT) { /* (Paper Mario's dishes: pm64_badges_aurora.c) */
        return gPortDishes[id - PORT_DISH_MIN].name;
    }
    if (id == PORT_BADGE_NOSTALGIC) {
        return "Nostalgic Tunes";
    }
    return portItemNameOther(id);
}

const char* portItemDescription(int id) {
    if (id >= PORT_BADGE_SET_MIN && id < PORT_BADGE_SET_MIN + PORT_BADGE_SET_COUNT) {
        return gPortBadgeSet[id - PORT_BADGE_SET_MIN].description;
    }
    if (id >= PORT_DISH_MIN && id < PORT_DISH_MIN + PORT_DISH_COUNT) { /* (Paper Mario's dishes: pm64_badges_aurora.c) */
        return gPortDishes[id - PORT_DISH_MIN].description;
    }
    if (id == PORT_BADGE_NOSTALGIC) {
        return "Wear it to hear the game's own music again, in place of the soundtrack you chose.";
    }
    return portItemDescriptionOther(id);
}

int portBadgeGrants(int id, const short** grants) {
    const short* g;
    int n;
    if (id >= PORT_BADGE_SET_MIN && id < PORT_BADGE_SET_MIN + PORT_BADGE_SET_COUNT) {
        g = gPortBadgeSet[id - PORT_BADGE_SET_MIN].grants;
    } else {
        return portBadgeGrantsOther(id, grants); /* the badge maker's, Paper Mario 64's, the badge builder's */
    }
    for (n = 0; n < PORT_BADGE_GRANTS && g[n] != 0; n++) {
    }
    *grants = g;
    return n;
}

/* (declared once each: asked for every frame; the settings' table never moves) */
static int* sMakerKeys[PORT_BADGE_CUSTOM_COUNT][2] PORT_HOST_DATA;

/* a made badge's effects packed in one setting: 7 bits each (a badge's index + 1) */
#define MAKER_BITS 7
#define MAKER_MASK ((1 << MAKER_BITS) - 1)

static int* makerKey(int slot, const char* what) {
    const int which = what[0] == 'f' ? 0 : 1; /* "fx", "icon" */
    if (sMakerKeys[slot][which] == NULL) {
        char key[40];
        snprintf(key, sizeof(key), "badge_maker_%d_%s", slot, what);
        sMakerKeys[slot][which] = portSettingsDeclare(key, 0, 0, (1 << (MAKER_BITS * PORT_BADGE_GRANTS)) - 1);
    }
    return sMakerKeys[slot][which];
}

int portBadgeMakerGet(int slot, short grants[PORT_BADGE_GRANTS], int* iconBadge) {
    const int* fx;
    const int* icon;
    int i, n = 0;
    if (slot < 0 || slot >= PORT_BADGE_CUSTOM_COUNT) {
        return 0;
    }
    fx = makerKey(slot, "fx");
    icon = makerKey(slot, "icon");
    for (i = 0; i < PORT_BADGE_GRANTS; i++) {
        const int v = fx != NULL ? (*fx >> (MAKER_BITS * i)) & MAKER_MASK : 0;
        grants[i] = (short)(v > 0 && v <= GC_BADGE_COUNT ? GC_BADGE_MIN + v - 1 : 0);
    }
    /* packed: no gaps */
    for (i = 0; i < PORT_BADGE_GRANTS; i++) {
        if (grants[i] != 0) {
            grants[n++] = grants[i];
        }
    }
    for (i = n; i < PORT_BADGE_GRANTS; i++) {
        grants[i] = 0;
    }
    *iconBadge = icon != NULL && *icon > 0 && *icon <= GC_BADGE_COUNT ? GC_BADGE_MIN + *icon - 1 : 0;
    return n;
}

void portBadgeMakerSet(int slot, const short grants[PORT_BADGE_GRANTS], int iconBadge) {
    int* fx;
    int* icon;
    int i, v = 0, n = 0;
    if (slot < 0 || slot >= PORT_BADGE_CUSTOM_COUNT) {
        return;
    }
    fx = makerKey(slot, "fx");
    icon = makerKey(slot, "icon");
    for (i = 0; i < PORT_BADGE_GRANTS; i++) {
        if (grants[i] >= GC_BADGE_MIN && grants[i] < GC_BADGE_MAX) {
            v |= (grants[i] - GC_BADGE_MIN + 1) << (MAKER_BITS * n++);
        }
    }
    if (fx != NULL) {
        *fx = v;
    }
    if (icon != NULL) {
        *icon = iconBadge >= GC_BADGE_MIN && iconBadge < GC_BADGE_MAX ? iconBadge - GC_BADGE_MIN + 1 : 0;
    }
    portBattlexRefresh();
}

void portBadgeMakerSetName(int slot, const char* name) {
    if (slot >= 0 && slot < PORT_BADGE_CUSTOM_COUNT) {
        snprintf(sCustomName[slot], sizeof(sCustomName[slot]), "%s", name != NULL ? name : "");
        portNameClean(sCustomName[slot]);
    }
}

const char* portBadgeMakerName(int slot) {
    return slot >= 0 && slot < PORT_BADGE_CUSTOM_COUNT ? sCustomName[slot] : "";
}
