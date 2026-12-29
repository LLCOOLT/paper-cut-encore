#ifndef PORT_PM64_ENEMY_LIST_H
#define PORT_PM64_ENEMY_LIST_H

/* The table of the Paper Mario 64 enemies and the list of those met (core/src/common/pm64_enemy_list_pc.c), for the
 * one that draws and fights them (Paper Cut's port/src/common/pm64_enemy_pc.c). */
#include "port/pm64_enemy.h"

#ifdef __cplusplus
extern "C" {
#endif

#define PORT_PM64_ENEMIES 43 /* portPm64EnemyCount */
extern const Pm64EnemyInfo gPortPm64Enemies[PORT_PM64_ENEMIES];
/* one met in a fight: k an enemy's place in the table, then the newcomers' */
void portPm64EnemyMark(int k);

#ifdef __cplusplus
}
#endif

#endif
