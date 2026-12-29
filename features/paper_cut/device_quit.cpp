// Quitting from the game's menus (port/quit.h): as the window's close does, once a save that is being written is done. What the
// next start reads about this one is written by the host then.
#include <stdio.h>
#include <stdlib.h>

#include <thread>

#include "framework/kit.h"
#include "pce/system.h"
#include "port/quit.h"
#include "port/replay.h"
#include "port/statesync.h"
#include "shared/save_files.h"
#include "shared/shared.h"

namespace {

bool s_IsAsked = false, s_IsGoing = false;

pce::features::EachFrame s_Frame([] {
    if (!s_IsAsked || s_IsGoing || pce::shared::IsSaving()) {
        return;
    }
    s_IsGoing = true;
    if (portStateSyncOn() != 0) {
        portStateSyncLeave();
    }
    pce::RequestExit();
    // The game finishes its save and then sleeps for good, this function with it: only the window's own close button has somebody
    // who ends the program after that.
    std::thread([] {
        while (!pce::WaitForExitRequestHandled(100)) {
        }
        fflush(nullptr);
        _Exit(0);  // (no destructors: the game's threads are still there)
    }).detach();
});

}  // namespace

extern "C" {

int portQuitRequest(const char** why) {
    if (portReplayPlaying() != 0) {
        if (why != nullptr) {
            *why = "Not during a replay.";
        }
        return 0;
    }
    s_IsAsked = true;
    return 1;
}

int portQuitBusy(void) { return s_IsAsked && !s_IsGoing; }

}  // extern "C"
