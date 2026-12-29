#include "backups.h"

#include <stdio.h>
#include <string.h>
#include <time.h>

#include <algorithm>
#include <fstream>
#include <iterator>
#include <string>
#include <vector>

#include "../framework/package.h"
#include "../shared/save_files.h"
#include "../shared/shared.h"
#include "../shared/title_pages.h"
#include "../switch_saves/older_folder.h"
#include "encore/save_code.h"
#include "encore/version.h"
#include "port/restart.h"
#include "port/settings.h"
#include "save/manager.h"

namespace pce {
namespace backups {
namespace {

namespace stdfs = std::filesystem;
using shared::GetText;

const uintmax_t SAVE_BYTES_MAX = 16 << 20;  // (one has about a megabyte at most)

stdfs::path GetFolder() { return shared::GetSaveFolder() / "backups"; }

/** The backups there are, the newest first: their names are times. */
std::vector<std::string> GetBackups() {
    std::vector<std::string> names;
    std::error_code error;
    for (stdfs::directory_iterator it(GetFolder(), error); !error && it != stdfs::directory_iterator(); it.increment(error)) {
        std::error_code ignored;
        if (stdfs::is_directory(it->path() / "data", ignored)) {
            names.push_back(it->path().filename().u8string());
        }
    }
    std::sort(names.rbegin(), names.rend());
    return names;
}

/** Everything comes back as the program starts again: what is in memory now would be written over it. */
void Restore(const std::string& name) {
    shared::CloseAllPages();
    if (!switch_saves::TakeAtNextStart(GetFolder() / stdfs::u8path(name))) {
        shared::OpenText(GetText("BACKUPS_FAILED"));
        return;
    }
    if (portRestartSupported() != 0) {
        portRestartRequest(0);  // (0: not back to the place where Mario stands now)
    } else {
        shared::OpenText(GetText("BACKUPS_DONE"));
    }
}

/**
 * What a backup of everything takes along beside the saves: all that is the player's and can't be made again. Not his music,
 * mods and pictures, which are his own files and can be very many, nor the copies made by other pages.
 */
const char* const KEPT_FOLDERS[] = {"library", "file_backups", "file_settings", "stickers", "scrapbook", "postcards", "runs", "mod_data"};
/** Of Paper Cut's folder everything but these. */
const char* const LEFT_OF_PAPER_CUT[] = {"videos", "photos", "textures", "cache", "shaders", "coop_backups"};

const char BY_ITSELF[] = " (auto)";
const size_t KEPT_BY_THEMSELVES = 10;

/** Of those that were made before something was replaced, the newest few are enough. */
void DropOldest() {
    size_t count = 0;
    for (const std::string& name : GetBackups()) {
        const bool isByItself = name.size() > strlen(BY_ITSELF) && name.compare(name.size() - strlen(BY_ITSELF), strlen(BY_ITSELF), BY_ITSELF) == 0;
        if (isByItself && ++count > KEPT_BY_THEMSELVES) {
            std::error_code error;
            stdfs::remove_all(GetFolder() / stdfs::u8path(name), error);
            fprintf(stderr, "[backups] %s is dropped, there are newer ones\n", name.c_str());
        }
    }
}

/** A folder with all in it but `left`. One that isn't there is no error. */
void CopyFolder(const stdfs::path& from, const stdfs::path& to, const std::vector<std::string>& left, std::error_code& error) {
    std::error_code none;
    if (error || !stdfs::is_directory(from, none)) {
        return;
    }
    stdfs::create_directories(to, error);
    for (stdfs::directory_iterator it(from, error); !error && it != stdfs::directory_iterator(); it.increment(error)) {
        if (std::find(left.begin(), left.end(), it->path().filename().u8string()) == left.end()) {
            stdfs::copy(it->path(), to / it->path().filename(), stdfs::copy_options::recursive | stdfs::copy_options::overwrite_existing, error);
            if (error) {
                break;
            }
        }
    }
}

void OpenQuestion(const std::string& name) {
    shared::Page page;
    page.text = [name] { return GetText("BACKUPS_ASK", {features::ToWide(name)}); };
    page.rows = [name] {
        return std::vector<shared::Row>{{GetText("BACKUPS_YES"), [name] { Restore(name); }}};
    };
    shared::OpenPage(page);
}

/** A new version of the program begins with a copy of all there is, so that there is a way back (Paper Cut: core/settings/features/app_move.cpp). */
void KeepAtUpdate() {
    static bool s_IsDone = false;
    if (s_IsDone || !shared::IsTitleUp() || IsGameSaving()) {
        return;
    }
    s_IsDone = true;
    const stdfs::path file = shared::GetSaveFolder() / "backup_version.txt";
    const std::vector<std::string> before = shared::ReadLines(file);
    if (!before.empty() && before[0] == PCE_VERSION) {
        return;
    }
    bool hasSave = false;
    for (int slot = 0; slot < 4; slot++) {
        std::error_code none;
        hasSave = hasSave || stdfs::exists(shared::GetSaveFile(slot), none);
    }
    if (hasSave) {
        const std::string name = MakeBackup(true);
        if (name.empty()) {
            return;  // (tried again at the next start)
        }
        std::error_code error;
        stdfs::rename(GetFolder() / stdfs::u8path(name), GetFolder() / stdfs::u8path(name + BY_ITSELF), error);
        DropOldest();
    }
    shared::WriteLines(file, {PCE_VERSION});
}
shared::EachFrame s_AtUpdate(KeepAtUpdate);

}  // namespace

void Make() { shared::ShowNotice(GetText(IsGameSaving() || MakeBackup(true).empty() ? "BACKUPS_NOT_MADE" : "BACKUPS_MADE")); }

void OpenList() {
    if (GetBackups().empty()) {
        shared::OpenText(GetText("BACKUPS_NONE"));
        return;
    }
    shared::Page page;
    page.text = [] { return GetText("BACKUPS_LIST"); };
    page.rows = [] {
        std::vector<shared::Row> rows;
        for (const std::string& name : GetBackups()) {
            rows.push_back({features::ToWide(name), [name] { OpenQuestion(name); }});
        }
        return rows;
    };
    shared::OpenPage(page);
}

bool IsGameSaving() { return save::g_Manager == nullptr || !save::g_Manager->m_Storage->m_Tasks->isIdle(); }

std::string GetTimeName() {
    const time_t now = time(nullptr);
    char name[32];
    // No ':': Windows has no such file names.
    strftime(name, sizeof(name), "%Y-%m-%d %H.%M.%S", localtime(&now));
    return name;
}

bool IsWholeSave(const std::vector<uint8_t>& bytes) { return !save::DecodeFile(bytes).empty(); }

bool IsSaveFile(const stdfs::path& file) {
    const std::string name = file.filename().u8string();
    std::error_code error;
    if (name.size() != 12 || name.compare(0, 7, "data00_") != 0 || name[7] < '0' || name[7] > '3' || name.compare(8, 4, ".bin") != 0 ||
        !stdfs::is_regular_file(file, error) || error || stdfs::file_size(file, error) > SAVE_BYTES_MAX || error) {
        return false;
    }
    std::ifstream stream(file, std::ios::binary);
    return IsWholeSave(std::vector<uint8_t>((std::istreambuf_iterator<char>(stream)), std::istreambuf_iterator<char>()));
}

std::string MakeBackup(bool isWhole) {
    if (IsGameSaving()) {
        return "";
    }
    const stdfs::path root = shared::GetSaveFolder();
    const std::string end = isWhole ? "" : BY_ITSELF;
    std::string name = GetTimeName() + end;
    std::error_code error;
    for (int i = 2; stdfs::exists(GetFolder() / stdfs::u8path(name), error); i++) {
        name = GetTimeName() + " (" + std::to_string(i) + ")" + end;
    }
    // Under another name until it is whole, so that the list never shows half a backup.
    const stdfs::path unfinished = GetFolder() / "unfinished";
    stdfs::remove_all(unfinished, error);
    stdfs::create_directories(unfinished, error);
    if (!error) {
        stdfs::copy(root / "data", unfinished / "data", stdfs::copy_options::recursive, error);
    }
    for (stdfs::directory_iterator it(root, error); !error && it != stdfs::directory_iterator(); it.increment(error)) {
        std::error_code ignored;
        if (it->is_regular_file(ignored) && it->path().extension() == ".txt") {
            stdfs::copy_file(it->path(), unfinished / it->path().filename(), error);
            if (error) {
                break;
            }
        }
    }
    if (isWhole) {
        portSettingsSave();  // (what was changed a moment ago is in the file too)
        for (const char* const folder : KEPT_FOLDERS) {
            CopyFolder(root / folder, unfinished / folder, {}, error);
        }
        CopyFolder(root / "paper_cut", unfinished / "paper_cut", {std::begin(LEFT_OF_PAPER_CUT), std::end(LEFT_OF_PAPER_CUT)}, error);
    }
    if (!error) {
        stdfs::rename(unfinished, GetFolder() / stdfs::u8path(name), error);
    }
    if (!error && !isWhole) {
        DropOldest();
    }
    fprintf(stderr, "[backups] %s: %s\n", name.c_str(), error ? error.message().c_str() : "made");
    return error ? "" : name;
}

bool ReplaceSaves(const stdfs::path& from, bool keepsOthers) {
    // A folder called "commit" is a finished save that the save layer (sdk/src/fs/host_mount.cpp) puts in the place of
    // "data" when the saves are opened next. So the change is whole or doesn't happen, even if the power goes.
    const stdfs::path root = shared::GetSaveFolder();
    const stdfs::path copy = root / "commit.tmp", commit = root / "commit";
    std::error_code error;
    if (IsGameSaving() || stdfs::exists(commit, error) || error) {
        return false;
    }
    stdfs::remove_all(copy, error);
    stdfs::create_directories(copy, error);
    if (!error && keepsOthers && stdfs::exists(root / "data", error)) {
        stdfs::copy(root / "data", copy, stdfs::copy_options::recursive, error);
    }
    if (!error) {
        stdfs::copy(from, copy, stdfs::copy_options::recursive | stdfs::copy_options::overwrite_existing, error);
    }
    if (!error) {
        stdfs::rename(copy, commit, error);
    }
    if (error) {
        fprintf(stderr, "[backups] the saves can't be replaced: %s\n", error.message().c_str());
        std::error_code ignored;
        stdfs::remove_all(copy, ignored);
    }
    return !error;
}

bool ReplaceSave(const stdfs::path& file, int slot) {
    // A folder with the save alone, under the name that the game has for the place.
    const stdfs::path folder = shared::GetSaveFolder() / "incoming";
    std::error_code error;
    stdfs::remove_all(folder, error);
    stdfs::create_directories(folder, error);
    if (!error) {
        stdfs::copy_file(file, folder / shared::GetSaveFile(slot).filename(), error);
    }
    // (a damaged one must not take the place of a good one)
    const bool isDone = !error && IsSaveFile(folder / shared::GetSaveFile(slot).filename()) && ReplaceSaves(folder, true);
    stdfs::remove_all(folder, error);
    return isDone;
}

}  // namespace backups
}  // namespace pce
