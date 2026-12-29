/* Tayce T.'s recipes (docs/ROM_EXTRAS.md, port/include/port/pm64_media.h): Paper Mario 64's dishes the
 * Thousand-Year Door hasn't got, and the ingredients for them it hasn't got either, as items
 * PORT_PM64_FOOD_MIN + i (port/include/port/battlex.h). Zess T. cooks them from Paper Mario's own recipes
 * (gor_01.c cook_chk/cook_chk2 through portRecipeCook1/portRecipeCook and portPm64RecipeFirst); Rowf sells the
 * ingredients (pm64_badges_aurora.c); the Start menu's recipe book lists them (qol_pc.c).
 *
 * Their names and descriptions are the linked ROM's in the game's text language, else ours (port/pm64_text.h), what
 * they restore the ROM's (its item table, PM64_SEG_ITEMS), their icons its icon archive's; the numbers below are Paper Mario's too, for a ROM linked before the item table was
 * read and for a save that holds them with no ROM linked (they stay food: the game's look, the English name).
 *
 * Effects on the game's machinery: a dish restores HP and FP as Zess T.'s dishes do (ItemWeaponData_CookingItem's
 * recovery); Super Soda also cures as a Tasty Tonic; the Egg Missile is thrown as an Egg Bomb; the Kooky Cookie
 * and the Strange Cake electrify, hide or put the eater to sleep as the Love Pudding does (re-picked each turn).
 *
 * Recipes: Paper Mario's tables (Tayce T.'s one-ingredient list, her 29 x 29 two-ingredient grid and her eight
 * dish-with-dish recipes), with its ingredients as the game's own where the game has them (Koopa Leaf as the
 * Turtley Leaf, Dried Pasta as Fresh Pasta, the Egg as the Mystic Egg; both games make Koopa Tea, Spaghetti and
 * the Fried Egg from them). Paper Mario's results the game has (Koopa Tea, Spaghetti, Electro Pop, Fire Pop,
 * Honey Shroom ...) are the game's items. A pair the game has its own recipe for stays the game's, except four
 * pairs whose game dish has other recipes, so that four dishes can be made at all (kFirst). Left out: the
 * recipes that need a berry or Dried Fruit (every dish they make has another way), the Coco Pop and the Jelly
 * Pop (their only recipes are the game's Coco Candy's and Jelly Candy's, much the same dishes), the Mistakes.
 *
 * In battle, as in Paper Mario, the Super Soda restores FP and cures, the Egg Missile is thrown, the Kooky Cookie
 * does what the Strange Cake does (the same random ailment); the rest are plain food.
 *
 * Only with a ROM linked and "pm64_recipes" on; online only when every player has the ROM. */
#include "port/gc_numbers.h"
#include "port/pm64.h"
#include "port/pm64_media.h"
#include "port/pm64_text.h"
#include "port/battlex.h"
#include "port/settings.h"
#include "port/statesync.h"
#include "port/tr.h"
#include <stdio.h>
#include <string.h>

