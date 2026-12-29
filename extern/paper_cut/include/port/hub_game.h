#ifndef PORT_HUB_GAME_H
#define PORT_HUB_GAME_H
/* What the hub lobbies (core/src/common/hub_pc.c) ask of a game: where its player walks and in what pose, and the
 * other walkers drawn. */
#include "port/hub.h"
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct HubPose {
    uint8_t kind; /* HUB_POSE */
    uint8_t chr;  /* the Play as pick (port/luigi.h; 0 Mario) */
    uint8_t costume;
    uint8_t flags;
    char map[16];
    float x, y, z, dir;
    char model[16];
    char anim[24];
} HubPose;

enum { PORT_HUB_GAME_NONE, PORT_HUB_GAME_ON, PORT_HUB_GAME_WALKING };
/* no file is played, one is, or its player is on the field (no battle) */
int portHubGameState(void);
/* the map's name, NULL none */
const char* portHubGameMap(void);
/* PORT_HUB_PROTOCOL, or another number: walkers of games whose maps and models differ don't meet */
int portHubGameProtocol(void);
/* this player's map, place, character and pose into p (all zero but its kind); 0 none now */
int portHubGamePose(HubPose* p);
/* where this player stands; 0 nowhere */
int portHubGameSelf(float* x, float* y, float* z);
/* walker i (below PORT_HUB_WALKERS) at a place on this map, drawn this frame: 1, or 0 when it can't be. Its pose is another
 * game's word: its map, model and anim end within their bounds, no more is known of them */
int portHubGameDraw(int i, const HubPose* pose, float x, float y, float z);
/* what was made for walker i let go (nothing made: nothing) */
void portHubGameLetGo(int i);

#ifdef __cplusplus
}
#endif

#endif
