// What Paper Cut's launcher does with this game's saves: which of the four files there are, Continue from the place that quick
// resume has kept, and New adventure in the first free file. The launcher runs before the game in the same program, so what
// was chosen there waits here until the game has got to its list of files (scene/scenes/c_load.cpp).
#include <stdio.h>
#include <string.h>

#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>
#include <system_error>
#include <vector>

#include "encore/save_code.h"
#include "launcher.h"
#include "launcher_game.h"
#include "nn/os/os_Tick.h"
#include "pcc/json.h"
#include "port/resume.h"
#include "port/settings.h"
#include "port/soft_crash.h"
#include "port/together.h"
#include "save/data/pouch.h"
#include "save_info.h"
#include "shared/save_files.h"
#include "shared/shared.h"

namespace {

namespace stdfs = std::filesystem;
using namespace pce;

const int FILES = 4;

bool s_IsAtTitle = false;  // the title was reached: from there the player goes to the files
int s_BootFile = -1;       // the file to begin with, past the title and the list; -1: none
bool s_IsBootNew = false;  // it is a free one
int s_Rogueport = -1;      // for a new file: whether it begins in Rogueport; -1: the setting decides

/** Saves that were put back or brought in wait here until the game opens its own the next time (features/backups). */
stdfs::path GetWaiting() { return shared::GetSaveFolder() / "commit"; }

/** The file as the game will find it. */
stdfs::path GetFile(int slot) {
    std::error_code error;
    const stdfs::path file = shared::GetSaveFile(slot);
    return stdfs::is_directory(GetWaiting(), error) ? GetWaiting() / file.filename() : file;
}

bool ReadInfo(int slot, PortSaveInfo* info) { return ReadSaveInfo(GetFile(slot), info); }

stdfs::path GetResumeFile(int slot, const char* kind) { return shared::GetSaveFolder() / ("resume_" + std::to_string(slot) + kind); }

/**
 * The file with the place that was kept last (features/quick_resume), or -1. One that was kept before the last save of its file
 * doesn't count: that save is the newer one, and the game wouldn't take the place either. But a save that wasn't made here
 * (another device's, a backup) may be the older one: `isChanged` then, and the player is asked.
 */
int FindResume(bool* isChanged = nullptr) {
    int found = -1;
    stdfs::file_time_type last;
    std::error_code none;
    if (stdfs::exists(GetWaiting(), none)) {
        return -1;
    }
    for (int slot = 0; slot < FILES; slot++) {
        std::error_code error;
        const stdfs::file_time_type time = stdfs::last_write_time(GetResumeFile(slot, ".json"), error);
        if (error || (found >= 0 && time <= last)) {
            continue;
        }
        const std::vector<std::string> mark = shared::ReadLines(GetResumeFile(slot, ".mark"));
        const std::string save = shared::GetSaveMark(slot);
        if (mark.empty() || mark[0].empty() || save.empty()) {
            continue;
        }
        const std::vector<std::string> own = shared::ReadLines(GetResumeFile(slot, ".own"));
        const bool isOther = mark[0] != save;
        if (!isOther || (!own.empty() && !own[0].empty() && own[0] != save)) {
            found = slot;
            last = time;
            if (isChanged != nullptr) {
                *isChanged = isOther;
            }
        }
    }
    return found;
}

/** The file was saved after this snapshot of it: going on from there would lose what the save has. */
bool IsOlderThanSave(int which) {
    const stdfs::path note = stdfs::u8path(std::string(portSettingsUserPath()) + "/crashsafe_" PORT_GAME_ID "_" + std::to_string(which + 1) + ".txt");
    const std::vector<std::string> lines = shared::ReadLines(note);
    if (lines.empty() || lines[0].size() != 1 || lines[0][0] < '0' || lines[0][0] >= '0' + FILES) {
        return false;
    }
    std::error_code noNote, noSave;
    const stdfs::file_time_type taken = stdfs::last_write_time(note, noNote);
    const stdfs::file_time_type saved = stdfs::last_write_time(shared::GetSaveFile(lines[0][0] - '0'), noSave);
    return !noNote && !noSave && saved > taken;
}

}  // namespace

/** Reads what the lists say of a save. False: there is none, or it is damaged. */
bool ReadSaveInfo(const std::filesystem::path& file, PortSaveInfo* info) {
    std::ifstream stream(file, std::ios::binary);
    const std::vector<u8> bytes((std::istreambuf_iterator<char>(stream)), std::istreambuf_iterator<char>());
    if (bytes.empty() || bytes.size() > save::data::Pouch::BUFFER_SIZE) {
        return false;
    }
    pcc::json::Json save;
    std::string error;
    const std::string text = save::DecodeFile(bytes);
    if (text.empty() || !pcc::json::Parse(text, &save, &error)) {
        return false;
    }
    const pcc::json::Json* const mario = save.Get("mario");
    const pcc::json::Json* const event = save.Get("sw_event_str");  // "STG3_...", as a list of characters
    if (mario == nullptr || event == nullptr) {
        return false;
    }
    const pcc::json::Json* const level = mario->Get("lv");
    const pcc::json::Json* const time = save.Get("playTime");
    const int number = event->items.size() > 3 ? static_cast<int>(event->items[3].n) - '0' : 0;
    info->chapter = number >= 0 && number <= 9 ? number : 0;
    info->level = level != nullptr ? static_cast<int>(level->n) : 0;
    info->seconds = time != nullptr ? static_cast<long long>(time->n / static_cast<double>(nn::os::GetSystemTickFrequency())) : 0;
    info->valid = 1;
    return true;
}

