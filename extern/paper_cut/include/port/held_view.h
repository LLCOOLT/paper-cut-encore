#ifndef PORT_HELD_VIEW_H
#define PORT_HELD_VIEW_H

/* A list read over the held game (the Message log, the Battle log): the
 * controller is the list's while the game waits
 * (port/settings/features/held_view.cpp). */

#ifdef __cplusplus
extern "C" {
#endif

/* a list opens: how the game waits under it */
enum {
    PORT_HELD_VIEW_NOT,    /* it can't: online the other players' game goes on */
    PORT_HELD_VIEW_FROZEN, /* on its last picture (portFrameAdvanceHold: a held poster draws the list) */
    PORT_HELD_VIEW_STILL   /* its frames go on, with everything in it standing still (a poster draws the list) */
};
int portHeldViewStart(void);
/* the list closed: the game goes on, or stays held as it was before */
void portHeldViewEnd(void);

/* the first player's stick or D-pad, up and down as it is now: -1 (up) .. 1 (down), 0 at rest */
float portHeldViewStick(void);

#ifdef __cplusplus
}
#endif

#endif
