#ifndef PORT_DEVICE_CHECK_H
#define PORT_DEVICE_CHECK_H

/* Device check (Graphics > Quality; core/settings/features/device_check.cpp): measures the frames of play, then suggests
 * graphics settings. Below, what it asks of the game. */

#ifdef __cplusplus
extern "C" {
#endif

/* 1: the frames shown now are play to measure (a file loaded, the field or a battle, no menu open); 0: not now;
 * 2: refused (online, a replay) */
int portDeviceCheckPlayable(void);

/* A game with graphics settings of its own says how the check goes there. It has two parts: the player's settings, then
 * the costly ones off. */
typedef struct PortDeviceCheckGame {
    int rate;                /* the game's own frames a second */
    int (*begin)(void);      /* the player's values noted; 1: something costly is on */
    void (*costly)(int off); /* the costly settings off, or the player's values back */
    void (*save)(void);      /* what is set now stays */
    void (*hold)(int on);    /* the game stands still, still drawn, while the card is up */
} PortDeviceCheckGame;
/* NULL, as in Paper Cut: its own settings */
extern const PortDeviceCheckGame* gPortDeviceCheckGame;

#ifdef __cplusplus
}
#endif

#endif
