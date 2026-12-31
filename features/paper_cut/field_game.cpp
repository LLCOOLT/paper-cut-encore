// What Paper Cut's own code wants to be told in each of the game's frames: the practice timer, the loadouts, the
// achievements and the lifetime stats, and that a file was loaded. Also its frame advance, which holds the game's loop.
#include "field_game.h"

#include <string.h>

#include <chrono>
#include <string>
#include <thread>

#include "badge_try/badge_try.h"
#include "encore/features.h"
#include "encore/tools.h"
#include "field_numbers.h"
#include "framework/mode.h"
#include "hid/manager.h"
#include "nn/oe/oe_PerformanceApi.h"
#include "nn/os/os_Tick.h"
#include "pce/window.h"
#include "port/ac_auto.h"
#include "port/achievements_game.h"
#include "port/file_notes.h"
#include "port/gameplay.h"
#include "port/gameplus.h"
#include "port/one_switch.h"
#include "port/practice.h"
#include "port/practice_timer.h"
#include "port/settings.h"
#include "port/stats.h"
#include "pouch/pouch.h"
#include "save/data/pouch.h"
#include "save/manager.h"
#include "save_states/state.h"
#include "scene/manager.h"
#include "shared/shared.h"
#include "sys/time/manager.h"
#include "tool_kit/pad.h"
#include "tool_kit/tools.h"
#include "tool_kit/world.h"
#include "wld/btl/battle.h"
#include "wld/btl/seq/steps.h"

void pce_NoteWait();  // features/paper_cut/flight.cpp

extern "C" {
int portSettingsIsOpen(void);
const char* portPracticeEditRefusal(void);  // (practice_tools.h has names that stats.h has too)
}

