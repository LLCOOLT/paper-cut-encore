#ifndef PORT_BATTLE_MAKER_GAME_H
#define PORT_BATTLE_MAKER_GAME_H

/* The battle maker's catalog, the game's side of it (Paper Cut's port/src/aurora/battle_maker_aurora.c, another game's
 * own): the ordinary battles of each place, whose stages and enemies a made battle may use. */
#include "port/battle_maker.h"

#ifdef __cplusplus
extern "C" {
#endif

#define PORT_MADE_AREAS 16

typedef struct PortMadeStage {
    short entry; /* the area's battle table entry */
    short count;
    short kinds[PORT_MADE_FOES]; /* its first group's foes */
} PortMadeStage;

typedef struct PortMadeArea {
    const char* code; /* "tik" */
    const PortMadeStage* stages;
    int stageCount;
    const short* kinds;
    int kindCount;
} PortMadeArea;

/* area: 0 to PORT_MADE_AREAS - 1, never NULL (a place without battles: no stages, no kinds) */
const PortMadeArea* portMadeCatalog(int area);

/* why the game's side can't play this one (English): what a made battle may have that its battles can't do yet; NULL when
   it can (Paper Cut's own can play them all) */
const char* portMadeGameRefusal(const PortMadeBattle* b);

/* the battle being played, kept from its start (gPortMadePlayingOn: there is one) */
extern PortMadeBattle gPortMadePlaying;
extern int gPortMadePlayingOn;

#ifdef __cplusplus
}
#endif

#endif