#define F(i) (PORT_PM64_FOOD_MIN + (i))
static const Pm64Food kFood[] = {
    /* the dishes */
    {"Fried Shroom", 0xB6, 0x31A0, GC_ITEM_SHROOM_FRY, 6, 2, 5, PM64_FOOD_EATEN, 1},
    {"Nutty Cake", 0xD6, 0x79A0, GC_ITEM_CHOCO_CAKE, 0, 10, 6, PM64_FOOD_EATEN, 1},
    {"Big Cookie", 0xC0, 0x4820, GC_ITEM_ZESS_COOKIE, 0, 20, 10, PM64_FOOD_EATEN, 1},
    {"Boiled Egg", 0xD8, 0x7E20, GC_ITEM_FRIED_EGG, 8, 8, 10, PM64_FOOD_EATEN, 1},
    {"Super Soda", 0x9B, 0x24540, GC_ITEM_TASTY_TONIC, 0, 5, 3, PM64_FOOD_SODA, 1},
    {"Yoshi Cookie", 0xD9, 0x8060, GC_ITEM_ZESS_COOKIE, 15, 15, 20, PM64_FOOD_EATEN, 1},
    {"Deluxe Feast", 0xBE, 0x43A0, GC_ITEM_ZESS_DELUXE, 40, 40, 60, PM64_FOOD_EATEN, 1},
    {"Frozen Fries", 0xD4, 0x7520, GC_ITEM_SHROOM_FRY, 15, 0, 15, PM64_FOOD_EATEN, 1},
    {"Potato Salad", 0xD5, 0x7760, GC_ITEM_HEALTHY_SALAD, 10, 0, 6, PM64_FOOD_EATEN, 1},
    {"Hot Shroom", 0xB9, 0x3860, GC_ITEM_SHROOM_ROAST, 15, 5, 15, PM64_FOOD_EATEN, 1},
    {"Bland Meal", 0xBD, 0x3F20, GC_ITEM_ZESS_DINNER, 10, 10, 10, PM64_FOOD_EATEN, 1},
    {"Yummy Meal", 0xBB, 0x4160, GC_ITEM_ZESS_SPECIAL, 20, 20, 15, PM64_FOOD_EATEN, 1},
    {"Sweet Shroom", 0xBA, 0x3AA0, GC_ITEM_SHROOM_CAKE, 30, 20, 50, PM64_FOOD_EATEN, 1},
    {"Egg Missile", 0xC8, 0x5A20, GC_ITEM_EGG_BOMB, 6, 0, 10, PM64_FOOD_THROWN, 0},
    {"Special Shake", 0xBF, 0x45E0, GC_ITEM_ZESS_FRAPPE, 0, 20, 10, PM64_FOOD_EATEN, 1},
    {"Healthy Juice", 0xBC, 0x3CE0, GC_ITEM_FRESH_JUICE, 0, 40, 25, PM64_FOOD_EATEN, 1},
    {"Lime Candy", 0xCE, 0x67A0, GC_ITEM_COCO_CANDY, 0, 20, 15, PM64_FOOD_EATEN, 1},
    {"Lemon Candy", 0xD0, 0x6C20, GC_ITEM_HONEY_CANDY, 5, 15, 15, PM64_FOOD_EATEN, 1},
    {"Apple Pie", 0xB1, 0x2660, GC_ITEM_PEACH_TART, 5, 15, 10, PM64_FOOD_EATEN, 1},
    {"Kooky Cookie", 0xD3, 0x72E0, GC_ITEM_ZESS_COOKIE, 0, 15, 12, PM64_FOOD_RANDOM, 1},
    {"Strange Cake", 0xD2, 0x70A0, GC_ITEM_LOVE_PUDDING, 0, 0, 10, PM64_FOOD_RANDOM, 0},
    /* the ingredients (Rowf's) */
    {"Iced Potato", 0xAF, 0x26B80, GC_ITEM_DRIED_SHROOM, 5, 0, 3, PM64_FOOD_EATEN, 1},
    {"Goomnut", 0xA5, 0x25080, GC_ITEM_COCONUT, 0, 3, 2, PM64_FOOD_EATEN, 1},
    {"Melon", 0xAD, 0x26700, GC_ITEM_KEEL_MANGO, 15, 0, 7, PM64_FOOD_EATEN, 1},
    {"Lime", 0x9D, 0x25740, GC_ITEM_KEEL_MANGO, 0, 3, 1, PM64_FOOD_EATEN, 1},
    {"Lemon", 0x9C, 0x25980, GC_ITEM_PEACHY_PEACH, 1, 2, 1, PM64_FOOD_EATEN, 1},
    {"Apple", 0x94, 0x276C0, GC_ITEM_PEACHY_PEACH, 5, 0, 2, PM64_FOOD_EATEN, 1},
    {"Strange Leaf", 0xA9, 0x25E00, GC_ITEM_GOLDEN_LEAF, 0, 5, 2, PM64_FOOD_EATEN, 1},
    {"Stinky Herb", 0xAE, 0x26940, GC_ITEM_HORSETAIL, 0, 5, 1, PM64_FOOD_EATEN, 1},
};
#define FOODS PORT_PM64_FOODS
#define DISHES PORT_PM64_DISHES
typedef char kFoodFits[FOODS <= PORT_PM64_FOOD_COUNT ? 1 : -1];

