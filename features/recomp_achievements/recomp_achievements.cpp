// The connection is Recomp Achievements' own library (libs/rl_achievements, cmake/recomp_achievements.cmake). It talks to the
// launcher over a local pipe that RL_SESSION names, keeps what it could not send yet, and never makes the game wait. It
// opens nothing on the network. In a build without the library all of this is empty.
#include "recomp_achievements/recomp_achievements.h"

#include <stdio.h>

#if __has_include(<rl_achievements.h>)
#include <rl_achievements.h>

#include "encore/version.h"
#include "framework/package.h"
#include "framework/settings.h"

namespace pce {
namespace recomp_achievements {
namespace {

// The program's name in the launcher's catalogue. Assumed after Paper Cut's, "paper-cut": the listing decides it.
const char CATALOGUE_NAME[] = "paper-cut-encore";

bool s_IsStarted = false;
bool s_IsConnected = false;
bool s_HasToldHelp = false;  // once for each file is enough
bool s_HasFile = false;
std::vector<std::string> s_Earned;  // by the file that is loaded, to tell it again after the option was off

/** The option "recomp_achievements.on"; on as long as it isn't declared. */
bool IsWanted() {
    static const bool s_IsDeclared = features::FindOption("recomp_achievements.on") != nullptr;
    return !s_IsDeclared || features::GetSetting("recomp_achievements.on") != 0;
}

void SendFile() {
    rl_ach_save_loaded();
    for (const std::string& name : s_Earned) {
        rl_ach_event_earlier(name.c_str());
    }
}

void Update() {
    if (!IsWanted()) {
        if (s_IsStarted) {
            rl_ach_shutdown();
            s_IsStarted = s_IsConnected = false;
        }
        return;
    }
    if (!s_IsStarted) {
        rl_ach_set_info(CATALOGUE_NAME, PCE_VERSION);
        rl_ach_init("", nullptr, nullptr);  // no console and no memory to look at: the game says itself what was earned
        s_IsStarted = true;
        if (s_HasFile) {
            SendFile();
        }
    }
    rl_ach_frame();
    const bool isConnected = rl_ach_connected() != 0;
    if (isConnected != s_IsConnected) {
        s_IsConnected = isConnected;
        fprintf(stderr, "[achievements] %s\n", isConnected ? "connected to RecompLauncher" : "RecompLauncher has gone");
    }
}

}  // namespace

void TellFile(const std::vector<std::string>& earned) {
    s_Earned = earned;
    s_HasFile = true;
    s_HasToldHelp = false;
    if (s_IsStarted) {
        SendFile();
    }
}

void TellEarned(const char* name) {
    s_Earned.push_back(name);
    if (s_IsStarted) {
        rl_ach_event(name);
    }
}

void TellResult(u32 board, s32 value) {
    if (s_IsStarted) {
        rl_ach_lboard(board, value);
    }
}

void TellHelp(const char* reason) {
    if (s_IsStarted && !s_HasToldHelp) {
        s_HasToldHelp = true;
        rl_ach_casual(reason);
    }
}

bool HidesNotices() { return s_IsStarted && rl_ach_connected() != 0 && rl_ach_quiet_toasts() != 0; }

}  // namespace recomp_achievements
}  // namespace pce

void pce_RecompAchievementsFrame() { pce::recomp_achievements::Update(); }

#else

namespace pce {
namespace recomp_achievements {
void TellFile(const std::vector<std::string>&) {}
void TellEarned(const char*) {}
void TellResult(u32, s32) {}
void TellHelp(const char*) {}
bool HidesNotices() { return false; }
}  // namespace recomp_achievements
}  // namespace pce

void pce_RecompAchievementsFrame() {}

#endif
