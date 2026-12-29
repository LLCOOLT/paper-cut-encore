// Back to the launcher (port/launcher_back.h): its rows and its question are Paper Cut's own
// (settings/features/launcher_back.cpp), this is the way there.
//
// On a computer the whole program starts again and nothing is lent, so it goes from where Mario stands. A phone's app can't start
// itself again: there the game goes to its title first, as Paper Cut's does, so that a mode under way puts back what it lent. At
// the title it stands still, and the launcher runs in the same program (pce/launcher.h). Its Play comes back to that title, its
// Continue goes on to the file.
#include <stdio.h>

#include "framework/kit.h"
#include "framework/mode.h"
#include "framework/package.h"
#include "game_ui/game_ui.h"
#include "hud/hud.h"
#include "paper_cut/settings_tab.h"
#include "pce/launcher.h"
#include "port/launcher_back.h"
#include "port/replay.h"
#include "port/restart.h"
#include "port/settings.h"
#include "port/statesync.h"
#include "port/tr.h"
#include "quick_resume/quick_resume.h"
#include "shared/save_files.h"
#include "shared/shared.h"
#include "shared/title_pages.h"

namespace pce {
void RequestExit();
}
int pce_GetBootFile();             // launcher_saves.cpp
void pce_NoteLauncher(bool isUp);  // flight.cpp
bool pce_KeepPlaceToLeave();       // restart.cpp

namespace {

using namespace pce;

const unsigned UNSAVED_FRAMES = 30;  // a second of play: a save just made isn't "progress" yet
const int PLACE_FRAMES = 150;        // for the menu to close, so that quick resume can keep the place

bool s_IsRunning = false;
enum { STEP_NONE, STEP_ASKED, STEP_PLACE, STEP_TITLE } s_Step = STEP_NONE;
int s_Waited = 0;
unsigned s_Played = 0;  // frames played since the file was last saved or loaded

shared::WhenSaved s_Saved([](int, const std::string&) { s_Played = 0; });
shared::WhenLoaded s_Loaded([](int) { s_Played = 0; });

void StartAgain() {
    s_Step = STEP_NONE;
    if (portStateSyncOn()) {
        portStateSyncLeave();
    }
    if (!portRestartToLauncher()) {  // (it returns only when it couldn't)
        printf("[launcher-back] could not start the launcher: the game plays on\n");
        fflush(stdout);
    }
}

void Update() {
    s_IsRunning = true;
    if (!shared::IsInGame()) {
        s_Played = 0;
    } else if (!shared::IsSaving()) {
        s_Played++;
    }
    if (s_Step == STEP_NONE || shared::IsSaving()) {
        return;
    }
    if (!HasLauncherHere()) {
        if (pce_KeepPlaceToLeave()) {
            StartAgain();
        }
        return;
    }
    if (s_Step == STEP_ASKED) {
        if (portStateSyncOn()) {
            portStateSyncLeave();
        }
        game_ui::CloseAllLists();
        pce_ClosePaperCutSettings();
        features::LeaveMode();
        s_Waited = 0;
        s_Step = STEP_PLACE;
        return;
    }
    if (!shared::IsInGame()) {
        return;  // (the title takes it from here: pce_RunLauncherAtTitle)
    }
    if (s_Step == STEP_PLACE) {
        if (features::IsModeOn()) {
            return;  // (it ends in its own way first)
        }
        if (quick_resume::IsOn() && !quick_resume::IsPlaceGood() && !hud::IsInBattle() && ++s_Waited < PLACE_FRAMES) {
            return;
        }
        if (quick_resume::IsOn()) {
            quick_resume::KeepNow();
        }
        s_Step = STEP_TITLE;
    }
    if (!shared::IsGoingToTitle()) {
        shared::GoToTitle();
    }
}

shared::EachFrame s_Frame(Update);

}  // namespace

/** The title stands, before its own work in this frame. True: the launcher was there, and the player chose a file in it. */
bool pce_RunLauncherAtTitle() {
    if (s_Step == STEP_NONE || s_Step == STEP_ASKED || shared::IsSaving() || !HasLauncherHere()) {
        return false;
    }
    s_Step = STEP_NONE;
    const bool wasPending = portRestartPending() != 0;
    portSettingsSave();
    pce_NoteLauncher(true);
    const LauncherAnswer answer = ShowLauncherHere();
    pce_NoteLauncher(false);
    quick_resume::BeginAgain();
    if (answer == LAUNCHER_LEFT) {
        RequestExit();
        return false;
    }
    if (!wasPending && portRestartPending() != 0) {
        shared::ShowNotice(features::ToWide(portTr("Some of what you changed counts from the next start: close the app and open it again.")));
    }
    return pce_GetBootFile() >= 0;
}

extern "C" {

int portLauncherBackUnsaved(void) { return s_Played > UNSAVED_FRAMES; }

int portLauncherBackMode(void) { return features::IsModeOn() ? 1 : 0; }

int portLauncherBackBusy(void) { return s_Step != STEP_NONE; }

int portLauncherBackAvailable(void) { return s_IsRunning && !portReplayPlaying(); }

int portLauncherBackRequest(const char** why) {
    const char* refusal = nullptr;
    if (portReplayPlaying()) {
        refusal = "Not during a replay.";
    } else if (HasLauncherHere() && !shared::IsInGame() && !shared::IsTitleUp()) {
        refusal = "Go back to the title screen first.";  // (the list of files)
    }
    if (refusal != nullptr) {
        if (why != nullptr) {
            *why = refusal;
        }
        return 0;
    }
    if (s_Step == STEP_NONE) {
        printf("[launcher-back] asked (%s%s)\n", portLauncherBackUnsaved() ? "progress since the last save" : "saved",
               portStateSyncOn() ? ", online" : "");
        fflush(stdout);
        s_Step = STEP_ASKED;
    }
    return 1;
}

}  // extern "C"
