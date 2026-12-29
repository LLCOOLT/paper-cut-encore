#ifndef PORT_PM64_MARIO_NOW_H
#define PORT_PM64_MARIO_NOW_H

/* What Mario's Paper Mario 64 look (core/src/common/pm64_player_pc.c) asks of the game about him now. Out of battle the
 * battle's numbers are 0 (hp 1), in it the field's. */

#ifdef __cplusplus
extern "C" {
#endif

typedef struct Pm64MarioNow {
    unsigned clock;  /* 60 a second */
    int fieldCharge; /* the field's Spin Hammer: 0..3 */
    int isOnHook;    /* the field: he hangs from a spring's hook, and isn't folded paper */
    int isGaugeFull; /* the battle: the hammer's action command is held long enough */
    int isAtMenu;    /* he waits for a command */
    int isGuarding;  /* he stands guarded against a hit, not in a move of his */
    int isDizzy;     /* or confused */
    int isFrozen;
    int isBurnt;     /* blackened by a fire's or an explosion's hit */
    float hp;        /* the part he has left, 0..1 */
    float turn, roll; /* how far a move has turned him, degrees: about his up axis, and head over heels */
} Pm64MarioNow;

/* The game's. Never NULL; good until it is asked again. */
const Pm64MarioNow* portPm64MarioNow(void);

#ifdef __cplusplus
}
#endif

#endif /* PORT_PM64_MARIO_NOW_H */
