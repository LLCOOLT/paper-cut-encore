// Saves to the file being played after a room was entered.
#include <stdio.h>

#include <chrono>
#include <string>

#include "../framework/mode.h"
#include "../framework/settings.h"
#include "../shared/shared.h"
#include "encore/borrowed_file.h"
#include "encore/restart.h"
#include "nn/time/time_Api.h"
#include "pouch/pouch.h"
#include "save/data/pouch.h"
#include "save/manager.h"
#include "../quick_resume/place.h"
#include "../tool_kit/tools.h"

// Paper Cut's row in its settings, and the "Saved" mark it draws (features/paper_cut/field_states.cpp).
extern "C" {
int portAutosaveOn(void);
void portAutosaveMark(int ok);
int portPracticeTainted(void);
int* portSettingsFind(const char* key);
}

namespace pce {
namespace autosave {
namespace {

typedef std::chrono::steady_clock Clock;

// In the order of the option's choices.
const int MINUTES[] = {0, 0, 2, 5, 10};
// Mario has to be free for so long: between two parts of a scene he may be for a moment.
const int FREE_FRAMES = 45;

std::string s_Map;  // the last one that was seen
bool s_WasLeft = false;  // it was left: the same map again is another room too, as each floor of the Pit of 100 Trials
bool s_IsDue = false;
int s_FreeFrames = 0;
Clock::time_point s_LastSave;

std::string s_Writing;  // the map whose save is on its way to the disk

void Save() {
    // The place to come back to is the entrance the room was entered by, which the game keeps itself.
    save::g_Manager->m_Pouch->save(save::data::Pouch::SLOT_CURRENT, nullptr);
    // The save thread has a text of its own to write, so the game goes on meanwhile, however long the disk takes.
    s_LastSave = Clock::now();
    s_Writing = s_Map;
}

/** Tells the player once it is on the disk. */
void LookForEnd() {
    if (s_Writing.empty() || !save::g_Manager->m_Storage->m_Tasks->isIdle()) {
        return;
    }
    const bool isGood = save::g_Manager->m_Storage->m_Result.IsSuccess();
    fprintf(stderr, "[autosave] %s: %s\n", s_Writing.c_str(), isGood ? "saved" : "failed");
    portAutosaveMark(isGood ? 1 : 0);
    s_Writing.clear();
}

void Update() {
    LookForEnd();
    if (!shared::IsInGame()) {
        s_Map.clear();
        s_IsDue = s_WasLeft = false;
        return;
    }
    // Not in a game that has no file of the player's, nor in one that goes on from a save state.
    if (!pce_MaySaveFile() || pce_IsPractice() || pce_IsFileBorrowed() || portPracticeTainted()) {
        return;
    }
    const pouch::PouchData& pouch = *pouch::g_PouchData;
    if (tools::IsLoadingMap()) {
        s_WasLeft = !s_Map.empty();
        return;
    }
    if (pouch.mapName != s_Map || s_WasLeft) {
        s_WasLeft = false;
        // The first room is the one the file was loaded in, which needs no save.
        s_IsDue = !s_Map.empty();
        s_Map = pouch.mapName;
        if (!s_IsDue) {
            s_LastSave = Clock::now();
        }
    }
    const int choice = portAutosaveOn() ? *portSettingsFind("autosave") : 0;
    // Peach's and Bowser's parts have no Save Blocks to go by, so nothing is saved there.
    if (!s_IsDue || choice == 0 || pouch.side != pouch::SIDE_MARIO || quick_resume::IsMatchBooked() || shared::IsGoingToTitle() ||
        !shared::IsFieldFree() || shared::IsPageOpen()) {
        s_FreeFrames = 0;
        return;
    }
    if (++s_FreeFrames < FREE_FRAMES || !save::g_Manager->m_Storage->m_Tasks->isIdle()) {
        return;
    }
    s_IsDue = false;
    // (floors are short, and the Pit has no other way to be saved)
    if (s_Map.compare(0, 4, "jon_") == 0 || Clock::now() - s_LastSave >= std::chrono::minutes(MINUTES[choice])) {
        Save();
    }
}

shared::EachFrame s_EachFrame(Update);

}  // namespace
}  // namespace autosave
}  // namespace pce
