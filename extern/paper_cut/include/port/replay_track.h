#ifndef PORT_REPLAY_TRACK_H
#define PORT_REPLAY_TRACK_H

/* A replay's track from the side of the game that reads the controllers (core/src/common/replay_track_pc.c; replay.h has
 * the rest). Once in every step of the game, while portReplayActive(): portReplayTrackCheck before the step's input is
 * known, then portReplayTrackStep with it. */

#include "port/replay.h"

#ifdef __cplusplus
extern "C" {
#endif

/* every PORT_REPLAY_CHECK_EVERY steps: the game's fingerprint kept (recording) or compared (playback) */
void portReplayTrackCheck(void);
/* a step's controllers, packed: kept (recording: 1), or put in place (playback: 1; past its end 0, pads untouched) */
int portReplayTrackStep(unsigned char pads[PORT_REPLAY_PADS][PORT_REPLAY_PAD_BYTES]);
/* the player wants the playback to stop: portReplayStopAsked() says so to the page's side */
void portReplayAskStop(void);
/* neither recording nor playing any more, for a game that goes on without starting again */
void portReplayTrackEnd(void);

#ifdef __cplusplus
}
#endif

#endif