namespace pce {
namespace field {
namespace {

using pouch::g_PouchData;

const int FRAME_RATE = 30;  // of the game's frames; Paper Cut counts sixty to the second
const int KEY_HOLD = 0x78, KEY_STEP = 0x79;  // F9 and F10
const u32 PAD_HOLD_KEYS = hid::PAD_L | hid::PAD_MINUS;

const char* GetScene() {
    const scene::Manager* const manager = scene::g_Manager;
    return manager != nullptr && manager->m_CurrentEntry != nullptr
               ? *reinterpret_cast<const char* const*>(manager->m_CurrentEntry) : "";
}

bool s_IsFileDue = false;   // the title, the file select or a game over is behind us: the next play is a loaded file's
bool s_IsNewFile = false;
bool s_WasLoading = false, s_WasBattle = false;

/** A file is played for the first time since it was loaded or begun. */
void FileLoaded() {
    s_IsNewFile = strcmp(g_PouchData->gswEvent, "STG0_00") == 0 && g_PouchData->startMode == pouch::START_NEW_GAME;
    portPracticeFileCounted();
    portPracticeTaintEnd();  // what practice changed was the file's before
    LoadNotes(s_IsNewFile);
    portAchievementsFileLoaded();
    portStatsFileLoaded();
}

void FollowFile() {
    const char* const scene = GetScene();
    if (strcmp(scene, "B_Title") == 0 || strcmp(scene, "C_Load") == 0) {
        s_IsFileDue = true;
    } else if (strcmp(scene, "F_GameOver") == 0) {
        // (one that goes on from the game's own save is still the same play)
        s_IsFileDue = s_IsFileDue || g_PouchData->startMode != pouch::START_AUTO_SAVE;
    } else if (s_IsFileDue && shared::IsInGame() && !IsTitleDemo() && GetSlot() >= 0) {
        s_IsFileDue = false;
        if (!states::IsPractice()) {  // (a save state put back is the same play still)
            FileLoaded();
        }
    }
}

/** The random numbers fixed: the same ones again as each room and each battle begins. */
void FixRandom(bool isLoading) {
    const int* const isFixed = portSettingsFind("rng_fixed");
    const int* const seed = portSettingsFind("rng_seed");
    const bool isBattle = tools::IsInBattle();
    if (isFixed != nullptr && seed != nullptr && *isFixed != 0 && portPracticeEditRefusal() == nullptr &&
        ((s_WasLoading && !isLoading) || (isBattle && !s_WasBattle))) {
        tools::SeedRandom(static_cast<u32>(*seed));
    }
    s_WasLoading = isLoading;
    s_WasBattle = isBattle;
}

void Update() {
    portPracticeDeclare();
    portTimerConnect();
    const bool isPlaying = shared::IsInGame();
    const bool isDue = s_IsFileDue;
    FollowFile();
    const bool isLoading = IsLoading();
    FixRandom(isLoading);
    portTimerFrame(portTimerStory(), isLoading ? 1 : 0, isDue && !s_IsFileDue && s_IsNewFile ? 1 : 0, IsAtTitle() ? 1 : 0);
    portAcAutoFrame();
    portLoadoutFrame();
    portAchievementsFrame();
    if (isPlaying) {
        WatchPlay();
        WatchNotes();
    }
}
shared::EachFrame s_Frame(Update);

// ---------------------------------------------------------------------------------------------------------------------
// Frame advance
// ---------------------------------------------------------------------------------------------------------------------

bool IsHoldDown(const tools::Pad& pad) { return tools::IsKeyDown(KEY_HOLD) || (pad.hold & PAD_HOLD_KEYS) == PAD_HOLD_KEYS; }
bool IsStepDown(const tools::Pad& pad) { return tools::IsKeyDown(KEY_STEP) || (pad.hold & hid::PAD_R) != 0; }

/**
 * Keeps the loop here while Paper Cut's frame advance holds the game. Its page is drawn by this loop, so while the page is
 * up nothing is held, and once held the keys lead on: F9 or L with - lets the game go, F10 or R takes one frame.
 */
void HoldFrame() {
    static int s_Shown = 0;
    if (!portFrameAdvanceHeld() || portSettingsIsOpen() || !shared::IsInGame()) {
        s_Shown = 0;
        return;
    }
    if (++s_Shown <= 2) {
        return;  // (the picture without the page comes up first)
    }
    tools::Press hold, step;
    while (portFrameAdvanceTake() && !gfx::IsWindowClosing()) {
        std::this_thread::sleep_for(std::chrono::milliseconds(4));
        pce_NoteWait();
        const tools::Pad pad = tools::ReadPlayersPad();
        if (hold.update(IsHoldDown(pad))) {
            portFrameAdvanceHold(0);
            while (IsHoldDown(tools::ReadPlayersPad()) && !gfx::IsWindowClosing()) {
                std::this_thread::sleep_for(std::chrono::milliseconds(4));  // (nobody else may take it for a press)
            }
        } else if (step.update(IsStepDown(pad))) {
            portFrameAdvanceStep();
        }
    }
    // The time that passed is no time of the game.
    sys::time::g_TimeManager->m_LastTick = nn::os::ConvertToTick(nn::oe::GetProgramTotalActiveTime()).m_Value;
}
tools::Task s_Hold(HoldFrame);

}  // namespace

bool IsTitleDemo() {
    const scene::Manager* const manager = scene::g_Manager;
    return manager != nullptr && manager->m_Params != nullptr && strcmp(manager->m_Params->get("mapId"), "dmo_00") == 0 &&
           strcmp(manager->m_Params->get("linkId"), "demo_title") == 0;
}

int GetSlot() {
    return !IsTitleDemo() && shared::IsInGame() && save::g_Manager != nullptr && save::g_Manager->m_Pouch != nullptr ? save::g_Manager->m_Pouch->m_Slot : -1;
}

bool IsNewFile() { return s_IsNewFile && strcmp(g_PouchData->gswEvent, "STG0_00") == 0; }

bool IsOwnPlay() {
    return shared::IsInGame() && !IsTitleDemo() && !features::IsModeOn() && !badge_try::IsPractice() && pce_IsReplayOff();
}

bool IsLoading() {
    return tools::IsLoadingMap() || (tools::IsInBattle() && wld::btl::g_BattleWork != nullptr &&
                                     wld::btl::g_BattleWork->m_SeqStage < wld::btl::BATTLE_STAGE_FIRST_ACT);
}

bool IsAtTitle() {
    const char* const scene = GetScene();
    return strcmp(scene, "B_Title") == 0 || strcmp(scene, "C_Load") == 0;
}

}  // namespace field
}  // namespace pce

extern "C" {

int portTimerStory(void) { return pce::field::GetStory(); }
int portTimerRate(void) { return pce::field::FRAME_RATE; }

int portAcAutoPlace(void) { return !pce::shared::IsInGame() ? 0 : pce::tools::IsInBattle() ? 2 : 1; }
// (this game has no mode of Paper Cut's with action commands of its own accord; places.cpp answers for one-handed play)
int portAcAutoMode(void) { return portOneSwitchAutoCommands(); }

}  // extern "C"
