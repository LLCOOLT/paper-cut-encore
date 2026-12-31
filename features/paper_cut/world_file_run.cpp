// Each save file keeps the randomizer (or the Archipelago seed file) it is played with. Both apply only as the program starts, so
// loading a file whose own isn't this start's begins the game again for it. After Paper Cut's own (port/settings/features/
// save_files.cpp, "run.rando" and "run.ap"), which keeps the two lines in the save; here they stand beside the saves, by the mark a
// save is known by wherever it lies. An open world is the file's own already: its stamp lies in it.
#include <stdio.h>

#include <algorithm>
#include <filesystem>
#include <iterator>
#include <set>
#include <string>
#include <vector>

#include "../archipelago/rando_gen.h"
#include "../archipelago/ttyd_ap.h"
#include "../archipelago/ttyd_rando.h"
#include "framework/kit.h"
#include "port/replay.h"
#include "port/restart.h"
#include "port/save_files.h"
#include "port/settings.h"
#include "port/statesync.h"
#include "port/tr.h"
#include "shared/save_files.h"
#include "shared/shared.h"
#include "world_file_run.h"

extern "C" void portSaveStateNotice(const char* text);

namespace {

namespace stdfs = std::filesystem;
using namespace pce;

const char NONE[] = "-";
const size_t MOST_LINES = 1000;  // each save of each file has one
const size_t LEFT_LINES = 500;   // when there are more, so many of the newest stay, and those of every save that is still there

struct Run {
    std::string mark, rando, ap;
};

std::vector<std::string> Split(const std::string& line) {
    std::vector<std::string> parts;
    for (size_t at = 0; at <= line.size();) {
        const size_t end = std::min(line.find('\t', at), line.size());
        parts.push_back(line.substr(at, end - at));
        at = end + 1;
    }
    return parts;
}

stdfs::path GetFolder() {
    const char* const folder = portSettingsUserPath();
    return folder != nullptr && folder[0] != '\0' ? stdfs::u8path(folder) / "randomizer" : stdfs::path();
}
stdfs::path GetList() { return GetFolder() / "file_runs.txt"; }
stdfs::path GetNext() { return GetFolder() / "next_run.txt"; }
stdfs::path GetAhead() { return GetFolder() / "saving_run.txt"; }

std::vector<Run> ReadRuns(const stdfs::path& file) {
    std::vector<Run> runs;
    for (const std::string& line : shared::ReadLines(file)) {
        const std::vector<std::string> parts = Split(line);
        if (parts.size() == 3 && !parts[0].empty()) {
            runs.push_back({parts[0], parts[1], parts[2]});
        }
    }
    return runs;
}

void WriteRuns(const stdfs::path& file, const std::vector<Run>& runs) {
    std::vector<std::string> lines;
    for (const Run& run : runs) {
        lines.push_back(run.mark + "\t" + run.rando + "\t" + run.ap);
    }
    std::error_code error;
    stdfs::create_directories(file.parent_path(), error);
    shared::WriteLines(file, lines);
}

const Run* Find(const std::vector<Run>& runs, const std::string& mark) {
    const auto found = std::find_if(runs.rbegin(), runs.rend(), [&](const Run& run) { return run.mark == mark; });
    return !mark.empty() && found != runs.rend() ? &*found : nullptr;
}

/** The marks of all saves that can still be played: the four files, the library and the copies of older saves. */
std::set<std::string> GetMarksThere() {
    std::set<std::string> marks;
    for (int slot = 0; slot < 4; slot++) {
        marks.insert(shared::GetSaveMark(slot));
    }
    for (const char* const name : {"library", "file_backups", "backups_import", "backups"}) {
        std::error_code error;
        stdfs::recursive_directory_iterator it(shared::GetSaveFolder() / name, error);
        for (; !error && it != stdfs::recursive_directory_iterator(); it.increment(error)) {
            std::error_code none;
            if (it->path().extension() == ".bin" && it->is_regular_file(none)) {
                marks.insert(shared::GetFileMark(it->path()));
            }
        }
    }
    return marks;
}

/** A file that wasn't played for long must not lose its line to the many saves of another. */
void DropOld(std::vector<Run>* runs) {
    if (runs->size() <= MOST_LINES) {
        return;
    }
    const std::set<std::string> there = GetMarksThere();
    const size_t old = runs->size() - LEFT_LINES;
    size_t at = 0;
    runs->erase(std::remove_if(runs->begin(), runs->end(), [&](const Run& run) { return at++ < old && there.count(run.mark) == 0; }), runs->end());
}

/** What this start plays. */
Run GetRunNow() {
    ttyd_rando::Options options;
    std::vector<ttyd_rando::Placement> placements;
    bool isBooted = false;
    const std::string link = portRandoRunSeed(options, placements) ? portRandoPermalinkOf(portRandoRunText(&isBooted)) : "";
    const char* const seed = portApRunSeed();
    return {"", link.empty() ? NONE : link, seed != nullptr && seed[0] != '\0' ? seed : NONE};
}

/** A session's or a recording's run is not the player's: nothing is noted or asked. */
bool IsShared() { return portSettingsUserPath() == nullptr || portRandoShared() || portReplayActive() || portStateSyncOn(); }

/** "Settings per save file": without it every file plays with the randomizer that is set, and none is noted. */
bool IsPerFile() {
    const int* const isOn = portSettingsFind("settings_per_file");
    return isOn == nullptr || *isOn != 0;
}

Run s_Made;  // the file this start was made for
bool s_IsMade = false;

// A save's mark is known only once it is written. Should the program end just then, the save would have no line and be played
// without its randomizer from there on. So the line is noted ahead with the number of the file, and taken away after.
Run s_Played;  // what the file in s_PlayedSlot is played with
int s_PlayedSlot = -1;

/** The last run of the program ended between a save and its line: the save gets it now. */
void FinishAhead() {
    static bool s_IsDone = false;
    if (s_IsDone || portSettingsUserPath() == nullptr) {
        return;
    }
    s_IsDone = true;
    const std::vector<Run> ahead = ReadRuns(GetAhead());
    std::error_code error;
    stdfs::remove(GetAhead(), error);
    if (ahead.empty() || ahead[0].mark.size() != 1 || ahead[0].mark[0] < '0' || ahead[0].mark[0] > '3') {
        return;
    }
    Run run = ahead[0];
    run.mark = shared::GetSaveMark(ahead[0].mark[0] - '0');
    std::vector<Run> runs = ReadRuns(GetList());
    if (!run.mark.empty() && Find(runs, run.mark) == nullptr) {
        fprintf(stderr, "[open] file %s was saved as the program ended: its randomizer is %s\n", ahead[0].mark.c_str(), run.rando.c_str());
        runs.push_back(run);
        WriteRuns(GetList(), runs);
    }
}

shared::EachFrame s_NoteAhead([] {
    static bool s_WasSaving = false;
    const bool isSaving = shared::IsInGame() && shared::IsSaving();
    const bool begins = isSaving && !s_WasSaving;
    s_WasSaving = isSaving;
    if (!begins || portSettingsUserPath() == nullptr || portReplayActive()) {
        return;
    }
    FinishAhead();
    const int slot = shared::GetSlot();
    const bool isKnown = slot == s_PlayedSlot && !s_Played.rando.empty();
    if (slot < 0 || slot > 3 || (!isKnown && (slot == s_PlayedSlot || IsShared() || !IsPerFile()))) {
        return;
    }
    Run run = isKnown ? s_Played : GetRunNow();
    run.mark = std::to_string(slot);
    WriteRuns(GetAhead(), {run});
});

shared::WhenSaved s_WhenSaved([](int slot, const std::string& before) {
    std::error_code error;
    if (portSettingsUserPath() != nullptr) {
        FinishAhead();
    }
    if (portSettingsUserPath() == nullptr || portReplayActive()) {
        return;
    }
    std::vector<Run> runs = ReadRuns(GetList());
    const Run* const own = Find(runs, before);
    if (own == nullptr && (IsShared() || !IsPerFile())) {
        return;  // (one that has its own keeps it, also when it is saved in a session)
    }
    if (own == nullptr && s_IsMade && !before.empty()) {
        return;  // (an older file, played on where the program can't start again: the randomizer is another file's)
    }
    Run run = own != nullptr ? *own : GetRunNow();
    run.mark = shared::GetSaveMark(slot);
    if (run.mark.empty() || run.mark == before) {
        return;
    }
    s_Played = run;
    s_PlayedSlot = slot;
    runs.push_back(run);
    DropOld(&runs);
    WriteRuns(GetList(), runs);
    stdfs::remove(GetAhead(), error);
});

shared::WhenLoaded s_WhenLoaded([](int slot) {
    FinishAhead();
    std::error_code error;
    if (!GetFolder().empty()) {
        stdfs::remove(GetAhead(), error);  // (of a save that the disk didn't take)
    }
    s_PlayedSlot = slot;
    s_Played = Run();
    if (IsShared() || !IsPerFile()) {
        return;
    }
    const std::string mark = shared::GetSaveMark(slot);
    const std::vector<Run> runs = ReadRuns(GetList());
    const Run* const own = Find(runs, mark);
    const Run now = GetRunNow();
    s_Played = own != nullptr ? *own : Run();
    if (own == nullptr && s_IsMade) {
        // A file that has none, after one that has: it must not be played, and then saved, with the randomizer of the other.
        // The next start is the player's own again.
        stdfs::remove(GetNext(), error);
        fprintf(stderr, "[open] file %d has no randomizer of its own, and this start was made for another file\n", slot + 1);
        if (portRestartSupported() != 0) {
            portSaveStateNotice(portTr("This file has its own randomizer: starting the game again for it."));
            portRestartRequest(PORT_RESTART_KEEP);
        } else {
            portSaveStateNotice(portTr("This file has its own randomizer: close the app and open it again to play it."));
        }
        return;
    }
    if (own == nullptr || (own->rando == now.rando && own->ap == now.ap)) {
        stdfs::remove(GetNext(), error);  // (a start asked for another file before and never made)
        return;
    }
    if (s_IsMade && s_Made.mark == mark) {
        portSaveStateNotice(portTr("This file's randomizer could not be started: it plays without it now."));
        return;
    }
    fprintf(stderr, "[open] file %d plays with randomizer %s and seed file %s, this start with %s and %s\n", slot + 1, own->rando.c_str(), own->ap.c_str(),
            now.rando.c_str(), now.ap.c_str());
    WriteRuns(GetNext(), {*own});
    if (portRestartSupported() != 0) {
        portSaveStateNotice(portTr("This file has its own randomizer: starting the game again for it."));
        portRestartRequest(PORT_RESTART_KEEP);
    } else {
        portSaveStateNotice(portTr("This file has its own randomizer: close the app and open it again to play it."));
    }
});

}  // namespace

