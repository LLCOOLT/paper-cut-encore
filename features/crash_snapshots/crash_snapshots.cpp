// Paper Cut's crash-safe snapshots (extern/paper_cut, port/soft_crash.h: its switch, and the window of the next start that
// offers them): where the player is, every few minutes and at a new map, in two files that are written in turn. What is in
// them is this game's own file, as quick resume keeps it.
#include <stdlib.h>
#include <stdio.h>
#include <time.h>

#include <chrono>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>
#include <vector>

#include "../framework/kit.h"
#include "../framework/package.h"
#include "../quick_resume/quick_resume.h"
#include "../hud/hud.h"
#include "../hud/keys.h"
#include "../shared/places.h"
#include "../shared/save_files.h"
#include "../shared/shared.h"
#include "port/playmodes.h"
#include "port/replay.h"
#include "port/resume.h"
#include "port/settings.h"
#include "port/soft_crash.h"
#include "port/statesync.h"
#include "pouch/pouch.h"

bool pce_BootFile(int slot);  // features/paper_cut/launcher_saves.cpp
int pce_GetBootFile();

extern "C" void portWarpRequestResume(const char* path, int slot);

namespace pce {
namespace crash_snapshots {
namespace {

namespace stdfs = std::filesystem;
typedef std::chrono::steady_clock Clock;

const std::chrono::minutes PAUSE(3);
const std::chrono::minutes LEAST_PAUSE(1);  // between two maps
// Mario has to be free for so long: between two parts of a scene he may be for a moment.
const int FREE_FRAMES = 45;

std::string GetPath(int which, bool isNote) {
    // (portCrashSafePath names only those that may still be offered)
    return std::string(portSettingsUserPath()) + "/crashsafe_" PORT_GAME_ID "_" + std::to_string(which + 1) + (isNote ? ".txt" : ".gci");
}

/** The older one of the two, or one that isn't whole. */
int GetNext() {
    stdfs::file_time_type times[PORT_CRASH_SAFE_KEPT];
    for (int i = 0; i < PORT_CRASH_SAFE_KEPT; i++) {
        std::error_code error;
        times[i] = stdfs::last_write_time(stdfs::u8path(GetPath(i, true)), error);
        if (error) {
            return i;
        }
    }
    return times[1] < times[0] ? 1 : 0;
}

void Take() {
    static int s_Next = GetNext();
    const std::string state = quick_resume::WriteState();
    if (state.empty()) {
        return;
    }
    const stdfs::path file = stdfs::u8path(GetPath(s_Next, false)), note = stdfs::u8path(GetPath(s_Next, true));
    const std::string map = pouch::g_PouchData->mapName;
    // One without its note is never offered: the note goes first and comes last.
    std::error_code error;
    stdfs::remove(note, error);
    const bool isTaken = shared::WriteLines(file, {state}) &&
                         shared::WriteLines(note, {std::to_string(shared::GetSlot()), "v2", "time=" + std::to_string(static_cast<long long>(time(nullptr))),
                                                   "map=" + map, "area=" + shared::GetAreaName(map)});
    fprintf(stderr, "[crashsafe] snapshot %d at %s %s\n", s_Next + 1, map.c_str(), isTaken ? "taken" : "failed");
    s_Next = (s_Next + 1) % PORT_CRASH_SAFE_KEPT;
}

/** Tells the next start why there are none lately: the words are those that its window knows. */
void NotePause() {
    static std::string s_Why;
    static long long s_Since = 0;
    const std::string why = portStateSyncOn() != 0 ? "online" : portReplayActive() != 0 ? "replay" : portHardcoreActive() != 0 ? "hardcore" : "";
    if (why == s_Why) {
        return;
    }
    const long long now = static_cast<long long>(time(nullptr));
    s_Since = why.empty() ? s_Since : now;
    char path[1024];
    portCrashSafeStatusPath(path, sizeof(path), PORT_GAME_ID);
    shared::WriteLines(stdfs::u8path(path), {"paused=" + (why.empty() ? s_Why : why), "since=" + std::to_string(s_Since),
                                             "until=" + std::to_string(why.empty() ? now : 0)});
    s_Why = why;
}

// The one that the player chose at the start.
std::string s_ChosenPath;
int s_ChosenSlot = 0;

void GoOnFromChosen() {
    std::string state;
    {
        // (closed again before the place is written: it can be this very file)
        std::ifstream file(stdfs::u8path(s_ChosenPath), std::ios::binary);
        state.assign(std::istreambuf_iterator<char>(file), std::istreambuf_iterator<char>());
    }
    s_ChosenPath.clear();
    const bool isDone = quick_resume::GoOnFrom(s_ChosenSlot, state);
    fprintf(stderr, "[crashsafe] file %d goes on from a snapshot: %s\n", s_ChosenSlot + 1, isDone ? "ready" : "failed");
    if (isDone && pce_GetBootFile() == s_ChosenSlot) {
        return;  // (chosen in the launcher: the game loads the file by itself)
    }
    // A game that runs already loads a file only from its list, so the player is told which one it is.
    shared::ShowNotice(isDone ? shared::GetText("CRASH_SNAPSHOTS_DONE", {features::ToWide(std::to_string(s_ChosenSlot + 1))})
                              : shared::GetText("CRASH_SNAPSHOTS_FAILED"));
}

void Update() {
    static const int* const s_IsOn = portSettingsDeclare("crash_safe_resume", 1, 0, 1);
    static int s_FreeFrames = 0;
    static std::string s_Map;
    static Clock::time_point s_Last;
    // For tests: PCE_CONTINUE="SLOT PATH" is the launcher's Continue.
    static const char* s_Asked = getenv("PCE_CONTINUE");
    if (s_Asked != nullptr) {
        portWarpRequestResume(s_Asked + 2, s_Asked[0] - '0');
        s_Asked = nullptr;
    }
    if (!s_ChosenPath.empty() && !shared::IsSaving()) {
        GoOnFromChosen();
    }
    if (*s_IsOn != 0) {
        NotePause();
    }
    if (!features::IsInGame()) {
        s_Map.clear();
        return;
    }
    if (*s_IsOn == 0 || portStateSyncOn() != 0 || portReplayActive() != 0 || portHardcoreActive() != 0 || features::IsPageOpen() || !quick_resume::IsPlaceGood()) {
        s_FreeFrames = 0;
        return;
    }
    if (++s_FreeFrames < FREE_FRAMES || shared::IsSaving()) {
        return;
    }
    const std::string map = pouch::g_PouchData->mapName;
    const Clock::duration since = Clock::now() - s_Last;
    if (since < PAUSE && (map == s_Map || since < LEAST_PAUSE)) {
        return;
    }
    s_Map = map;
    s_Last = Clock::now();
    Take();
}

features::EachFrame s_EachFrame(Update);

// The film before the title goes on behind the note. With a place chosen there it ends, as by a press of the player's.
keys::Filter s_FilmEnd([] { return pce_GetBootFile() >= 0 && pouch::g_PouchData != nullptr && pouch::g_PouchData->mapName == "dmo_00"; },
                       [](input::PlayerState& pad) {
                           static unsigned s_Frame = 0;
                           pad.buttons |= ++s_Frame % 20 < 2 ? input::Button_A : 0;
                       });

}  // namespace
}  // namespace crash_snapshots
}  // namespace pce

extern "C" void portWarpRequestResume(const char* path, int slot) {
    pce::crash_snapshots::s_ChosenPath = path != nullptr ? path : "";
    pce::crash_snapshots::s_ChosenSlot = slot;
    pce_BootFile(slot);
}
