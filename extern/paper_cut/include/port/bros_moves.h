#ifndef PORT_BROS_MOVES_H
#define PORT_BROS_MOVES_H

/* The Bros. Attacks' scripts (core/src/common/bros_moves_pc.c), which both games play, and the numbers they share with
 * the beat engine (port/team_beats.h) and its hits. */
#include "evt/evt_cmd.h"
#include "manager/evtmgr_cmd.h"

#ifdef __cplusplus
extern "C" {
#endif

enum { BA_LEAPFROG, BA_CATAPULT, BA_PINWHEEL, BA_EMBER, BA_FAULT, BA_PIGGYBACK, BA_ENCORE, BA_COUNT };
/* the hits (baPower's kind) */
enum {
    HIT_LEAP,      /* a Leapfrog stomp */
    HIT_CATAPULT,  /* the flung brother's drop */
    HIT_PINWHEEL,  /* a Pinwheel spin */
    HIT_EMBER,     /* the fire on every ground enemy */
    HIT_FAULT,     /* the quake */
    HIT_PIGGYBACK, /* the rider's hammer */
    HIT_ENCORE,    /* the Encore's closing stomp */
    HIT_PINWHEEL2, /* a Pinwheel's second spin on the same enemy */
    HIT_PIGJUMP,   /* Piggyback: the rider's hammer at the top of his brother's first jump */
    HIT_PIGTOP,    /* Piggyback: at the top of the second, higher jump (the finisher) */
};
/* what a brother's part needs: nothing, his boots (a stomp) or his hammer */
enum { NEED_NONE, NEED_JUMP, NEED_HAMMER };

#define BEATS_LEAP 5     /* stomps at most (6 ran 7.9 s, r62_ta2c) */
#define BEATS_PINWHEEL 6 /* spins at most (the line's enemies; 8 at 30 frames ran 6.6 s, r62_ta2c) */
#define BEATS_FAULT 4    /* slams before the quake (6 ran 6.5 s, r62_ta2c) */
#define FAULT_LEAP 34    /* Fault Line: the together leap's frames (its press as they land) */
#define PIG_RIDER 150   /* Piggyback: the rider's spot before the hoist, the carrier's, and where he runs in to */
#define PIG_HOIST 118
#define PIG_UNDER 44
#define PIG_JUMP 26     /* the carrier's spring with his brother up there; the second, higher one */
#define PIG_JUMP2 31     /* (34 touched the top of the frame, r62_ta2g2) */
#define FAULT_STRIDE 64  /* Fault Line: how far forward of home the brothers step in */
#define BEATS_ENCORE 4   /* poses at most (6 ran 6 s, r62_ta2b) */

extern EvtWord bros_attack_event[];         /* every Bros. Attack */
extern EvtWord bros_attack_counter_after[]; /* the tidy-up after a counter (baCounter) */
/* (the moves' own scripts) */
extern EvtWord ba_leapfrog[];
extern EvtWord ba_catapult[];
extern EvtWord ba_pinwheel[];
extern EvtWord ba_line_cam[];
extern EvtWord ba_fire_trail[];
extern EvtWord ba_ember[];
extern EvtWord ba_fault[];
extern EvtWord ba_piggyback[];
extern EvtWord ba_encore[];

#ifdef __cplusplus
}
#endif

#endif