void pce_CopyFileRun(const std::string& from, const std::string& to) {
    if (portSettingsUserPath() == nullptr || to.empty() || from == to) {
        return;
    }
    std::vector<Run> runs = ReadRuns(GetList());
    if (const Run* const own = Find(runs, from)) {
        Run run = *own;
        run.mark = to;
        runs.push_back(run);
        DropOld(&runs);
        WriteRuns(GetList(), runs);
    }
}

extern "C" {

void portSaveFilesRunBoot(void) {
    static bool s_IsDone = false;
    if (s_IsDone || IsShared()) {
        return;
    }
    s_IsDone = true;
    const std::vector<Run> next = ReadRuns(GetNext());
    std::error_code error;
    stdfs::remove(GetNext(), error);  // (once: a start after this one is the player's own again)
    if (next.empty()) {
        return;
    }
    s_Made = next[0];
    s_IsMade = true;
    if (!portRandoFileRun(s_Made.rando)) {
        fprintf(stderr, "[open] '%s' is no seed: the randomizer as the page has it\n", s_Made.rando.c_str());
    }
    fprintf(stderr, "[open] this start is a file's own: randomizer %s, seed file %s\n", s_Made.rando.c_str(), s_Made.ap.c_str());
}

// The seed of a save's randomizer. The plan it may name ("Plan your own") lies in this device's list of plans.
const char* portOpenSlotSeed(int slot) {
    static std::string s_Seed;
    const std::vector<Run> runs = ReadRuns(GetList());
    const Run* const own = slot >= 0 && slot < 4 ? Find(runs, shared::GetSaveMark(slot)) : nullptr;
    s_Seed = own != nullptr && own->rando != NONE ? own->rando : "";
    return s_Seed.c_str();
}
// (the GameCube's save has room of the port's own that the plan goes into; this game's save has none)
void (*gPortCardPlanSave)(char*, int, const char*, int, int) = nullptr;
void (*gPortCardPlanLoaded)(const char*) = nullptr;

const char* portSaveFilesRunApSeed(void) { return !s_IsMade ? nullptr : s_Made.ap == NONE ? "" : s_Made.ap.c_str(); }

}  // extern "C"
