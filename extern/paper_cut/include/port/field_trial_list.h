#ifndef PORT_FIELD_TRIAL_LIST_H
#define PORT_FIELD_TRIAL_LIST_H

/* The field trials' list and file (core/src/aurora/field_trial_list_aurora.c) for the game's side, which runs them (Paper
 * Cut's port/src/aurora/field_trials_aurora.c, whose targets are in the same order). */
#include "port/field_trials.h"

#ifdef __cplusplus
extern "C" {
#endif

#define PORT_TRIALS 12

typedef struct PortTrialInfo {
    const char* key;
    const char* name;
    const char* brief;
    int partner; /* PartyId */
    const char* start; /* the start room (its safe spawn, as the warp map's) */
    int story;   /* the story at least this far */
    const char* storyWhy;
    unsigned times[3]; /* frames: gold, silver, bronze (PROVISIONAL until timed in real play) */
} PortTrialInfo;
extern const PortTrialInfo gPortTrials[PORT_TRIALS];

/* the best runs' frames (0 none), once portTrialRecords ran; written with the second */
extern unsigned gPortTrialBests[PORT_TRIALS];
void portTrialRecords(void);
void portTrialWriteRecords(void);

/* the game's side, for portFieldTrialClosed: a file is in play; its story reached this moment (the GameCube game's
   number); a scene waits in one of the trial's rooms; the partner (PartyId) is in the party and not away */
int portTrialFileInPlay(void);
int portTrialStoryReached(int story);
int portTrialSceneWaits(int trial);
int portTrialPartnerHere(int partner);

#ifdef __cplusplus
}
#endif

#endif