typedef struct Pm64Recipe {
    short a, b, out; /* b 0: one ingredient */
} Pm64Recipe;

/* Paper Mario's recipes whose pair the game cooks as something else, ahead of the game's: the only ways left to
 * make these four (the game's dish has other recipes: Shroom Fry eight, Shroom Roast thirteen, Shroom Cake
 * four, Egg Bomb two) */
static const Pm64Recipe kFirst[] = {
    {GC_ITEM_MUSHROOM, GC_ITEM_DRIED_SHROOM, F(0)},     /* Fried Shroom */
    {GC_ITEM_SUPER_SHROOM, GC_ITEM_DRIED_SHROOM, F(9)}, /* Hot Shroom */
    {GC_ITEM_LIFE_SHROOM, GC_ITEM_CAKE_MIX, F(12)},     /* Sweet Shroom */
    {GC_ITEM_FIRE_FLOWER, GC_ITEM_MYSTIC_EGG, F(13)},   /* Egg Missile */
};

/* the rest, after the game's own and Paper Cut's (each pair the game has no recipe for) */
static const Pm64Recipe kRecipes[] = {
    {F(24), 0, GC_ITEM_TASTY_TONIC},                  /* Lime */
    {F(25), 0, GC_ITEM_TASTY_TONIC},                  /* Lemon */
    {F(26), 0, F(4)},                              /* Apple: Super Soda */
    {F(22), 0, F(1)},                              /* Goomnut: Nutty Cake */
    {F(27), 0, GC_ITEM_DIZZY_DIAL},                   /* Strange Leaf */
    {F(23), 0, F(14)},                             /* Melon: Special Shake */
    {F(21), 0, F(8)},                              /* Iced Potato: Potato Salad */
    {GC_ITEM_MUSHROOM, F(22), GC_ITEM_VOLT_SHROOM},      /* + Goomnut */
    {GC_ITEM_MUSHROOM, F(27), GC_ITEM_VOLT_SHROOM},      /* + Strange Leaf */
    {GC_ITEM_MUSHROOM, F(21), F(10)},                 /* + Iced Potato: Bland Meal */
    {GC_ITEM_SUPER_SHROOM, F(22), GC_ITEM_LIFE_SHROOM},  /* + Goomnut */
    {GC_ITEM_SUPER_SHROOM, F(27), GC_ITEM_LIFE_SHROOM},  /* + Strange Leaf */
    {GC_ITEM_SUPER_SHROOM, F(21), F(10)},             /* + Iced Potato: Bland Meal */
    {GC_ITEM_ULTRA_SHROOM, F(22), GC_ITEM_LIFE_SHROOM},  /* + Goomnut */
    {GC_ITEM_ULTRA_SHROOM, F(27), GC_ITEM_LIFE_SHROOM},  /* + Strange Leaf */
    {GC_ITEM_ULTRA_SHROOM, F(21), F(11)},             /* + Iced Potato: Yummy Meal */
    {GC_ITEM_LIFE_SHROOM, F(22), GC_ITEM_LIFE_SHROOM},   /* + Goomnut */
    {GC_ITEM_LIFE_SHROOM, F(27), GC_ITEM_LIFE_SHROOM},   /* + Strange Leaf */
    {GC_ITEM_LIFE_SHROOM, F(21), F(10)},              /* + Iced Potato: Bland Meal */
    {GC_ITEM_VOLT_SHROOM, GC_ITEM_FIRE_FLOWER, F(10)},   /* Bland Meal */
    {GC_ITEM_VOLT_SHROOM, F(22), GC_ITEM_LIFE_SHROOM},   /* + Goomnut */
    {GC_ITEM_VOLT_SHROOM, GC_ITEM_TURTLEY_LEAF, GC_ITEM_LIFE_SHROOM},
    {GC_ITEM_VOLT_SHROOM, F(27), GC_ITEM_DIZZY_DIAL},    /* + Strange Leaf */
    {GC_ITEM_VOLT_SHROOM, GC_ITEM_MYSTIC_EGG, F(10)},    /* Bland Meal */
    {GC_ITEM_VOLT_SHROOM, F(21), F(10)},              /* + Iced Potato: Bland Meal */
    {GC_ITEM_FIRE_FLOWER, F(22), F(10)},              /* + Goomnut: Bland Meal */
    {GC_ITEM_FIRE_FLOWER, F(21), F(7)},               /* + Iced Potato: Frozen Fries */
    {GC_ITEM_COCONUT, GC_ITEM_HONEY_SYRUP, GC_ITEM_TASTY_TONIC},
    {GC_ITEM_COCONUT, GC_ITEM_MAPLE_SYRUP, F(4)},        /* Super Soda */
    {GC_ITEM_COCONUT, GC_ITEM_JAMMIN_JELLY, F(14)},      /* Special Shake */
    {GC_ITEM_COCONUT, F(26), F(4)},                   /* + Apple: Super Soda */
    {GC_ITEM_COCONUT, F(23), F(4)},                   /* + Melon: Super Soda */
    {GC_ITEM_COCONUT, F(21), F(10)},                  /* + Iced Potato: Bland Meal */
    {F(24), F(25), F(4)},                          /* Lime + Lemon: Super Soda */
    {F(24), GC_ITEM_HONEY_SYRUP, GC_ITEM_TASTY_TONIC},
    {F(24), GC_ITEM_MAPLE_SYRUP, F(4)},
    {F(24), GC_ITEM_JAMMIN_JELLY, F(14)},
    {F(24), F(26), F(4)},
    {F(24), GC_ITEM_TURTLEY_LEAF, F(4)},
    {F(24), GC_ITEM_CAKE_MIX, F(16)},                 /* Lime Candy */
    {F(24), F(23), F(14)},
    {F(25), GC_ITEM_HONEY_SYRUP, GC_ITEM_TASTY_TONIC},
    {F(25), GC_ITEM_MAPLE_SYRUP, F(4)},
    {F(25), GC_ITEM_JAMMIN_JELLY, F(14)},
    {F(25), F(26), F(4)},
    {F(25), GC_ITEM_TURTLEY_LEAF, F(4)},
    {F(25), GC_ITEM_CAKE_MIX, F(17)},                 /* Lemon Candy */
    {F(25), F(23), F(14)},
    {GC_ITEM_HONEY_SYRUP, F(26), GC_ITEM_TASTY_TONIC},
    {GC_ITEM_HONEY_SYRUP, F(23), F(14)},
    {GC_ITEM_MAPLE_SYRUP, F(26), F(4)},
    {GC_ITEM_MAPLE_SYRUP, F(23), F(14)},
    {GC_ITEM_JAMMIN_JELLY, F(26), F(14)},
    {GC_ITEM_JAMMIN_JELLY, F(23), F(14)},
    {F(26), GC_ITEM_CAKE_MIX, F(18)},                 /* Apple Pie */
    {F(26), F(23), F(14)},
    {F(22), GC_ITEM_TURTLEY_LEAF, F(10)},
    {F(22), GC_ITEM_FRESH_PASTA, F(10)},
    {F(22), F(27), F(10)},
    {F(22), GC_ITEM_CAKE_MIX, F(2)},                  /* Big Cookie */
    {GC_ITEM_TURTLEY_LEAF, GC_ITEM_CAKE_MIX, F(19)},     /* Kooky Cookie */
    {GC_ITEM_TURTLEY_LEAF, F(23), F(14)},
    {GC_ITEM_FRESH_PASTA, F(27), F(10)},
    {GC_ITEM_FRESH_PASTA, F(21), F(10)},
    {F(27), GC_ITEM_CAKE_MIX, F(20)},                 /* Strange Cake */
    {F(27), GC_ITEM_MYSTIC_EGG, F(3)},                /* Boiled Egg */
    {F(27), F(23), F(14)},
    {F(27), F(28), GC_ITEM_DIZZY_DIAL},
    {F(27), F(21), F(11)},                         /* Yummy Meal */
    {GC_ITEM_CAKE_MIX, F(23), F(5)},                  /* Yoshi Cookie */
    {GC_ITEM_CAKE_MIX, F(28), F(19)},                 /* Kooky Cookie */
    {GC_ITEM_CAKE_MIX, F(21), F(10)},
    {GC_ITEM_MYSTIC_EGG, F(28), F(3)},                /* Boiled Egg */
    {GC_ITEM_MYSTIC_EGG, F(21), F(10)},
    /* a dish and something: Tayce T.'s eight */
    {F(14), GC_ITEM_DRIED_SHROOM, F(15)},             /* Special Shake: Healthy Juice */
    {F(14), F(27), F(15)},
    {F(14), F(28), F(15)},
    {F(8), GC_ITEM_SPAGHETTI, F(11)},                 /* Potato Salad: Yummy Meal */
    {F(8), F(0), F(10)},                           /* + Fried Shroom: Bland Meal */
    {F(8), F(9), F(11)},                           /* + Hot Shroom: Yummy Meal */
    {F(8), GC_ITEM_SHROOM_STEAK, F(6)},               /* + Shroom Steak: Deluxe Feast */
    {F(27), GC_ITEM_WHACKA_BUMP, F(6)},               /* Strange Leaf + Whacka Bump: Deluxe Feast */
};

