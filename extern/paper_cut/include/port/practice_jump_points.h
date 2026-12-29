#ifndef PORT_PRACTICE_JUMP_POINTS_H
#define PORT_PRACTICE_JUMP_POINTS_H
/* The points of "Jump to chapter" (practice_jump.h), the same in both games: the step of the story, and Mario as the
 * late-game test saves have him there. Where each game keeps the story up to a point, and its rooms, are its own. */
#ifdef __cplusplus
extern "C" {
#endif

typedef struct PortJumpPoint {
    const char* name;   /* English, "%d" the chapter */
    int stage;          /* the stage of the story's table and the event's name there */
    const char* event;
    short level, hp, fp, bp;
    short rank;         /* the partners': 0 Normal, 1 Super, 2 Ultra */
    short coins;
    short items[6];     /* the GameCube game's numbers, 0 none */
} PortJumpPoint;

/* PORT_JUMP_*, NULL past the end */
const PortJumpPoint* portJumpPoint(int point);

#ifdef __cplusplus
}
#endif
#endif
