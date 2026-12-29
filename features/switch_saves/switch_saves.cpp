// Saves of the game from a Switch or an emulator. They have the same files as this version's own ("data00_0.bin" to
// "data00_3.bin", one for each file of the title screen), so they are only copied.
#include <algorithm>
#include <filesystem>
#include <string>
#include <vector>

#include "../backups/backups.h"
#include "../file_records/records.h"
#include "../framework/package.h"
#include "../paper_cut/comfort_saves.h"
#include "../shared/desktop.h"
#include "../shared/shared.h"
#include "../shared/title_pages.h"

namespace pce {
namespace switch_saves {
namespace {

namespace stdfs = std::filesystem;
using shared::GetText;

/** A folder with saves in it. */
struct Place {
    stdfs::path folder;
    int count = 0;
    stdfs::file_time_type time = stdfs::file_time_type::min();  // of its newest save
};

enum Question { QUESTION_NONE, QUESTION_IN, QUESTION_OUT };
Question s_Question = QUESTION_NONE;  // what the folder window that is open was opened for

std::string ToUtf8(const std::string& label) { return stdfs::path(GetText(label)).u8string(); }

// An emulator keeps the saves of a game some folders down, so the folders in the chosen one are searched too. Not
// without an end: the player may have chosen a whole drive.
const int DEPTH_MAX = 6;
const int FOLDERS_MAX = 5000;

void FindPlaces(const stdfs::path& folder, int depth, int* left, std::vector<Place>* places) {
    if (depth > DEPTH_MAX || --*left < 0) {
        return;
    }
    Place place;
    place.folder = folder;
    std::vector<stdfs::path> folders;
    std::error_code error;
    for (stdfs::directory_iterator it(folder, stdfs::directory_options::skip_permission_denied, error);
         !error && it != stdfs::directory_iterator(); it.increment(error)) {
        std::error_code ignored;
        if (it->is_directory(ignored) && !it->is_symlink(ignored)) {
            folders.push_back(it->path());
        } else if (backups::IsSaveFile(it->path())) {
            place.count++;
            const stdfs::file_time_type time = it->last_write_time(ignored);
            place.time = ignored ? place.time : std::max(place.time, time);
        }
    }
    if (place.count > 0) {
        places->push_back(place);
    }
    for (const stdfs::path& next : folders) {
        FindPlaces(next, depth + 1, left, places);
    }
}

std::u16string GetCountText(int count) {
    return count == 1 ? GetText("SWITCH_SAVES_FILE") : GetText("SWITCH_SAVES_FILES", {features::ToWide(std::to_string(count))});
}

/** The last two folders of the path: an emulator's own names say little, and the whole path is too long for a line. */
std::u16string GetName(const stdfs::path& folder) {
    const stdfs::path name = folder.parent_path().filename() / folder.filename();
    return features::ToWide(name.generic_u8string());
}

void BringIn(const stdfs::path& folder) {
    shared::CloseAllPages();
    // Only the saves: the folder may hold anything else, and the game's own settings file belongs to this machine.
    const stdfs::path chosen = shared::GetSaveFolder() / "incoming";
    std::error_code error;
    stdfs::remove_all(chosen, error);
    stdfs::create_directories(chosen, error);
    for (stdfs::directory_iterator it(folder, error); !error && it != stdfs::directory_iterator(); it.increment(error)) {
        if (backups::IsSaveFile(it->path())) {
            stdfs::copy_file(it->path(), chosen / it->path().filename(), error);
            if (error) {
                break;
            }
        }
    }
    const bool isDone = !error && !backups::MakeBackup().empty() && backups::ReplaceSaves(chosen, true);
    if (isDone) {
        file_records::ComeInFrom(chosen);
    }
    stdfs::remove_all(chosen, error);
    if (isDone) {
        shared::GoToTitle();
    }
    shared::OpenText(GetText(isDone ? "SWITCH_SAVES_DONE_IN" : "SWITCH_SAVES_FAILED"));
}

void OpenPlace(const Place& place) {
    shared::Page page;
    page.text = [place] { return GetText("SWITCH_SAVES_ASK", {GetCountText(place.count), GetName(place.folder)}); };
    page.rows = [place] {
        return std::vector<shared::Row>{{GetText("SWITCH_SAVES_YES"), [place] { BringIn(place.folder); }}};
    };
    shared::OpenPage(page);
}

void OpenPlaces(const stdfs::path& folder) {
    std::vector<Place> places;
    int left = FOLDERS_MAX;
    FindPlaces(folder, 0, &left, &places);
    std::sort(places.begin(), places.end(), [](const Place& a, const Place& b) { return a.time > b.time; });
    if (places.empty()) {
        shared::OpenText(GetText("SWITCH_SAVES_NOT_FOUND"));
    } else if (places.size() == 1) {
        OpenPlace(places[0]);
    } else {
        shared::Page page;
        page.text = [] { return GetText("SWITCH_SAVES_WHICH"); };
        page.rows = [places] {
            std::vector<shared::Row> rows;
            for (const Place& place : places) {
                rows.push_back({GetName(place.folder) + u": " + GetCountText(place.count), [place] { OpenPlace(place); }});
            }
            return rows;
        };
        shared::OpenPage(page);
    }
}

void HandOut(const stdfs::path& folder) {
    // A folder of its own, so that nothing that is there is written over.
    const std::string name = "Paper Cut Encore " + backups::GetTimeName();
    std::error_code error;
    const stdfs::path data = stdfs::weakly_canonical(shared::GetSaveFolder() / "data", error);
    // Into the saves themselves the copy would have no end.
    for (stdfs::path place = stdfs::weakly_canonical(folder, error); !error; place = place.parent_path()) {
        if (place == data) {
            error = std::make_error_code(std::errc::invalid_argument);
        }
        if (place == place.parent_path()) {
            break;
        }
    }
    if (!error) {
        stdfs::copy(data, folder / name, stdfs::copy_options::recursive, error);
    }
    shared::OpenText(error ? GetText("SWITCH_SAVES_FAILED") : GetText("SWITCH_SAVES_DONE_OUT", {features::ToWide(name)}));
}

void Ask(Question question) {
    const char* title = question == QUESTION_IN ? "SWITCH_SAVES_WINDOW_IN" : "SWITCH_SAVES_WINDOW_OUT";
    if (!shared::CanChooseFolder()) {
        shared::OpenText(GetText("SWITCH_SAVES_WINDOW_NONE"));
    } else if (shared::StartFolderChoice(ToUtf8(title))) {
        s_Question = question;
    }
}

void Update() {
    if ((!shared::IsInGame() && !shared::IsTitleUp()) || s_Question == QUESTION_NONE) {
        return;
    }
    std::string folder;
    if (backups::IsGameSaving() || !shared::TakeFolderChoice(&folder)) {
        return;
    }
    const Question question = s_Question;
    s_Question = QUESTION_NONE;
    if (!folder.empty()) {
        shared::Run([question, folder] { (question == QUESTION_IN ? OpenPlaces : HandOut)(stdfs::u8path(folder)); });
    }
}

shared::EachFrame s_EachFrame(Update);

}  // namespace

void AskBringIn() { Ask(QUESTION_IN); }
void AskHandOut() { Ask(QUESTION_OUT); }
}  // namespace switch_saves
}  // namespace pce