bool pce_GetWaitingCopy(int slot, PortSaveInfo* info);  // online_copies.cpp

LauncherSaves launcherSavesRead() {
    LauncherSaves saves;
    saves.there = true;
    for (int slot = 0; slot < FILES; slot++) {
        std::error_code error;
        // One that can't be read is still the player's: no new file goes there.
        const bool isThere = stdfs::exists(GetFile(slot), error);
        const bool isPromised = pce_GetWaitingCopy(slot, &saves.info[slot]);  // (the next start puts it there)
        if (!isPromised) {
            ReadInfo(slot, &saves.info[slot]);
        }
        saves.any = saves.any || isThere || isPromised;
        saves.firstFree = saves.firstFree < 0 && !isThere && !isPromised ? slot : saves.firstFree;
    }
    return saves;
}

// --- For the game ---

/** The file to begin with, or -1. */
int pce_GetBootFile() { return s_BootFile; }

/** The same, once, when the list of files knows which there are. -1 also when the file isn't as it was in the launcher. */
int pce_TakeBootFile(const bool* hasData) {
    const int file = s_BootFile;
    s_BootFile = -1;
    if (file >= 0 && hasData[file] == s_IsBootNew) {
        fprintf(stderr, "[boot] file %d, not as it was in the launcher: the list of files\n", file + 1);
        s_Rogueport = -1;
        return -1;
    }
    if (file >= 0) {
        fprintf(stderr, "[boot] %s in file %d\n", s_IsBootNew ? "a new adventure" : "going on", file + 1);
    }
    return file;
}

/** Whether the new file begins in Rogueport as chosen in the launcher: 0 or 1, once; -1: nothing was chosen. */
int pce_TakeBootRogueport() {
    const int choice = s_Rogueport;
    s_Rogueport = -1;
    return choice;
}

/** The title comes up: too late for a file to begin with. */
void pce_ReachTitle() { s_IsAtTitle = true; }

/** The file goes on from a kept place. Out of the launcher, or before the title: a game further on is past its list of files. */
bool pce_BootFile(int slot) {
    if ((paper_cut::GetLauncherHost() == nullptr && s_IsAtTitle) || slot < 0 || slot >= FILES) {
        return false;
    }
    bool isChanged = false;
    if (FindResume(&isChanged) == slot && isChanged) {
        shared::WriteLines(GetResumeFile(slot, ".mark"), {shared::GetSaveMark(slot)});  // (asked: the place all the same)
    }
    s_BootFile = slot;
    s_IsBootNew = false;
    s_Rogueport = -1;
    return true;
}

extern "C" {

void portBootRequestNew(int slot, int rogueport) {
    if (slot >= 0 && slot < FILES) {
        s_BootFile = slot;
        s_IsBootNew = true;
        s_Rogueport = rogueport != 0 ? 1 : 0;
    }
}

// --- Where quick resume and the crash-safe snapshots are (in place of src/common/resume_paths_pc.c) ---

void portResumePath(char* out, size_t size, const char* gameId, int sidecar) {
    // With no such place, a name that no file has.
    const int slot = gameId != nullptr && strcmp(gameId, PORT_GAME_ID) == 0 ? FindResume() : -1;
    const stdfs::path file = slot < 0 ? shared::GetSaveFolder() / "resume_none" : GetResumeFile(slot, sidecar != 0 ? ".txt" : ".json");
    std::error_code error;
    if (slot >= 0 && sidecar != 0 && !stdfs::exists(file, error)) {
        shared::WriteLines(file, {std::to_string(slot)});  // (kept by an earlier version, which wrote no such note)
    }
    snprintf(out, size, "%s", file.u8string().c_str());
}

// (a snapshot of a crash is this device's own, and asks nothing here)
int portSnapshotCardChanged(const char*, const char*, int*) { return 0; }

int portResumeCardChanged(const char*, int* slot) {
    bool isChanged = false;
    const int file = FindResume(&isChanged);
    if (file < 0 || !isChanged) {
        return 0;
    }
    *slot = file;
    return 1;
}

void portCrashSafePath(char* out, size_t size, const char* gameId, int which, int sidecar) {
    if (IsOlderThanSave(which)) {
        snprintf(out, size, "%s/crashsafe_none", portSettingsUserPath());  // (a name that no file has)
        return;
    }
    snprintf(out, size, "%s/crashsafe_%s_%d.%s", portSettingsUserPath(), gameId, which + 1, sidecar != 0 ? "txt" : "gci");
}

void portCrashSafeStatusPath(char* out, size_t size, const char* gameId) {
    snprintf(out, size, "%s/crashsafe_%s.txt", portSettingsUserPath(), gameId);
}

}  // extern "C"
