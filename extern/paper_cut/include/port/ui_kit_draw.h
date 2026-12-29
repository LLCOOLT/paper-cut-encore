/* What Paper Cut's UI kit (port/ui_kit.h) asks of the game it runs in: the picture's size, what the game shows
 * meanwhile, and the drawing itself. The kit's shared part (src/common/ui_kit_shared_pc.c) calls these; each game
 * answers them once. Units are the kit's: x from the middle of the picture, y up, +-240 high, and a line of text is 24
 * units at scale 1. */
#ifndef PORT_UI_KIT_DRAW_H
#define PORT_UI_KIT_DRAW_H

#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

/* --- the shared part's side, called by the game --- */

/* draws what portUiKitFrame left up; after portKitQueue(1, ..) asked for it, once per picture */
void portUiKitDraw(void);
/* a held picture (the game stands still): makes what the held posters post, 0 when that
   is nothing; then draws it */
int portUiKitHeldPost(void);
void portUiKitHeldDraw(void);

/* --- the game's side --- */

/* the screen, in points (a window's pixels on a computer): the picture's place on it, how much of each side the
   screen's shape takes, as a share of the picture (left, top, right, bottom), and points in a millimetre (0: not known) */
#define PORT_KIT_SCREEN_PICTURE 1
#define PORT_KIT_SCREEN_INSETS 2
#define PORT_KIT_SCREEN_POINTS 4
typedef struct PortKitScreen {
    int want; /* set by the kit: the PORT_KIT_SCREEN_ parts it reads. It asks many times a frame, so a game may leave out
                 the others where they cost something */
    float picX, picY, picW, picH;
    float insets[4];
    float pointsPerMm;
} PortKitScreen;
int portKitScreen(PortKitScreen* out); /* 0: nothing to measure yet */
int portKitScreenless(void);           /* drawn without a screen: Large text counts all the same */
float portKitWideScale(void);          /* the picture's width over that of a 4:3 one */
/* the touch controls' discs in points (x, y, radius), 0 when none are shown */
int portKitTouchDiscs(float* xyr, int max);

int portKitRunning(void);            /* text can be measured and drawn */
unsigned portKitFrameCount(void);    /* counts the game's frames */
unsigned portKitDrawnCount(void);    /* counts those that were shown */
int portKitInBattle(void);
int portKitStartMenuUp(void);        /* the game's pause menu */
int portKitSettingsUp(void);         /* the settings page */
int portKitLanguage(void);           /* portTrLanguage */

/* how far down the game's status rows and, between x0 and x1, the modes' boxes at the picture's top reach, as a share
   of its height; 0 for none. The whole width, and what lies off the picture: -PORT_KIT_WHOLE to PORT_KIT_WHOLE */
#define PORT_KIT_WHOLE 10000.0f
float portKitHudBottom(float x0, float x1);
float portKitLowBoxesTop(void);      /* the top of the modes' boxes at the foot, -1000 for none */
/* the black bars of a scene, how far each comes in; 0 for none */
int portKitBars(float* top, float* bottom);
/* where one of the game's own boxes is (x0, y0 the lower side, x1, y1 the upper side); 0 when it isn't up */
#define PORT_KIT_BOX_TELOP 0
#define PORT_KIT_BOX_AC_HELP 1
#define PORT_KIT_BOX_AUDIENCE 2
#define PORT_KIT_BOX_MENU_HINTS 3
#define PORT_KIT_BOX_RING 4
#define PORT_KIT_BOX_SWAP 5
int portKitGameBox(int which, float out[4]);

/* one letter of the game's text: how many bytes it has, whether it is as wide as two columns, and whether no line may
   start with it. portKitSpace: the bytes of the space at p, 0 when there is none */
size_t portKitLetter(const char* p, int* wide, int* noLineStart);
int portKitSpace(const char* p);
/* a line of text, its top left at (x, y); edge: white with a dark outline */
void portKitTextLine(float x, float y, float scaleX, float scaleY, unsigned rgba, int edge, const char* line);
/* a line of width w was put into `room` (the tests keep an eye on it) */
void portKitLineFit(const char* line, float w, float room);

/* the drawing. A window, its top left at (x, y): `scale` and `turn` (degrees) of its opening about its middle, `curve`
   the size of its corners. An icon with its middle at (x, y). A small model of a partner standing on (x, footY),
   looking left (face -1) or right. The soft light behind something, `size` across, its colour's alpha times `alpha` */
void portKitWindow(float x, float y, float w, float h, unsigned rgba, float scale, float turn, float curve);
void portKitIcon(float x, float y, int icon, float scale, unsigned char alpha);
void portKitModel(int who, float x, float footY, float scale, float alpha, int face);
void portKitGlow(float cx, float cy, float size, unsigned rgba, float alpha);

void portKitFull(const char* what, int max); /* a list of the kit is full: say so */
/* the frame's posts are settled: draw them or not, and over the game's own displays or under them */
void portKitQueue(int something, int overHud);

#ifdef __cplusplus
}
#endif

#endif
