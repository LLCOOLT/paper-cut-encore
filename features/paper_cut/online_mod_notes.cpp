// Which mods a file was saved with (Saves > Save files > Mod notes, extern/paper_cut/include/port/mod_notes.h): noted with
// each save, and told when a file is played with one of them missing. A save is known here by its mark, which every save
// has anew.
#include <filesystem>
#include <string>
#include <system_error>

#include "framework/mode.h"
#include "port/mod_notes.h"
#include "shared/save_files.h"

using namespace pce;

namespace {

shared::WhenSaved s_WhenSaved([](int slot, const std::string& before) {
    if (features::IsModeOn()) {
        return;
    }
    const std::string mark = shared::GetSaveMark(slot);
    portModNotesSaved(mark.c_str());
    if (!before.empty() && before != mark) {
        portModNotesForgotten(before.c_str());
    }
});

shared::WhenLoaded s_WhenLoaded([](int slot) { portModNotesLoaded(shared::GetSaveMark(slot).c_str()); });

}  // namespace

extern "C" const char* portSaveFilesSlotId(int slot) {
    // Asked in every frame while the page shows it, and to work a mark out the whole file is read.
    static std::string s_Marks[4];
    static std::filesystem::file_time_type s_Times[4];
    if (slot < 0 || slot >= 4) {
        return "";
    }
    std::error_code error;
    const std::filesystem::file_time_type time = std::filesystem::last_write_time(shared::GetSaveFile(slot), error);
    if (error) {
        s_Marks[slot].clear();
        s_Times[slot] = {};
    } else if (time != s_Times[slot]) {
        s_Marks[slot] = shared::GetSaveMark(slot);
        s_Times[slot] = time;
    }
    return s_Marks[slot].c_str();
}
