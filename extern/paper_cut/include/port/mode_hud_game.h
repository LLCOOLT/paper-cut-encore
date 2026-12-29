#ifndef PORT_MODE_HUD_GAME_H
#define PORT_MODE_HUD_GAME_H

/* The modes' boxes (port/mode_hud.h, core/src/aurora/mode_hud_core_aurora.c) and the game they are drawn in: what they
 * ask of it, and the two calls it makes, one each game frame and one in its own 2D drawing. Paper Cut's side:
 * port/src/aurora/mode_hud_aurora.c. */

#ifdef __cplusplus
extern "C" {
#endif

/* The game as this frame finds it */
typedef struct PortModeHudState {
    int noGame;        /* nothing to draw over yet */
    int field;         /* a room */
    int battle;        /* a battle's own part of the game */
    int fight;         /* and its people are there: the ones below about a battle can be known */
    int changing;      /* a change of either is on its way */
    int faded;         /* no fade is running */
    int titleCard;     /* the room is a chapter's title card */
    int ending;        /* the battle's end: its Star Points */
    int ruleUp;        /* a condition's banner stands across the top before the first turn */
    int commandUp;     /* the battle's command menu is up */
    int holdingBlack;  /* a mode holds the picture black */
    int menuUp;        /* the Start menu */
    int speechUp;      /* a speech bubble or a sign */
    int lowWindowUp;   /* a window of the game's own stands in the bottom's boxes' place (they wait) */
    float barOpen;     /* the open status bar's rows' bottom, a share of the picture's height (0: it isn't open) */
    float barNow;      /* where they are now, in its slide */
} PortModeHudState;
void portModeHudGameState(PortModeHudState* out);

/* a run's card may come up now: a room, no change, no fade, no black */
int portModeHudGameCalm(void);
/* the game frames so far (they stand still with the game) */
unsigned portModeHudGameFrames(void);
/* the font's letters are there to be measured; a line's width at the font's own size (the game's encoding) */
int portModeHudGameLetters(void);
float portModeHudGameTextWidth(const char* gameText);

/* What else stands in the picture as the boxes are drawn (2D units: x from the middle, y up) */
typedef struct PortModeHudRoom {
    float right;        /* the frame's right edge */
    float cardsBottom;  /* a battle's BINGO cards' bottom, units under the top; 0 none */
    int hints;          /* the D-pad's menu hints are up low on the left */
    float hintsRight, hintsTop;
    int plate;          /* a battle's audience count is up low on the left */
    float plateAt[4];   /* its x0, y0, x1, y1 */
} PortModeHudRoom;
void portModeHudGameRoom(PortModeHudRoom* out);

/* once each game frame; 1: there are boxes to draw in this one (portModeHudDraw) */
int portModeHudFrame(void);
void portModeHudDraw(void);

#ifdef __cplusplus
}
#endif

#endif
