#ifndef PORT_SS_THING_LIST_H
#define PORT_SS_THING_LIST_H

/* Sticker Star's Things as battle items: what each is and does (core/src/common/ss_thing_list_pc.c). The items, their
 * attacks and who sells them are each game's own (the GameCube game's: port/ss_things.h). The names and texts are Paper
 * Cut's own words, in English, for portTr; the models and the music are in the player's own linked game. */

#ifdef __cplusplus
extern "C" {
#endif

enum {
    PORT_SS_THING_FAN,
    PORT_SS_THING_SCISSORS,
    PORT_SS_THING_TRUMPET,
    PORT_SS_THING_LIGHTBULB,
    PORT_SS_THING_BOWLING_BALL,
    PORT_SS_THING_SPONGE,
    PORT_SS_THING_BASEBALL_BAT,
    PORT_SS_THING_LIGHTER,
    PORT_SS_THING_SHAVED_ICE,
    PORT_SS_THING_BATTERY,
    PORT_SS_THING_POCKET_WATCH,
    PORT_SS_THINGS
};

/* the story of the GameCube game (port/haven_rivals.h) after each chapter's boss */
enum {
    PORT_SS_THING_CHAPTER_1 = 56,
    PORT_SS_THING_CHAPTER_2 = 112,
    PORT_SS_THING_CHAPTER_3 = 165,
    PORT_SS_THING_CHAPTER_4 = 211,
    PORT_SS_THING_CHAPTER_5 = 260,
    PORT_SS_THING_CHAPTER_6 = 332,
    PORT_SS_THING_CHAPTER_7 = 373,
};

/* how it moves on the stage */
enum {
    PORT_SS_THING_MOVE_FRONT, /* hovers before the user, facing the foes */
    PORT_SS_THING_MOVE_OVER,  /* high over the foes' side */
    PORT_SS_THING_MOVE_SWEEP, /* across the foes at their middle height */
    PORT_SS_THING_MOVE_ROLL,  /* along the ground from the user to past the last foe, turning */
    PORT_SS_THING_MOVE_SWING, /* beside the foe picked */
    PORT_SS_THING_MOVE_SELF,  /* over the user */
};

enum { PORT_SS_THING_FIRE = 1, PORT_SS_THING_ICE, PORT_SS_THING_ELECTRIC };
enum {
    PORT_SS_THING_PIERCES = 1,   /* through Defense */
    PORT_SS_THING_GROUNDS = 2,   /* knocks fliers down */
    PORT_SS_THING_FLIPS = 4,     /* shells and what a bomb turns over */
    PORT_SS_THING_ON_GROUND = 8, /* only foes on the ground */
    PORT_SS_THING_ONE_FOE = 16,  /* the one picked, else all of them */
    PORT_SS_THING_HEALS = 32,    /* Mario and his partner instead of the foes */
};

typedef struct PortSsThing {
    const char* english;
    const char* description;
    const char* model;  /* its Graphics file in the linked game */
    const char* anims;  /* its animation: the first of these its model has ('|' between), else its first */
    const char* cue;    /* its music cue in the linked game (a sound/stream/ name), or NULL */
    const char* sfx;    /* TTYD's sound as it lands */
    int looks;          /* the item of the GameCube game whose icon it shows */
    int story;          /* sold from this story point */
    int price;
    int move;
    float size;  /* its largest side drawn, in battle units */
    int hitAt;   /* frames out before the attack lands */
    /* its attack: the damage (0: it only does what follows), of which kind, and PORT_SS_THING_PIERCES and so on */
    int damage;
    int element;
    int flags;
    int gale;                                          /* the chance in percent that it blows a foe away */
    struct { int chance, turns; } dizzy, burn, freeze, stop;
    struct { int strength, turns; } defense;           /* of who it heals */
    int hp, fp;                                        /* that it heals */
} PortSsThing;
extern const PortSsThing gPortSsThings[PORT_SS_THINGS];

#ifdef __cplusplus
}
#endif

#endif /* PORT_SS_THING_LIST_H */