int portPm64FoodActive(void) {
    static int* sOn;
    if (sOn == NULL) {
        sOn = portSettingsDeclare("pm64_recipes", 0, 0, 1);
    }
    return sOn != NULL && *sOn != 0 && portPm64Linked() != PM64_NONE && (!portStateSyncOn() || portPm64PartnersActive());
}

int portPm64FoodCount(void) {
    return FOODS;
}

int portPm64DishCount(void) {
    return DISHES;
}

const Pm64Food* portPm64FoodInfo(int i) {
    return i >= 0 && i < FOODS ? &kFood[i] : NULL;
}

static int foodOf(int id) {
    const int i = id - PORT_PM64_FOOD_MIN;
    return i >= 0 && i < FOODS ? i : -1;
}

int portPm64FoodIs(int id) {
    return foodOf(id) >= 0;
}

const char* portPm64FoodEnglish(int id) {
    const int i = foodOf(id);
    return i >= 0 ? kFood[i].english : "";
}

/* HP and FP: the ROM's, else ours */
static void restores(int i, int* hp, int* fp) {
    Pm64Item it;
    *hp = kFood[i].hp;
    *fp = kFood[i].fp;
    if (portPm64Item(kFood[i].pm64, &it) && it.potencyA >= 0 && it.potencyB >= 0) {
        *hp = it.potencyA;
        *fp = it.potencyB;
    }
}

