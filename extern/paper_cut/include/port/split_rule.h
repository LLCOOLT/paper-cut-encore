#ifndef PORT_SPLIT_RULE_H
#define PORT_SPLIT_RULE_H
/* Split screen's rule (Multiplayer > Split screen; docs/PLAYERS.md), with no game in it: when players on one
 * screen are too far apart for one picture, how far the picture is split (eased in and out), which halves the
 * views have and how the second view goes after its players. Paper Cut's camera asks it from
 * port/src/common/coop_camera_pc.c, Paper Cut Encore's from features/coop/split.cpp.
 *
 * One step is a sixtieth of a second. Lengths are the game's own units, whatever they are. */

#ifdef __cplusplus
extern "C" {
#endif

typedef struct {
    float x, v;
} PortSplitSpring;

typedef struct {
    PortSplitSpring s;      /* how far split: 0 .. 1 */
    PortSplitSpring off[3]; /* the second view's target from the first player's place (world) */
    int want;               /* split (hysteresis) */
    int vertical;           /* side by side (else top and bottom), chosen as the split begins */
    int sideB;              /* the second view's half: -1 left or bottom, +1 right or top */
} PortSplitRule;

typedef struct {
    const float* lead;       /* where the first player stands */
    const float (*pts)[3];   /* and the others */
    int count;
    float eye[3], at[3];     /* the camera */
    float pulledBack;        /* it is this much farther away than it would be for the first player alone (1: not) */
    float tanX, tanY;        /* half of the picture's view, across and up: the tangents */
    float share;             /* of the picture's half that a group may fill */
    float head;              /* from a character's feet to its head */
    float unit;              /* one of Paper Cut's own lengths (1 there) */
    int wide;                /* the picture is wide: side by side */
    int follows;             /* the camera follows the first player (no scene, no talk) and others walk */
} PortSplitView;

enum { PORT_SPLIT_NOTHING, PORT_SPLIT_PARTS, PORT_SPLIT_MEETS, PORT_SPLIT_JOINED };

/* a spring that comes to rest without going past `want` */
void portSplitSpring(PortSplitSpring* s, float want, float k);
/* the second view's (or player 2's window's) after the middle of its players: `want` from the first player */
void portSplitFollow(PortSplitSpring off[3], const float want[3]);
/* one step; says when the picture begins to part, when the players have met again, and when it is one again */
int portSplitRuleStep(PortSplitRule* rule, const PortSplitView* view);
/* one picture at once (a battle, another room) */
void portSplitRuleOff(PortSplitRule* rule);

#ifdef __cplusplus
}
#endif

#endif
