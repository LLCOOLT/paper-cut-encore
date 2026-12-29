#ifndef PORT_BATTLE_BADGES_GAME_H
#define PORT_BATTLE_BADGES_GAME_H

/* Badges in battle (port/battle_aids.h): the list of Tactics' Badges, with its window and what its buttons do, is shared
 * (core/src/aurora/battle_badges_core_aurora.c). This is what it asks of the game it runs in. Paper Cut's side:
 * port/src/common/battle_badges_pc.c. */

#ifdef __cplusplus
extern "C" {
#endif

#define PORT_BADGES_PLACES 200 /* the places Mario has for badges */

/* A place of Mario's badges. The texts are the game's own, good until the next call */
typedef struct PortBattleBadge {
    const char* name;
    int icon;
    int bp;    /* what it costs */
    int worn;
    int order; /* its place in the Start menu's order */
} PortBattleBadge;
int portBadgesGameAt(int place, PortBattleBadge* out); /* 0: none there */
/* what the badge there does, as the Start menu says it; NULL: nothing is known */
const char* portBadgesGameAbout(int place);
int portBadgesGameBp(int* most); /* the BP left (and the most) */
/* put on or taken off, and Mario's numbers made again; 0: it can't be */
int portBadgesGameWear(int place, int on);
/* a change made: the battle's Mario and partner get their counts again from the badges worn */
void portBadgesGameApply(void);

/* "Change them" is offered now (Mario's own turn, the setting) */
int portBadgesGameMayChange(void);
/* the battle and Tactics are still there under the list */
int portBadgesGameMenuUp(void);

/* The buttons, this frame. dir: 0 up, 1 down, 2 left, 3 right; repeat: a held one counts again and again */
int portBadgesGameDir(int dir, int repeat);
int portBadgesGameA(void);
int portBadgesGameB(void);
/* The pointer, as portMenuPoint and portMenuPickRow (port/menu_tap.h) say it */
int portBadgesGamePoint(float* gx, float* gy);
int portBadgesGamePickRow(int n, const float* rowY, float x0, float x1, float y0, float y1, int cur, int* confirm);

/* The drawing the kit hasn't: an icon standing on (x, y), 32 units high at scale 1; the page arrow (0 up, 1 down) */
void portBadgesGameIcon(float x, float y, int icon, float scale, unsigned char alpha);
void portBadgesGameArrow(float x, float y, int down, float scale, unsigned char alpha);
/* the hand at a row whose middle is y */
void portBadgesGameCursor(float x, float y);
/* the game's frames, for what blinks */
unsigned portBadgesGameFrames(void);

/* The shared part: the window drawn, in the game's 2D drawing; and once each frame, before it: 1 when there is one to
 * draw, its row read aloud when it is another */
void portBattleBadgesDraw(void);
int portBattleBadgesStep(void);

#ifdef __cplusplus
}
#endif

#endif