int portPm64FoodText(int id, char* name, size_t nameSize, char* desc, size_t descSize) {
    const int i = foodOf(id);
    const char* said;
    int whose, hp, fp;
    Pm64Item it;
    name[0] = desc[0] = '\0';
    if (i < 0) {
        return PM64_WORDS_HOST;
    }
    if (!portPm64Item(kFood[i].pm64, &it)) { /* (no ROM, or one linked before its item table was read) */
        it.nameMsg = it.fullDescMsg = 0;
    }
    whose = portPm64ItemWords(kFood[i].english, it.nameMsg, NULL, it.fullDescMsg, name, nameSize, desc, descSize);
    if (desc[0] != '\0') {
        return whose;
    }
    /* ours: what it does here */
    restores(i, &hp, &fp);
    switch (kFood[i].kind) {
    case PM64_FOOD_THROWN:
        snprintf(desc, descSize, "%s", portTrMessage("Throw it to damage an enemy."));
        break;
    case PM64_FOOD_SODA:
        said = portTrMessage("Cures your ailments and restores %d FP.");
        snprintf(desc, descSize, said, fp);
        break;
    case PM64_FOOD_RANDOM:
        if (fp > 0) {
            said = portTrMessage("Restores %d FP. Electrifies you, hides you or puts you to sleep.");
            snprintf(desc, descSize, said, fp);
        } else {
            snprintf(desc, descSize, "%s", portTrMessage("Electrifies you, hides you or puts you to sleep."));
        }
        break;
    default:
        said = hp > 0 && fp > 0 ? portTrMessage("Restores %d HP and %d FP.")
               : hp > 0         ? portTrMessage("Restores %d HP.")
                                : portTrMessage("Restores %d FP.");
        snprintf(desc, descSize, said, hp > 0 ? hp : fp, fp);
        break;
    }
    return whose;
}

