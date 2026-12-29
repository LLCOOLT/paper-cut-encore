// What features keep beside a save file goes with it. The game copies and erases its files by their number in the list, and
// the notes about a file (its rooms for fast travel, stickers, marks, statistics..) are kept by that number too: a copy takes
// them along, and a new game begins without those of the file that was in its place. An erased file's own records are put
// kept for its last save, which can come back (Paper Cut: portCardExtraCopy and portCardExtraErase in src/manager/cardmgr.c).
#include "records.h"

#include <ctype.h>
#include <stdio.h>
#include <string.h>

#include <algorithm>
#include <filesystem>
#include <string>
#include <vector>

#include "../linked_cartridge/active.h"
#include "../mode_kit/kit.h"
#include "../paper_cut/linked_members.h"
#include "../paper_cut/world_file_run.h"
#include "../shared/save_files.h"
#include "../shared/shared.h"
#include "pouch/pouch.h"
#include "scene/manager.h"

extern "C" const char* portPracticeUserDir(void);
extern "C" void portStatsSave(void);

namespace pce {
namespace file_records {
namespace {

namespace stdfs = std::filesystem;

const int FILES = 4;

/** The files whose lines begin with the number of the save file, counted from `first`. */
const struct {
    const char* name;
    int first;
} LINES[] = {
    {"travel.txt", 1},           {"area_ways.txt", 1},          {"pit_return.txt", 1},
    {"paper_cut-exits.txt", 0},  {"explore_aids-ways.txt", 0},  {"who_speaks-heard.txt", 0},
    {"inn_chats.txt", 0},
};

/** The files (and folders) of one save file each; %d is its number, counted from `first`. Paper Cut's own are in its folder. */
const struct {
    const char* name;
    int first;
    bool isPaperCuts;
} WHOLE[] = {
    {"stickers/file%d.txt", 1, false},
    {"scrapbook/file%d", 1, false},  // a folder: its pictures
    {"postcards/file%d", 1, false},
    {"adventure_%d.txt", 0, false},
    {"chapter_bookmark_%d.txt", 0, false},
    {"Achievements/NXTE01/file%d.txt", 1, true},
    {"Stats/NXTE01/file%d.txt", 1, true},
    {"gameplus_nx_file%d.txt", 1, true},
};

/** The number a line begins with, and what comes after it; -1 for a line without one. */
int ReadNumber(const std::string& line, std::string* rest) {
    size_t end = 0;
    while (end < line.size() && isdigit(static_cast<unsigned char>(line[end]))) {
        end++;
    }
    if (end == 0 || end > 3 || end >= line.size() || (line[end] != ' ' && line[end] != '\t')) {
        return -1;
    }
    *rest = line.substr(end);
    return atoi(line.c_str());
}

void MoveLines(int from, int to) {
    for (const auto& file : LINES) {
        const stdfs::path path = shared::GetSaveFolder() / file.name;
        std::vector<std::string> lines, copied;
        bool isChanged = false;
        for (const std::string& line : shared::ReadLines(path)) {
            std::string rest;
            const int number = ReadNumber(line, &rest);
            if (number == to + file.first) {
                isChanged = true;
                continue;
            }
            lines.push_back(line);
            if (from >= 0 && number == from + file.first) {
                copied.push_back(std::to_string(to + file.first) + rest);
            }
        }
        if (isChanged || !copied.empty()) {
            lines.insert(lines.end(), copied.begin(), copied.end());
            shared::WriteLines(path, lines);
        }
    }
}

stdfs::path GetWhole(size_t index, int slot) {
    char name[96];
    snprintf(name, sizeof(name), WHOLE[index].name, slot + WHOLE[index].first);
    return (WHOLE[index].isPaperCuts ? stdfs::u8path(portPracticeUserDir()) : shared::GetSaveFolder()) / name;
}

void MoveWhole(int from, int to) {
    for (size_t i = 0; i < sizeof(WHOLE) / sizeof(WHOLE[0]); i++) {
        const stdfs::path target = GetWhole(i, to);
        std::error_code error;
        if (stdfs::exists(target, error)) {
            stdfs::path aside = target;
            aside.replace_extension(".erased");
            stdfs::remove_all(aside, error);  // (a folder doesn't go over another one)
            stdfs::rename(target, aside, error);
        }
        if (from >= 0 && stdfs::exists(GetWhole(i, from), error)) {
            stdfs::create_directories(target.parent_path(), error);
            stdfs::copy(GetWhole(i, from), target, stdfs::copy_options::recursive | stdfs::copy_options::overwrite_existing, error);
        }
    }
}

/** The counts of features/curtain_call, "wrapped.FILE.GAME.COUNT": the file in this place counts as another game from now on. */
void MoveCounts(int from, int to) {
    const std::string target = "wrapped." + std::to_string(to);
    std::vector<std::pair<std::string, int>> numbers = {{target + ".game", 1}};
    if (from >= 0) {
        const std::string source = "wrapped." + std::to_string(from);
        const std::string old = source + "." + std::to_string(modes::GetSavedNumber(source + ".game")) + ".";
        const std::string now = target + "." + std::to_string(modes::GetSavedNumber(target + ".game") + 1) + ".";
        for (const std::string& line : shared::ReadLines(shared::GetSaveFolder() / "modes.txt")) {
            const size_t split = line.find(" = ");
            if (split != std::string::npos && line.compare(0, old.size(), old) == 0) {
                const std::string key = line.substr(0, split);
                numbers.push_back({now + key.substr(old.size()), modes::GetSavedNumber(key)});
            }
        }
    }
    modes::AddNumbers(numbers);
}

/** The scenes seen in the file (features/skip_scenes/repeated.cpp), "scene.FILE.NAME". */
void MoveScenes(int from, int to) {
    std::vector<std::pair<std::string, int>> numbers;
    const std::string target = "scene." + std::to_string(to) + ".", source = "scene." + std::to_string(from) + ".";
    for (const std::string& line : shared::ReadLines(shared::GetSaveFolder() / "modes.txt")) {
        const std::string key = line.substr(0, line.find(" = "));
        if (key.compare(0, target.size(), target) == 0) {
            numbers.push_back({key, -modes::GetSavedNumber(key)});
        } else if (from >= 0 && key.compare(0, source.size(), source) == 0) {
            numbers.push_back({target + key.substr(source.size()), modes::GetSavedNumber(key)});
        }
    }
    modes::AddNumbers(numbers);
}

int s_SettingsFrom = -1, s_SettingsTo = -1;  // a copy that the save thread still writes

/** The options kept with the save (features/file_settings) are found by its content, which the copy has once it is written. */
void CopySettings() {
    if (s_SettingsTo < 0 || shared::IsSaving()) {
        return;
    }
    const stdfs::path folder = shared::GetSaveFolder() / "file_settings";
    const std::string from = shared::GetSaveMark(s_SettingsFrom), to = shared::GetSaveMark(s_SettingsTo);
    s_SettingsTo = -1;
    pce_CopyFileRun(from, to);
    std::error_code error;
    if (!from.empty() && !to.empty() && from != to && stdfs::exists(folder / (from + ".txt"), error)) {
        stdfs::copy_file(folder / (from + ".txt"), folder / (to + ".txt"), stdfs::copy_options::overwrite_existing, error);
    }
}

// ---------------------------------------------------------------------------------------------------------------------
// Kept places. The records of a save that isn't one of the four now have a number of their own, above those of the
// files: "kept_records.txt" has a line for each, the number and the save's mark.
// ---------------------------------------------------------------------------------------------------------------------

const int KEPT_FIRST = 10, KEPT_END = 990;  // (ReadNumber takes three digits)

stdfs::path GetKeptList() { return shared::GetSaveFolder() / "kept_records.txt"; }

/** The number for the save with this mark; -1: nothing was kept for it. With `isNew` it gets one. */
int FindKept(const std::string& mark, bool isNew) {
    std::vector<std::string> lines = shared::ReadLines(GetKeptList());
    int next = KEPT_FIRST, oldest = -1;  // (the lines are in the order of time)
    for (const std::string& line : lines) {
        std::string rest;
        const int number = ReadNumber(line, &rest);
        if (number >= KEPT_FIRST && rest == " " + mark) {
            return number;
        }
        oldest = oldest < 0 ? number : oldest;
        next = std::max(next, number + 1);
    }
    if (!isNew || mark.empty()) {
        return -1;
    }
    if (next >= KEPT_END) {
        if (oldest < KEPT_FIRST) {
            return -1;
        }
        next = oldest;  // hundreds of saves ago
        lines.erase(lines.begin());
    }
    lines.push_back(std::to_string(next) + " " + mark);
    return shared::WriteLines(GetKeptList(), lines) ? next : -1;
}

bool IsPlace(int number) { return number >= 0 && (number < FILES || (number >= KEPT_FIRST && number < KEPT_END)); }

/** The place `to` has the file of the place `from` from now on, or none of the old ones for -1. */
void Replace(int from, int to) {
    if (!IsPlace(to) || (from >= 0 && !IsPlace(from)) || from == to) {
        return;
    }
    portStatsSave();
    MoveLines(from, to);
    MoveWhole(from, to);
    MoveCounts(from, to);
    MoveScenes(from, to);
    linked_cartridge::MoveRowfClaims(from, to);
    if (to < FILES) {
        s_SettingsFrom = from;
        s_SettingsTo = from >= 0 && from < FILES ? to : -1;
    }
    if (from >= 0) {
        linked::CopyOldKept(from, to);
        fprintf(stderr, "[files] what is kept beside file %d is file %d's too\n", from + 1, to + 1);
    } else {
        fprintf(stderr, "[files] nothing is kept beside file %d any more\n", to + 1);
    }
}

// Saves that come into a place which is being played: its records are still written until the title screen is there.
struct Change {
    int slot;
    std::string old, mark;  // of the save that goes and of the one that comes
};
std::vector<Change> s_Changes;

void Make(const Change& change) {
    if (!change.old.empty()) {
        Replace(change.slot, FindKept(change.old, true));
    }
    const int kept = FindKept(change.mark, false);
    fprintf(stderr, "[files] another save comes into file %d, %s\n", change.slot + 1, kept < 0 ? "without records" : "with those kept for it");
    Replace(kept, change.slot);
}

/** A new game begins in a place of the list (scene/scenes/c_load.cpp). */
bool IsNewGameBeginning() {
    const scene::Manager* manager = scene::g_Manager;
    return manager != nullptr && manager->m_ChangeRequest && manager->m_CurrentEntry != nullptr &&
           strcmp(*reinterpret_cast<const char* const*>(manager->m_CurrentEntry), "C_Load") == 0 &&
           pouch::g_PouchData->startMode == pouch::START_NEW_GAME;
}

shared::EachFrame s_Frame([] {
    static bool s_WasBeginning = false;
    const bool isBeginning = IsNewGameBeginning();
    if (isBeginning && !s_WasBeginning) {
        SetAside(shared::GetSlot(), shared::GetSaveMark(shared::GetSlot()));  // (the library can bring the old one back)
        linked::BeginFile();
    }
    s_WasBeginning = isBeginning;
    if (!s_Changes.empty() && !shared::IsInGame()) {
        for (const Change& change : s_Changes) {
            Make(change);
        }
        s_Changes.clear();
    }
    CopySettings();
});

}  // namespace

void SetAside(int slot, const std::string& mark) {
    if (!mark.empty()) {
        Replace(slot, FindKept(mark, true));
    }
    Replace(-1, slot);
}

void PutBack(int slot, const std::string& mark) {
    const int kept = FindKept(mark, false);
    if (kept >= 0) {
        Replace(kept, slot);
    }
}

void Keep(int slot) {
    const std::string mark = shared::GetSaveMark(slot);
    if (!mark.empty()) {
        Replace(slot, FindKept(mark, true));
    }
}

void ComeIn(int slot, const stdfs::path& file, bool isSameGame) {
    const Change change = {slot, shared::GetSaveMark(slot), shared::GetFileMark(file)};
    // (the same game too, when its records of that time are there: an older save comes back over one from elsewhere)
    if (slot < 0 || slot >= FILES || change.mark.empty() || change.mark == change.old || (isSameGame && FindKept(change.mark, false) < 0)) {
        return;
    }
    if (shared::IsInGame()) {
        s_Changes.push_back(change);
    } else {
        Make(change);
    }
}

void ComeInFrom(const stdfs::path& folder) {
    for (int slot = 0; slot < FILES; slot++) {
        ComeIn(slot, folder / shared::GetSaveFile(slot).filename());
    }
}

}  // namespace file_records
}  // namespace pce

void pce_FileReplaced(s32 slot, s32 from) {
    using namespace pce;
    if (slot < 0 || slot >= file_records::FILES || slot == from) {
        return;
    }
    file_records::SetAside(slot, shared::GetSaveMark(slot));  // (its save can come back from the library or a dated copy)
    if (from >= 0) {
        file_records::Replace(from, slot);
    }
}
