#include "save_files.h"

#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include <fstream>
#include <iterator>
#include <vector>

#include "nn/os/os_Thread.h"
#include "pouch/pouch.h"
#include "save/data/pouch.h"
#include "save/manager.h"
#include "scene/manager.h"
#include "shared.h"

namespace pce {
namespace shared {
namespace {

namespace stdfs = std::filesystem;
typedef void (*SavedFunction)(int slot, const std::string& before);
typedef void (*LoadedFunction)(int slot);

/** Filled by constructors all over the program, so they are made when they are first asked for. */
std::vector<SavedFunction>& GetSavedFunctions() {
    static std::vector<SavedFunction> s_Functions;
    return s_Functions;
}
std::vector<LoadedFunction>& GetLoadedFunctions() {
    static std::vector<LoadedFunction> s_Functions;
    return s_Functions;
}

/** The file list has ended and the game begins with one of its files (scene/scenes/c_load.cpp). */
bool IsLoading() {
    const scene::Manager* manager = scene::g_Manager;
    return manager != nullptr && manager->m_ChangeRequest && manager->m_CurrentEntry != nullptr &&
           strcmp(*reinterpret_cast<const char* const*>(manager->m_CurrentEntry), "C_Load") == 0 &&
           strcmp(manager->m_NextLabel, "*マップチェンジ") == 0 && pouch::g_PouchData->startMode == pouch::START_LOAD_GAME;
}

void Update() {
    static std::string s_Mark;  // of the save that was last seen
    static int s_Slot = -1;
    if (IsLoading()) {
        // The list of files has just told the save thread to write the player's file into memory (LOAD_STEP_CONTINUE).
        // Nobody may change it before that is done.
        while (IsSaving()) {
            nn::os::SleepThread(nn::TimeSpan::FromMilliSeconds(1));
        }
        for (LoadedFunction loaded : GetLoadedFunctions()) {
            loaded(GetSlot());
        }
        s_Slot = -1;
        return;
    }
    if (!IsInGame()) {
        s_Slot = -1;
        return;
    }
    // Looked at twice a second, and right after a save was written: what is noted beside it must not be missing when the
    // program ends in that moment.
    static int s_Frames = 0;
    if (IsSaving()) {
        s_Frames = 30;
        return;
    }
    if (++s_Frames < 30) {
        return;
    }
    s_Frames = 0;
    static stdfs::file_time_type s_Time;
    const int slot = GetSlot();
    std::error_code error;
    const stdfs::file_time_type time = stdfs::last_write_time(GetSaveFile(slot), error);
    if (slot == s_Slot && (error || time == s_Time)) {
        return;
    }
    s_Time = time;
    const std::string mark = GetSaveMark(slot);
    const bool isSaved = slot == s_Slot && !mark.empty() && mark != s_Mark;
    const std::string before = s_Mark;
    s_Slot = slot;
    s_Mark = mark;
    if (isSaved) {
        for (SavedFunction saved : GetSavedFunctions()) {
            saved(slot, before);
        }
    }
}

EachFrame s_EachFrame(Update);

}  // namespace

WhenSaved::WhenSaved(SavedFunction saved) { GetSavedFunctions().push_back(saved); }
WhenLoaded::WhenLoaded(LoadedFunction loaded) { GetLoadedFunctions().push_back(loaded); }

int GetSlot() { return save::g_Manager != nullptr ? save::g_Manager->m_Pouch->m_Slot : 0; }

stdfs::path GetSaveFile(int slot) { return GetSaveFolder() / "data" / ("data00_" + std::to_string(slot) + ".bin"); }

std::string GetSaveMark(int slot) { return GetFileMark(GetSaveFile(slot)); }

std::string GetFileMark(const stdfs::path& path) {
    std::ifstream file(path, std::ios::binary);
    if (!file) {
        return "";
    }
    // FNV-1a. The time of the last save is in the file, so two saves are never the same.
    uint64_t hash = 0xcbf29ce484222325;
    size_t size = 0;
    for (std::istreambuf_iterator<char> it(file), end; it != end; ++it, size++) {
        hash = (hash ^ static_cast<unsigned char>(*it)) * 0x100000001b3;
    }
    char mark[32];
    snprintf(mark, sizeof(mark), "%016llx", static_cast<unsigned long long>(hash));
    return size > 0 ? mark : "";
}

bool IsSaving() { return save::g_Manager == nullptr || !save::g_Manager->m_Storage->m_Tasks->isIdle(); }

}  // namespace shared
}  // namespace pce