int portPm64FoodRestores(int id, int* hp, int* fp) {
    const int i = foodOf(id);
    *hp = *fp = 0;
    if (i < 0) {
        return -1;
    }
    restores(i, hp, fp);
    return kFood[i].kind;
}

/* --- cooking --- */

static int cooked(int a, int b, int out, const char* how) {
    printf("[pm64] cook (%s): 0x%x + 0x%x -> 0x%x %s\n", how, (unsigned)a, (unsigned)b, (unsigned)out,
           portPm64FoodIs(out) ? portPm64FoodEnglish(out) : "(the game's)");
    fflush(stdout);
    portPm64FoodFill();
    return out;
}

static int pairIs(const Pm64Recipe* r, int a, int b) {
    return (r->a == a && r->b == b) || (r->a == b && r->b == a);
}

int portPm64RecipeFirst(int a, int b) {
    size_t i;
    if (!portPm64FoodActive()) {
        return 0;
    }
    for (i = 0; i < sizeof(kFirst) / sizeof(kFirst[0]); i++) {
        if (pairIs(&kFirst[i], a, b)) {
            return cooked(a, b, kFirst[i].out, "first");
        }
    }
    return 0;
}

int portPm64RecipeCook(int a, int b) {
    size_t i;
    if (!portPm64FoodActive()) {
        return 0;
    }
    for (i = 0; i < sizeof(kRecipes) / sizeof(kRecipes[0]); i++) {
        if (kRecipes[i].b != 0 && pairIs(&kRecipes[i], a, b)) {
            return cooked(a, b, kRecipes[i].out, "pair");
        }
    }
    return 0;
}

int portPm64RecipeCook1(int a) {
    size_t i;
    if (!portPm64FoodActive()) {
        return 0;
    }
    for (i = 0; i < sizeof(kRecipes) / sizeof(kRecipes[0]); i++) {
        if (kRecipes[i].b == 0 && kRecipes[i].a == a) {
            return cooked(a, 0, kRecipes[i].out, "alone");
        }
    }
    return 0;
}

int portPm64RecipeAt(int i, int* a, int* b, int* out) {
    const int first = (int)(sizeof(kFirst) / sizeof(kFirst[0]));
    const int all = first + (int)(sizeof(kRecipes) / sizeof(kRecipes[0]));
    const Pm64Recipe* r;
    if (i < 0 || i >= all) {
        return -1;
    }
    r = i < first ? &kFirst[i] : &kRecipes[i - first];
    *a = r->a;
    *b = r->b;
    *out = r->out;
    return i < first;
}

/* the first way to make dish d: its ingredients (b 0 alone); 0 none */
int portPm64RecipeHint(int dish, int* a, int* b) {
    size_t i;
    for (i = 0; i < sizeof(kFirst) / sizeof(kFirst[0]); i++) {
        if (kFirst[i].out == dish) {
            *a = kFirst[i].a;
            *b = kFirst[i].b;
            return 1;
        }
    }
    for (i = 0; i < sizeof(kRecipes) / sizeof(kRecipes[0]); i++) {
        if (kRecipes[i].out == dish) {
            *a = kRecipes[i].a;
            *b = kRecipes[i].b;
            return 1;
        }
    }
    return 0;
}

/* --- the icons (pm64_badges_pc.c draws them) --- */

int portPm64FoodIcon(int iconId, unsigned* offset, int* looks) {
    const int i = iconId - PORT_ICON_PM64_FOOD_BASE;
    if (i < 0 || i >= FOODS) {
        return 0;
    }
    *offset = kFood[i].icon;
    *looks = kFood[i].looks;
    return 1;
}
