/* What each of Paper Mario 64's enemies plays in each state of a battle (core/include/port/pm64_enemy_rows.h). Which
 * state one is in, each game says itself (the GameCube game's: port/src/common/pm64_enemy_pc.c). */
#include "port/pm64_enemy_rows.h"

#include <stddef.h>

#define ROW_FIRST ST_RUN
#define ROWS (ST_COUNT - ROW_FIRST)
#define UP (-2) /* (the upright state's row: no frames on its back) */
static const struct {
    short sprite;
    /* run, jump, attack, talk, sleep, still, dizzy, burnt, burn hurt, dead,
       flipped: idle, hurt, sleep, still, dizzy, struggle */
    signed char row[ROWS];
} kRows[] = {
    {37, {3, 4, 4, 1, 8, 0, 7, 10, 9, 6, UP, UP, UP, UP, UP, UP}},             /* Goomba: in the air, Dead */
    {38, {3, 4, 4, 1, 10, 0, 9, 8, 7, 6, UP, UP, UP, UP, UP, UP}},             /* Spiked Goomba: scorched, eyes
                                                                                  shut/Open */
    {39, {4, 1, 5, 1, 11, 0, 12, 14, 13, 6, UP, UP, UP, UP, UP, UP}},          /* Paragoomba: Dive */
    {40, {4, 1, 6, 1, 17, 0, 19, 13, 12, 11, 15, 15, 18, 16, 20, 15}},         /* Koopa Troopa: spinning in the
                                                                                  shell, dizzy, on its back */
    {41, {3, 1, 12, 1, 18, 0, 19, 9, 8, 7, UP, UP, UP, UP, UP, UP}},           /* Paratroopa: diving in the shell */
    {42, {3, 5, 4, 11, 14, 0, 15, 18, 16, 8, UP, UP, UP, UP, UP, UP}},         /* Fuzzy: draining, dizzy */
    {43, {6, 2, 3, 2, 24, 0, 28, 17, 16, 14, UP, UP, UP, UP, UP, UP}},         /* Bob-omb: lit as it attacks */
    {44, {1, 1, 1, 1, 1, 0, 1, 7, 7, 5, UP, UP, UP, UP, UP, UP}},              /* Bullet Bill: no sleep or dizzy */
    {45, {1, 1, 2, 1, 1, 0, 1, 5, 5, 4, UP, UP, UP, UP, UP, UP}},              /* Bill Blaster: Fire, falling down */
    {46, {3, 1, 4, 1, 20, 0, 20, 11, 10, 5, UP, UP, UP, UP, UP, UP}},          /* Monty Mole: dizzy on Sleep, as PM64 */
    {47, {7, 2, 17, 2, 12, 0, 14, 2, 8, 8, 5, 9, 13, 1, 15, 3}},               /* Cleft: Charge, on its back, kicking
                                                                                  over */
    {48, {8, 4, 17, 4, 37, 0, 33, 25, 24, 12, UP, UP, UP, UP, UP, UP}},        /* Pokey (four high): Throw */
    {49, {7, 1, 13, 1, 16, 0, 17, 11, 10, 9, UP, UP, UP, UP, UP, UP}},         /* Bandit: Tackle */
    {50, {4, 1, 5, 1, 9, 0, 10, 11, 11, 7, 2, 25, 27, 26, 28, 28}},            /* Buzzy Beetle: spinning in the
                                                                                  shell, on its back */
    {51, {6, 6, 6, 2, 19, 1, 20, 24, 23, 21, UP, UP, UP, UP, UP, UP}},         /* Swooper: Fly */
    {52, {1, 1, 4, 1, 10, 0, 11, 8, 7, 6, UP, UP, UP, UP, UP, UP}},            /* Stone Chomp: Bite */
    {53, {3, 1, 6, 4, 0, 0, 15, 17, 16, 14, UP, UP, UP, UP, UP, UP}},          /* Piranhas: Bite; asleep Still, as PM64 */
    {58, {3, 9, 5, 1, 18, 0, 19, 14, 13, 12, UP, UP, UP, UP, UP, UP}},         /* Shy Guy: Tackle; asleep slumped, as PM64 */
    {69, {3, 1, 3, 1, 11, 0, 10, 9, 8, 7, UP, UP, UP, UP, UP, UP}},            /* Lava Bubble, Ember: flying fast */
    {71, {3, 1, 7, 1, 12, 0, 11, 10, 9, 8, UP, UP, UP, UP, UP, UP}},           /* Dayzees: singing fast */
    {72, {3, 1, 19, 22, 8, 0, 9, 6, 5, 7, UP, UP, UP, UP, UP, UP}},            /* Lakitu: lifting a spiny, Talk */
    {73, {4, 15, 8, 1, 16, 0, 18, 12, 11, 9, 2, 10, 17, 21, 19, 20}},          /* Spiny: spinning in the shell,
                                                                                  on its back, kicking to get up */
    {76, {8, 3, 10, 3, 27, 0, 30, 23, 22, 19, 5, 21, 29, 2, 32, 21}},          /* Spike Top: spinning in the
                                                                                  shell, on its back */
    {82, {4, 2, 6, 2, 14, 0, 13, 12, 11, 8, UP, UP, UP, UP, UP, UP}},          /* Dry Bones: throwing a bone,
                                                                                  falling down */
    {84, {14, 4, 22, 4, 42, 0, 38, 31, 30, 24, 6, 26, 44, 2, 40, 28}},         /* Bony Beetle: spinning in the
                                                                                  shell, on its back */
    {85, {1, 1, 3, 2, 8, 0, 7, 6, 5, 4, UP, UP, UP, UP, UP, UP}},              /* Magikoopa: casting, Shout */
    {88, {4, 1, 6, 1, 17, 0, 19, 13, 12, 11, 16, 15, 18, 16, 20, 15}},         /* Koopatrol: spinning in the
                                                                                  shell, on its back */
    {89, {7, 2, 12, 10, 17, 0, 18, 16, 15, 14, UP, UP, UP, UP, UP, UP}},       /* Hammer Bro: Throw, Talk */
    {124, {4, 1, 2, 12, 9, 0, 11, 8, 7, 6, UP, UP, UP, UP, UP, UP}},           /* Ruff Puff: Angry, Talk */
};

int portPm64EnemyRow(const Pm64EnemyInfo* e, int st) {
    size_t k;
    int r;
    if (st == ST_WALK) {
        return e->walk;
    }
    if (st == ST_HURT) {
        return e->hurt;
    }
    if (st < ROW_FIRST || st >= ST_COUNT) {
        return e->idle;
    }
    for (k = 0; k < sizeof(kRows) / sizeof(kRows[0]); k++) {
        if (kRows[k].sprite == e->sprite) {
            r = kRows[k].row[st - ROW_FIRST];
            if (r == UP) {
                /* (no frames on its back: as it stands) */
                return portPm64EnemyRow(e, st == ST_FLIP_HURT || st == ST_FLIP_STRUGGLE ? ST_HURT
                                : st == ST_FLIP_SLEEP                          ? ST_SLEEP
                                : st == ST_FLIP_STILL                          ? ST_STILL
                                : st == ST_FLIP_DIZZY                          ? ST_DIZZY
                                                                               : ST_IDLE);
            }
            return r >= 0 ? r : e->idle;
        }
    }
    return e->idle; /* (a sprite with no row: the check fails on it) */
}
