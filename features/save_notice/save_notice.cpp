// What becomes of a save. When one is asked for that isn't written, because what is being played isn't the file's own, the
// player is told, in Paper Cut's words (cardWrite in src/manager/cardmgr.c); the Save Block itself goes on as always. So too
// when the disk didn't take it: the block says "Saved!" without looking.
#include <stdio.h>

#include <atomic>

#include "../framework/mode.h"
#include "encore/restart.h"
#include "encore/save_watch.h"
#include "encore/tools.h"
#include "port/playmodes.h"
#include "port/special_places.h"
#include "save/data/pouch.h"
#include "save/manager.h"

extern "C" void portCoopNotice(const char* english);
bool pce_IsGuestFile();  // features/online

namespace {

std::atomic<bool> s_HasFailed{false};

}  // namespace

void pce_SaveIsWritten(int slot, bool isGood, unsigned result) {
    s_HasFailed = !isGood;
    fprintf(stderr, "[save] file %d %s", slot + 1, isGood ? "is on the disk\n" : "could NOT be written");
    if (!isGood) {
        fprintf(stderr, ": %u\n", result);
    }
}

void pce_SaveIsAsked() {
    s_HasFailed = false;
    if (pce_MaySaveFile()) {
        return;
    }
    const bool isMode = pce::features::IsModeOn(), isKept = pce_KeepsFile();
    const int slot = save::g_Manager->m_Pouch->m_Slot;
    fprintf(stderr, "[save] asked for, but not written: mode %d, kept %d, visit %d, guest %d, replay %d, place %d\n", isMode, isKept,
            portSpecialVisiting(), pce_IsGuestFile(), !pce_IsReplayOff(), slot);
    if (portChapterActive() != 0 || pce_IsGuestFile() || !pce_IsReplayOff()) {
        // A chapter that is played again has a bookmark of its own, which the block writes; a guest online plays the host's
        // adventure, and a replay saves as its player did: nothing to say.
        return;
    }
    portCoopNotice(portSpecialVisiting() >= 0 ? "On a visit: nothing is saved."
                                              : "A mode is on: nothing is saved, and the file stays as it was.");
}

void pce_SaveIsDone() {
    if (s_HasFailed.exchange(false)) {
        portCoopNotice("The save couldn't be written. Is there room on the disk? Save again.");
    }
}
