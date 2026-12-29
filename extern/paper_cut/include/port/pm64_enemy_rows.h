#ifndef PORT_PM64_ENEMY_ROWS_H
#define PORT_PM64_ENEMY_ROWS_H

#include "port/pm64_enemy.h"

#ifdef __cplusplus
extern "C" {
#endif

/* Every battle state of a PM64 enemy and the animation it plays in each, by the NPC sprite archive index; idle,
 * walk and hurt are gPortPm64Enemies' own. Each state's row is the one Paper Mario shows for it. A sprite with no
 * frames lying on its back has UP in the flipped states: deliberately its upright row (one whose host never
 * flips, or flips only once grounded as another enemy: kGrounded). tools/port/pm64_enemy_anims.py check fails on
 * a state with no row (CI), and on a host that flips with only UP there. */
enum {
    ST_IDLE, /* (gPortPm64Enemies) */
    ST_WALK, /* (gPortPm64Enemies) */
    ST_HURT, /* (gPortPm64Enemies) */
    ST_RUN,
    ST_JUMP,
    ST_ATTACK,
    ST_TALK,
    ST_SLEEP,
    ST_STILL, /* Stop, frozen */
    ST_DIZZY, /* dizzy, confused */
    ST_BURNT,
    ST_BURN_HURT, /* a fire or explosion hit, or any hit while burning */
    ST_DEAD,
    ST_FLIP, /* on its back */
    ST_FLIP_HURT,
    ST_FLIP_SLEEP,
    ST_FLIP_STILL,
    ST_FLIP_DIZZY,
    ST_FLIP_STRUGGLE, /* on its back, trying to get up (the turns it lies there) */
    ST_COUNT
};

/* The animation of the sprite of e in the battle state st (core/src/common/pm64_enemy_rows_pc.c) */
int portPm64EnemyRow(const Pm64EnemyInfo* e, int st);

#ifdef __cplusplus
}
#endif

#endif /* PORT_PM64_ENEMY_ROWS_H */
