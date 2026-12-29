#ifndef PORT_PM64_NPC_SPOTS_H
#define PORT_PM64_NPC_SPOTS_H

/* Where Paper Mario 64's partners wait about the world, and what each says (the setting "pm64_npcs"). The places are in
 * the GameCube game's rooms and measure; each game stands them there itself. */

#ifdef __cplusplus
extern "C" {
#endif

/* (the GameCube game's steps of the story: port/src/aurora/pm64_npcs_aurora.c compares them) */
enum {
    PM64_SPOT_STORY_STG1_END_TO_STAGE_2 = 70,
    PM64_SPOT_STORY_STG2_END_TO_GLITZVILLE = 126,
    PM64_SPOT_STORY_STG3_END_TO_STAGE_4 = 177,
    PM64_SPOT_STORY_STG4_16_LEAVING_TWILIGHT_TOWN = 219,
    PM64_SPOT_STORY_STG4_31_FRANKLYS_HOUSE = 222,
    PM64_SPOT_STORY_STG5_END_THE_TRAIN_LEAVES = 281,
    PM64_SPOT_STORY_STG7_50_A_WAITING_PROF_FRANKLY = 378,
};

/* Where each stands: the room, x y z (y: the floor is looked up from 60 over it), the story value from which (GSW
 * 0), and the place in words (the log). Each faces the room's middle (90 on its west side, 270 on its east). */
typedef struct Pm64NpcSpot {
    const char* map;
    short x, y, z;
    short story;
    const char* where;
} Pm64NpcSpot;

/* partner p's (1..8, port/pm64.h's order); swarm: the hall of the Creepy Steeple is full of Boos still (Bow waits before
 * its gate then) */
const Pm64NpcSpot* portPm64NpcSpot(int p, int swarm);
/* what he says first, in English, for portTr */
const char* portPm64NpcHello(int p);

#ifdef __cplusplus
}
#endif

#endif /* PORT_PM64_NPC_SPOTS_H */
