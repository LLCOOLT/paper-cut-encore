#include "move_files.h"

#include <stdio.h>
#include <stdlib.h>

#include <algorithm>
#include <fstream>
#include <vector>

namespace pce {
namespace switch_saves {

const char MOVE_NOTE[] = "move_from.txt";

namespace {

namespace stdfs = std::filesystem;

// First the other folder's files are copied beside those here, into STAGED, and those here into a backup. READY says that both are
// whole: from then on the staged files only change their names, one after the other, which can be gone on with at any time.
const char STAGED[] = "move_staged";
const char READY[] = "move_ready.txt";
const char UNFINISHED[] = "unfinished_move";
const char LIBRARY[] = "library";  // (features/save_library)
const int TRIES = 3;
/** Not brought along: copies of copies, and what the program makes again by itself. */
const char* const LEFT[] = {"backups", "backups_import", "backups_gamecube", "cache", "shaders", "texture_dumps", "staging", "commit", "incoming", "logs", MOVE_NOTE, STAGED, READY};

void (*s_Step)() = nullptr;
void Step() {
    if (s_Step != nullptr) {
        s_Step();
    }
}

bool IsLeft(const stdfs::path& name) {
    return std::any_of(std::begin(LEFT), std::end(LEFT), [&](const char* left) { return name == left; });
}

/** The files below the folder, by their paths in it. False: it can't be read to its end. */
bool List(const stdfs::path& folder, const stdfs::path& below, std::vector<stdfs::path>* files) {
    std::error_code error;
    for (stdfs::directory_iterator it(folder / below, error), end; !error && it != end; it.increment(error)) {
        const stdfs::path name = below / it->path().filename();
        if (below.empty() && IsLeft(name)) {
            continue;
        }
        std::error_code ignored;
        if (it->is_directory(ignored)) {
            if (!List(folder, name, files)) {
                return false;
            }
        } else if (it->is_regular_file(ignored)) {
            files->push_back(name);
        }
    }
    return !error;
}

bool CopyFiles(const stdfs::path& from, const stdfs::path& to, const std::vector<stdfs::path>& files) {
    std::error_code error;
    Step();
    stdfs::create_directories(to, error);
    for (const stdfs::path& file : files) {
        Step();
        stdfs::create_directories((to / file).parent_path(), error);
        if (!stdfs::copy_file(from / file, to / file, stdfs::copy_options::overwrite_existing, error) || error) {
            return false;
        }
    }
    return !error;
}

/** Another name until it is whole. */
bool WriteText(const stdfs::path& file, const std::string& text) {
    const stdfs::path unfinished = file.u8string() + ".new";
    std::ofstream stream(stdfs::u8path(unfinished.u8string()), std::ios::binary);
    stream << text;
    stream.close();
    std::error_code error;
    if (!stream.good()) {
        return false;
    }
    Step();
    stdfs::rename(unfinished, file, error);
    return !error;
}

void Remove(const stdfs::path& path) {
    Step();
    std::error_code error;
    stdfs::remove_all(path, error);
}

/** When an entry of the save library was last played ("2027-01-31 ..."), which its text file says. */
std::string GetEntryTime(const stdfs::path& entry) {
    std::ifstream file(entry / "info.txt", std::ios::binary);
    for (std::string line; std::getline(file, line);) {
        if (line.compare(0, 4, "time") == 0) {
            const size_t begin = line.find_first_of("0123456789");
            return begin != std::string::npos ? line.substr(begin) : "";
        }
    }
    return "";
}

/** The library is put together: an entry that was played on since the copy was made keeps what is here. */
bool StaysHere(const stdfs::path& here, const stdfs::path& from, const stdfs::path& file) {
    auto part = file.begin();
    if (*part != LIBRARY || ++part == file.end()) {
        return false;
    }
    const stdfs::path entry = stdfs::path(LIBRARY) / *part;
    std::error_code error;
    return stdfs::exists(here / entry / "info.txt", error) && GetEntryTime(here / entry) > GetEntryTime(from / entry);
}

MoveResult GiveUp(const stdfs::path& here, MoveResult result) {
    Remove(here / MOVE_NOTE);
    Remove(here / STAGED);
    Remove(here / "backups" / UNFINISHED);
    return result;
}

}  // namespace

bool IsSaveFolder(const stdfs::path& folder) {
    std::error_code error;
    if (stdfs::is_regular_file(folder / "paper_cut" / "settings.txt", error)) {
        return true;
    }
    for (const char* const name : {"data00_0.bin", "data00_1.bin", "data00_2.bin", "data00_3.bin"}) {
        if (stdfs::is_regular_file(folder / "data" / name, error)) {
            return true;
        }
    }
    return false;
}

bool NoteMove(const stdfs::path& here, const stdfs::path& from) { return WriteText(here / MOVE_NOTE, from.u8string() + "\n"); }

MoveResult FinishMove(const stdfs::path& here, const std::string& backup, void (*step)()) {
    s_Step = step;
    std::error_code error;
    const stdfs::path staged = here / STAGED;
    if (!stdfs::exists(here / READY, error)) {
        std::ifstream note(here / MOVE_NOTE, std::ios::binary);
        std::string folder, tries;
        if (!std::getline(note, folder)) {
            return MOVE_NOTHING;
        }
        std::getline(note, tries);
        note.close();
        if (!folder.empty() && folder.back() == '\r') {
            folder.pop_back();
        }
        const stdfs::path from = stdfs::u8path(folder);
        if (!IsSaveFolder(from) || stdfs::equivalent(from, here, error)) {
            return GiveUp(here, MOVE_NO_FOLDER);
        }
        // A start that always ends in here mustn't fail for ever.
        const int count = atoi(tries.c_str());
        if (count >= TRIES || !WriteText(here / MOVE_NOTE, folder + "\n" + std::to_string(count + 1) + "\n")) {
            return GiveUp(here, MOVE_NOT_COPIED);
        }
        std::vector<stdfs::path> theirs, own;
        if (!List(from, {}, &theirs) || !List(here, {}, &own)) {
            return GiveUp(here, MOVE_NOT_COPIED);
        }
        theirs.erase(std::remove_if(theirs.begin(), theirs.end(), [&](const stdfs::path& file) { return StaysHere(here, from, file); }), theirs.end());
        const stdfs::path unfinished = here / "backups" / UNFINISHED;
        Remove(staged);
        Remove(unfinished);
        if (!CopyFiles(from, staged, theirs) || !CopyFiles(here, unfinished, own)) {
            return GiveUp(here, MOVE_NOT_COPIED);
        }
        Step();
        stdfs::rename(unfinished, here / "backups" / stdfs::u8path(backup), error);
        if (error || !WriteText(here / READY, backup + "\n")) {
            return GiveUp(here, MOVE_NOT_COPIED);
        }
    }
    std::vector<stdfs::path> files;
    if (stdfs::exists(staged, error) && !List(staged, {}, &files)) {
        return MOVE_GOES_ON;
    }
    bool isWhole = true;
    for (const stdfs::path& file : files) {
        Step();
        stdfs::create_directories((here / file).parent_path(), error);
        stdfs::rename(staged / file, here / file, error);
        isWhole = isWhole && !error;
    }
    if (!isWhole) {
        return MOVE_GOES_ON;
    }
    // READY goes last: without it the note would begin all over again.
    Remove(here / MOVE_NOTE);
    Remove(staged);
    Remove(here / READY);
    return MOVE_DONE;
}

}  // namespace switch_saves
}  // namespace pce
