#ifndef PORT_TOUCH_GAME_H
#define PORT_TOUCH_GAME_H

/* What the on-screen touch controls (core/settings/touch_overlay.cpp) ask of the game they are drawn over. The
 * controls, their layout editor, their fingers and their rows are the shared file's; each game's half (Paper Cut's:
 * port/touch/touch_overlay_game.cpp) says which buttons there are and what they give, where the window and the
 * picture are, and who else wants a finger. C++ only. */
#include "port/layout.h"

union SDL_Event;
struct ImDrawList;

namespace porttouch {

/* The numbers are touch_layout.txt's: new controls go at the end. Not every game has each of them (kButtons). */
enum Control {
  kNone = -1,
  kStick,
  kA,
  kB,
  kX,
  kY,
  kZ, /* under R: the GameCube's Z, a Switch game's ZR */
  kL,
  kR,
  kStart,  /* START, a Switch game's plus */
  kFast,   /* fast-forward: not a controller button */
  kSwap,   /* partner quick-swap and the partner wheel (port/gameplus.h) */
  kMenu,   /* the settings page (settings_ui.cpp): not a controller button */
  kCStick, /* the C-stick, a Switch game's right stick */
  kDpad,   /* the D-pad */
  kPhoto,  /* photo mode on and off (features/photo_mode.cpp) */
  kEdit,   /* the layout editor open (and, while it is, Done): not a controller button */
  kSpin,   /* Paper Mario 64's Spin Dash, as its binding: not a controller button */
  kSprint, /* Sprint (walk_boost, gameplus.h): a tap runs, a tap again walks; not a controller button */
  kAuto,   /* automatic action commands on and off (gameplus.h portAcAutoToggle, GitHub #89), lit while on; not a
            * controller button, and there only with its setting on (touch_ac_auto_button, on by default) */
  kZL,     /* under L */
  kMinus,  /* beside plus */
  kStickPress,  /* the left stick pressed in */
  kCStickPress, /* the right stick pressed in */
  kControlCount,
};

struct Button {
  bool exists;       /* the game has this control */
  const char* label; /* what is written on it, or null (a drawn picture, a stick) */
  unsigned pad;      /* what holding it gives: PAD_* where the pad has that button, else a bit of the game's own */
  const char* name;  /* what the layout editor calls it; null: the shared name */
};
extern const Button kButtons[kControlCount];

struct Facts {
  /* A B X Y as four round buttons, A right, B bottom, X top, Y left, moved as one; else the GameCube's: A, B by
   * itself, X and Y round A */
  bool diamond;
  /* the full settings page and a question over the game take the screen: the controls but B go under them. Else
   * nothing hides them, and a finger on a control is the control's whatever is behind it */
  bool pageHides;
  const char* coloursHelp; /* the help of the rows "GameCube colours" and "Layout button" */
  const char* layoutHelp;
};
extern const Facts kFacts;

/* What the fingers hold: buttons as kButtons and the D-pad's PAD_BUTTON_* have them, the sticks -1..1, y down */
struct Held {
  unsigned buttons;
  float stickX, stickY, cX, cY;
};
void send(unsigned port, const Held& held);
void sendNothing(unsigned port); /* the controls are away: the port is its controller's */

/* The window in points, which the fingers' places are fractions of; false: there is none */
bool windowSize(int* w, int* h);
/* The picture and the controls' area in it, in the same points; false: not known yet */
bool layout(PortLayout* out);
float pointsPerMm();
float unit();           /* the size unit in points (port/layout.h's portLayoutTouchUnit) */
float textPx(float px); /* Paper Cut's own text size (port/text_scale.h) in those points */
/* A place of the window as Paper Cut's pages and windows over the game have it */
void pagePoint(float* x, float* y);
/* A game's own first places for a kind of screen, before the player moves anything: the middles and the radius in
 * window points, for the size unit u; a control left at r 0 has the shared place. wide and high, for the pills (L, R
 * and those under them): half their size in radii, 0 the shared one. false: all have the shared places */
struct Spot {
  float x, y, r, wide, high;
};
bool ownSpots(const PortLayout& area, float u, Spot spots[kControlCount]);
/* A control that is hidden until the layout editor shows it (portrait 0 or 1) */
bool hiddenAtFirst(int portrait, int control);
/* The first time's note, that the controls can be moved, may be over the picture now; else it waits, or goes for good */
bool moveHintFits();

/* What the controls are drawn into, in window points; under: beneath a question that is up */
ImDrawList* drawList(bool under);

/* A page has the fingers that are on no control: it is told of each, kind 0 down, 1 moved, 2 up, 3 gone (no tap),
 * at 0-1 across the picture */
bool pageUp();
void pagePointer(int kind, float nx, float ny);
/* the finger that went down on a menu is up again (portMenuTap, then portMenuDrag, told of it) */
void menuFingerUp(bool cancelled);

/* The player has used a key or a controller since the last call, in a game whose events don't come through
 * portTouchEvent */
bool otherInputUsed();
/* The controls stay away until the screen is first touched */
bool startsHidden();
/* The system no longer has this finger down though nobody said that it went up */
bool fingerLost(unsigned long long touch, unsigned long long finger);
/* The game stands still under the layout editor, and gets no input */
void holdUnderEditor(bool on);
/* A partner to swap to, or a wheel of them to open */
bool swapOffered();

/* tests: a finger's event as the system would send it; the game's picture kept under a name */
void postEvent(union SDL_Event* event);
void shot(const char* name);

} // namespace porttouch

extern "C" {
/* The Spin Dash button (a game without it: 0 and nothing) */
int portSpinDashOn(void);
void portSpinDashTouchHeld(int port);
}

#endif
