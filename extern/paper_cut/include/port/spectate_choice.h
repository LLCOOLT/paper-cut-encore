#ifndef PORT_SPECTATE_CHOICE_H
#define PORT_SPECTATE_CHOICE_H

/* The watcher's pick (core/src/common/spectate_choice_pc.c), for a game's own half, which moves the camera. */

#include "port/spectate.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef struct PortSpectateChosen {
    /* the player followed (1-4), 0 the free camera */
    int choice;
    /* a pick from another thread (the second screen's presenter): the choice's index, -1 none */
    volatile int request;
    /* the free camera: its target's offset from the game's (x, z), its turn round it and its distance (times) */
    struct {
        float x, z, yaw, zoom;
        float dragX, dragY, wheel; /* the mouse's and touch's, taken at the next game frame */
    } free;
} PortSpectateChosen;
extern PortSpectateChosen gPortSpectate;

/* the players to choose from, by number (the host first), then the free camera (0); how many */
int portSpectateChoices(int out[PORT_SPECTATE_CHOICES]);
/* the free camera back where the game's is */
void portSpectateFreeReset(void);
/* player picked (0 the free camera): kept, and said over the picture */
void portSpectateChoose(int player);

#ifdef __cplusplus
}
#endif

#endif
