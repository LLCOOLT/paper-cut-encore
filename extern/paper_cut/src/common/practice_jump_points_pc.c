/* The points of the Practice tab's "Jump to chapter" (port/practice_jump_points.h). */
#include <stddef.h>
#include "port/practice_jump.h"
#include "port/practice_jump_points.h"

/* the recovery items, by the GameCube game's numbers (its half checks them: practice_jump_pc.c) */
enum { FIRE_FLOWER = 132, MUSHROOM = 148, SUPER_SHROOM, ULTRA_SHROOM, LIFE_SHROOM, HONEY_SYRUP = 154, MAPLE_SYRUP, JAMMIN_JELLY };

#define EARLY {MUSHROOM, MUSHROOM, FIRE_FLOWER}
#define MID {SUPER_SHROOM, SUPER_SHROOM, MAPLE_SYRUP, LIFE_SHROOM}
#define LATE {SUPER_SHROOM, SUPER_SHROOM, MAPLE_SYRUP, LIFE_SHROOM, ULTRA_SHROOM, JAMMIN_JELLY}

static const PortJumpPoint kPoints[PORT_JUMP_COUNT] = {
    /* the story as chapter 1's first row starts it (the Blooper beaten), in the plaza */
    {"End of the Prologue (Rogueport)", 1, "STG1_00", 1, 10, 5, 3, 0, 100, EARLY},
    {"Start of Chapter %d", 1, "STG1_00", 1, 10, 5, 3, 0, 100, EARLY},
    {"Start of Chapter %d", 2, "STG2_00", 3, 15, 15, 6, 0, 150, {SUPER_SHROOM, SUPER_SHROOM, HONEY_SYRUP, FIRE_FLOWER}},
    {"Start of Chapter %d", 3, "STG3_00", 6, 20, 20, 9, 0, 200, MID},
    {"Start of Chapter %d", 4, "STG4_00", 9, 25, 20, 15, 1, 200, MID},
    {"Start of Chapter %d", 5, "STG5_00", 12, 25, 25, 21, 1, 250, MID},
    {"Start of Chapter %d", 6, "STG6_00", 15, 30, 30, 24, 1, 300, MID},
    {"Start of Chapter %d", 7, "STG7_00", 18, 35, 30, 30, 2, 300, LATE},
    {"Start of Chapter %d", 8, "STG8_00", 21, 40, 35, 33, 2, 400, LATE},
    /* the story as "The Return of the Queen" starts it (Grodus and Bowser beaten), in the throne room before it */
    {"Just before the Shadow Queen", 8, "STG8_16", 23, 40, 40, 36, 2, 400, LATE},
    /* "Rogueport" after the credits (the first return's scene over) */
    {"Postgame (after the credits)", 9, "STG9_END", 25, 45, 40, 39, 2, 999, LATE},
};

const PortJumpPoint* portJumpPoint(int point) {
    return point >= 0 && point < PORT_JUMP_COUNT ? &kPoints[point] : NULL;
}

const char* portPracticeJumpName(int point) {
    const PortJumpPoint* p = portJumpPoint(point);
    return p != NULL ? p->name : "";
}

int portPracticeJumpChapter(int point) {
    return point >= PORT_JUMP_CHAPTER1 && point <= PORT_JUMP_CHAPTER8 ? point - PORT_JUMP_CHAPTER1 + 1 : 0;
}
