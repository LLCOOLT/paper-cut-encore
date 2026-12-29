// The four files and the places kept beside them are read once the title is left. One that another program has open for itself
// (a backup, a cloud folder) can't be read at that moment: taken for none, its file looked empty, or began at the older save,
// and the next save went over it. So the game waits at the title until it is free, and says so.

#include <stdio.h>

#include <chrono>
#include <filesystem>
#include <string>

#include "framework/package.h"
#include "port/tr.h"
#include "shared/save_files.h"
#include "shared/shared.h"

bool pce_IsHeldByAnother(const std::filesystem::path& file);  // host/src/held_file.cpp

namespace {

namespace shared = pce::shared;
typedef std::chrono::steady_clock Clock;

const std::chrono::milliseconds STEP(250);  // between two looks
const int FILES = 4;

bool AreHeld() {
    for (int slot = 0; slot < FILES; slot++) {
        if (pce_IsHeldByAnother(shared::GetSaveFile(slot))) {
            return true;
        }
        for (const char* kind : {".mark", ".json"}) {
            if (pce_IsHeldByAnother(shared::GetSaveFolder() / ("resume_" + std::to_string(slot) + kind))) {
                return true;
            }
        }
    }
    return false;
}

}  // namespace

/** Asked in each frame before the files are read (scene/scenes/c_load.cpp): whether to wait. */
bool pce_AreSavesHeld() {
    static bool s_IsHeld = false;
    static int s_Looks = 0;
    static Clock::time_point s_Last;
    if (s_IsHeld && Clock::now() - s_Last < STEP) {
        return true;
    }
    s_Last = Clock::now();
    s_IsHeld = AreHeld();
    s_Looks = s_IsHeld ? s_Looks + 1 : 0;
    if (s_Looks == 2) {  // (a moment is nothing to tell)
        fprintf(stderr, "[saves] another program holds one: waiting\n");
        shared::ShowNotice(pce::features::ToWide(portTr("This save is in use by another program. It loads once it is free.")));
    }
    return s_IsHeld;
}
