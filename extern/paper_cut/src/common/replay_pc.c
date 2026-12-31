/* Replays, the pad read's side of the GameCube game (port/include/port/replay.h); the track itself is
 * replay_track_pc.c's.
 *
 * Recording: each pad read's input (after the keyboard, the view's controls: what the game gets). Playback: the
 * controllers' input replaced by the recording's, frame by frame. B on controller 1 asks to stop. Past the end nothing
 * is pressed. */
#include "port/online.h"
#include "port/replay.h"
#include "port/replay_track.h"
#include "port/menu_buttons.h"
#include <dolphin/pad.h>
#include <string.h>

static u16 sLastButtons;
static unsigned char* sChapters; /* each file loaded: the chapter played again it went on in, 0 none */
static size_t sChapterCount, sChapterCap, sChapterAt;
static int sPadIn[PORT_REPLAY_PADS]; /* the last read's controllers connected, as the replay has them */

int portReplayPadConnected(int port) {
    return port >= 0 && port < PORT_REPLAY_PADS && sPadIn[port];
}

static void noController(PADStatus* pads) {
    int i;
    for (i = PORT_REPLAY_PADS; i < PAD_MAX_CONTROLLERS; i++) {
        memset(&pads[i], 0, sizeof(pads[i]));
        pads[i].err = PAD_ERR_NO_CONTROLLER;
    }
}

void portReplayApplyPad(PADStatus* pads) {
    unsigned char packed[PORT_REPLAY_PADS][PORT_REPLAY_PAD_BYTES];
    int i;
    if (!portReplayActive()) {
        return;
    }
    if (portReplayFrame() == 0) {
        sLastButtons = 0;
    }
    portReplayTrackCheck();
    if (portReplayRecording()) {
        noController(pads);
        for (i = 0; i < PORT_REPLAY_PADS; i++) {
            portOnlinePackPad(&pads[i], packed[i]);
            sPadIn[i] = pads[i].err != PAD_ERR_NO_CONTROLLER;
        }
        portReplayTrackStep(packed);
        return;
    }
    /* playback: back (newly pressed: the controller's own, port/include/port/menu_buttons.h) on the
     * player's own controller 1 asks to stop */
    if ((portMenuButtonsAsOwn(0, pads[0].button) & PAD_BUTTON_B) && !(portMenuButtonsAsOwn(0, sLastButtons) & PAD_BUTTON_B) &&
        pads[0].err == PAD_ERR_NONE) {
        portReplayAskStop();
    }
    sLastButtons = pads[0].err == PAD_ERR_NONE ? pads[0].button : 0;
    if (!portReplayTrackStep(packed)) {
        for (i = 0; i < PORT_REPLAY_PADS; i++) {
            memset(&pads[i], 0, sizeof(pads[i]));
            pads[i].err = i < PORT_REPLAY_PADS_OLD ? PAD_ERR_NONE : PAD_ERR_NO_CONTROLLER; /* (as before four players) */
        }
    } else {
        for (i = 0; i < PORT_REPLAY_PADS; i++) {
            portOnlineUnpackPad(packed[i], &pads[i]);
            sPadIn[i] = pads[i].err != PAD_ERR_NO_CONTROLLER;
        }
    }
    noController(pads);
}
