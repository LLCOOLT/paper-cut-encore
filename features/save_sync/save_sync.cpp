// The four save files kept the same as in a folder of the player's, which a sync service (OneDrive, Dropbox, iCloud Drive,
// Syncthing ...) carries to other computers.
//
// Which side has changed is told from what both had when they last were the same, never from the two dates:
//   only the save here has changed    it is put into the folder, after each save
//   only the one there has            it is brought here when the game starts, before a file can be loaded
//   both have, or it isn't known      nothing is written until the player has chosen one
// A save that is replaced on either side is first copied to where the backups of each file are (features/save_backups), so
// they can be put back from there.
#include <stdint.h>
#include <stdio.h>

#include <chrono>
#include <ctime>
#include <filesystem>
#include <map>
#include <set>
#include <string>
#include <vector>

#include "../backups/backups.h"
#include "../framework/kit.h"
#include "../framework/mode.h"
#include "../framework/package.h"
#include "../framework/settings.h"
#include "../shared/save_files.h"
#include "../shared/shared.h"
#include "pcc/file.h"
#include "pcc/saves.h"
#include "place.h"
#include "port/settings.h"

namespace pce {
namespace save_sync {
namespace {

namespace stdfs = std::filesystem;
using shared::GetText;
typedef std::vector<uint8_t> Bytes;

const int FILES = 4;
const uint64_t MAX_BYTES = 64 << 20;  // a larger file is no save

const char STATE_FILE[] = "sync_state.txt";  // "NUMBER MARK": what a file had when both sides were the same

std::u16string ToText(int number) { return features::ToWide(std::to_string(number)); }
std::string GetName(int slot) { return shared::GetSaveFile(slot).filename().u8string(); }

// ---------------------------------------------------------------------------------------------------------------------
// The folder, and what both sides had
// ---------------------------------------------------------------------------------------------------------------------

/** The folder the player chose on Paper Cut's page (Saves > Sync saves through a folder); empty: none. */
std::string GetFolder() {
#if defined(__APPLE__) || defined(__ANDROID__)
    return GetPlace();
#else
    return portCloudFolderName();
#endif
}

bool IsOn() { return portSettings()->cloudSync != 0 && portCloudAvailable() != 0; }

stdfs::path GetFileThere(int slot) { return stdfs::u8path(GetFolder()) / GetName(slot); }

std::map<int, std::string> ReadState() {
    std::map<int, std::string> state;
    for (const std::string& line : features::ReadLines(STATE_FILE)) {
        if (line.size() > 2 && line[0] >= '0' && line[0] < '0' + FILES && line[1] == ' ') {
            state[line[0] - '0'] = line.substr(2);
        }
    }
    return state;
}

void SetSame(int slot, const std::string& mark) {
    std::map<int, std::string> state = ReadState();
    state[slot] = mark;
    std::vector<std::string> lines;
    for (const auto& entry : state) {
        lines.push_back(std::to_string(entry.first) + " " + entry.second);
    }
    features::WriteLines(STATE_FILE, lines);
}

struct Side {
    bool isReadable = true;  // false: there is a file, but not a whole save, or it can't be read now
    Bytes bytes;
    std::string mark;  // empty: there is no file
};

Side ReadSide(const stdfs::path& file) {
    Side side;
    std::error_code error;
    const bool exists = stdfs::exists(file, error);
    if (error) {
        side.isReadable = false;
    } else if (exists) {
        // A service may still be writing it: then it is left for the next time.
        side.isReadable = pcc::ReadFile(file.u8string(), &side.bytes, MAX_BYTES) && backups::IsWholeSave(side.bytes);
    }
    if (side.isReadable && exists) {
        uint64_t hash = 0xcbf29ce484222325;  // FNV-1a
        for (const uint8_t byte : side.bytes) {
            hash = (hash ^ byte) * 0x100000001b3;
        }
        char mark[32];
        snprintf(mark, sizeof(mark), "%016llx", static_cast<unsigned long long>(hash));
        side.mark = mark;
    }
    return side;
}

enum What {
    WHAT_NOTHING,
    WHAT_BRING,
    WHAT_PUT,
    WHAT_ASK,
    WHAT_WAIT,  // one side can't be read now
};

What Compare(int slot, const Side& here, const Side& there) {
    if (!here.isReadable || !there.isReadable) {
        return WHAT_WAIT;
    }
    if (here.mark == there.mark) {
        return WHAT_NOTHING;
    }
    if (there.mark.empty()) {
        return WHAT_PUT;
    }
    if (here.mark.empty()) {
        return WHAT_BRING;
    }
    const std::map<int, std::string> state = ReadState();
    const auto same = state.find(slot);
    if (same == state.end() || (here.mark != same->second && there.mark != same->second)) {
        return WHAT_ASK;
    }
    return here.mark == same->second ? WHAT_BRING : WHAT_PUT;
}

/** Copies the save of a folder to the dated backups of its file. False: there is one, and no copy could be made. */
bool Keep(const stdfs::path& folder, int slot) {
    pcc::saves::Store::Options options;
    options.folder = folder.u8string();
    options.backups = (shared::GetSaveFolder() / "file_backups").u8string();
    options.keep = 0;  // takes none away: how many stay is for features/save_backups to say
    std::string why;
    const bool isKept = pcc::saves::Store(options).BackUp(GetName(slot), &why);
    if (!isKept) {
        fprintf(stderr, "[save sync] file %d can't be kept, so it stays: %s\n", slot + 1, why.c_str());
    }
    return isKept;
}

/** The options that are the file's own (features/file_settings) lie beside it; they go along with this one of its saves. */
void TakeSettings(int slot, const std::string& mark, bool isBringing) {
    stdfs::path here = shared::GetSaveFolder() / "file_settings" / (mark + ".txt"), there = GetFileThere(slot);
    there += ".settings.txt";
    const stdfs::path& from = isBringing ? there : here;
    std::error_code error;
    if (stdfs::exists(from, error)) {
        stdfs::create_directories(here.parent_path(), error);
        stdfs::copy_file(from, isBringing ? here : there, stdfs::copy_options::overwrite_existing, error);
    } else if (!isBringing) {
        stdfs::remove(there, error);  // (those of an earlier save)
    }
}

bool Put(int slot, const Side& here) {
    std::string why;
    const bool isDone = pcc::WriteFile(GetFileThere(slot).u8string(), here.bytes.data(), here.bytes.size(), pcc::SYNC, &why);
    fprintf(stderr, "[save sync] file %d %s\n", slot + 1, isDone ? "put into the folder" : ("not put into the folder: " + why).c_str());
    if (isDone) {
        SetSame(slot, here.mark);
        TakeSettings(slot, here.mark, false);
    }
    return isDone;
}

/** The saves of the folder take the place of those here, all in one step. */
bool Bring(const std::map<int, Side>& sides) {
    const stdfs::path incoming = shared::GetSaveFolder() / "incoming";
    std::error_code error;
    stdfs::remove_all(incoming, error);
    stdfs::create_directories(incoming, error);
    bool isDone = !error;
    for (const auto& entry : sides) {
        const Side& there = entry.second;
        isDone = isDone && Keep(shared::GetSaveFolder() / "data", entry.first) &&
                 pcc::WriteFile((incoming / GetName(entry.first)).u8string(), there.bytes.data(), there.bytes.size());
    }
    isDone = isDone && backups::ReplaceSaves(incoming, true);
    stdfs::remove_all(incoming, error);
    for (const auto& entry : sides) {
        fprintf(stderr, "[save sync] file %d %s\n", entry.first + 1, isDone ? "brought from the folder" : "not brought from the folder");
        if (isDone) {
            SetSame(entry.first, entry.second.mark);
            TakeSettings(entry.first, entry.second.mark, true);
        }
    }
    return isDone;
}

// ---------------------------------------------------------------------------------------------------------------------
// When
// ---------------------------------------------------------------------------------------------------------------------

std::set<int> s_Asks;  // the files the player has to choose for
int s_Brought = 0;     // to be told of once somebody can read it
bool s_IsWaiting = false;  // a save there isn't whole yet: the same

/** Whether saves were put in place that the game has not taken up yet: those in "data" are the old ones then. */
bool IsReplacing() {
    std::error_code error;
    return stdfs::exists(shared::GetSaveFolder() / "commit", error) || error;
}

/** At the start: what other computers have saved comes here. */
void BringAll() {
    std::map<int, Side> changed;
    for (int slot = 0; slot < FILES; slot++) {
        const Side here = ReadSide(shared::GetSaveFile(slot));
        const Side there = ReadSide(GetFileThere(slot));
        switch (Compare(slot, here, there)) {
        case WHAT_NOTHING:
            if (!here.mark.empty()) {
                SetSame(slot, here.mark);
                TakeSettings(slot, here.mark, false);  // (written a moment after the save, or changed since)
            }
            break;
        case WHAT_BRING:
            changed[slot] = there;
            break;
        case WHAT_PUT:
            Put(slot, here);  // saved while the folder couldn't be reached
            break;
        case WHAT_ASK:
            s_Asks.insert(slot);
            break;
        case WHAT_WAIT:
            fprintf(stderr, "[save sync] file %d can't be read on one side now\n", slot + 1);
            s_IsWaiting = true;
            break;
        }
    }
    if (!changed.empty() && Bring(changed)) {
        s_Brought = static_cast<int>(changed.size());
    }
}

/** After a save, and when the folder was chosen: what is here goes there. */
bool PutOne(int slot) {
    const Side here = ReadSide(shared::GetSaveFile(slot));
    const What what = Compare(slot, here, ReadSide(GetFileThere(slot)));
    if (what == WHAT_ASK) {
        s_Asks.insert(slot);
    }
    if (what == WHAT_NOTHING && !here.mark.empty()) {
        SetSame(slot, here.mark);
    }
    // A newer save that is only there waits for the next start: files in use aren't replaced unasked.
    return what == WHAT_PUT && Put(slot, here);
}

// ---------------------------------------------------------------------------------------------------------------------
// The questions
// ---------------------------------------------------------------------------------------------------------------------

std::u16string GetTime(const stdfs::path& file) {
    std::error_code error;
    const stdfs::file_time_type time = stdfs::last_write_time(file, error);
    if (error) {
        return u"?";
    }
    const auto age = std::chrono::duration_cast<std::chrono::seconds>(stdfs::file_time_type::clock::now() - time);
    const time_t moment = std::time(nullptr) - static_cast<time_t>(age.count());
    char text[32];
    strftime(text, sizeof(text), "%m-%d %H:%M", localtime(&moment));  // (a row has no room for the year)
    return features::ToWide(text);
}

void Choose(int slot, bool isTheirs) {
    features::CloseAllPages();
    // Read again: the page may have been open for long.
    const Side here = ReadSide(shared::GetSaveFile(slot));
    const Side there = ReadSide(GetFileThere(slot));
    bool isDone = !backups::IsGameSaving() && here.isReadable && there.isReadable;
    if (isDone && isTheirs) {
        isDone = !there.mark.empty() && Bring({{slot, there}});
    } else if (isDone) {
        isDone = !here.mark.empty() && Keep(stdfs::u8path(GetFolder()), slot) && Put(slot, here);
    }
    if (!isDone) {
        shared::OpenMessage(GetText("SAVE_SYNC_FAILED"));
    } else if (isTheirs) {
        // The game has the old save in memory, and would write it over the new one.
        shared::OpenText(GetText("SAVE_SYNC_DONE", {ToText(slot + 1)}));
        shared::GoToTitle();
    } else {
        shared::ShowNotice(GetText("SAVE_SYNC_PUT"));
    }
}

void OpenQuestion(int slot) {
    features::Page page;
    page.text = [slot] { return GetText("SAVE_SYNC_ASK", {ToText(slot + 1)}); };
    page.rows = [slot] {
        return std::vector<features::Page::Row>{
            {GetText("SAVE_SYNC_THIS", {GetTime(shared::GetSaveFile(slot))}), [slot] { Choose(slot, false); }},
            {GetText("SAVE_SYNC_THEIRS", {GetTime(GetFileThere(slot))}), [slot] { Choose(slot, true); }},
        };
    };
    features::OpenPage(page);
}

/** A folder was chosen, or sync was turned on with one. */
void StartWithFolder(bool isNew) {
    if (isNew) {
        // What was the same as in another folder says nothing about this one.
        features::WriteLines(STATE_FILE, {});
    }
    s_Asks.clear();
    for (int slot = 0; slot < FILES; slot++) {
        PutOne(slot);
    }
}

void Update() {
    static bool s_WasOn = false;
    static bool s_IsStarted = false;
    if (backups::IsGameSaving() || (s_IsStarted && !features::IsInGame())) {
        return;
    }
    const bool isOn = IsOn();
    static std::string s_Folder;
    if (!s_IsStarted) {
        // Before the list of files can be there: the title screen comes first.
        s_IsStarted = true;
        s_WasOn = isOn;
        s_Folder = GetFolder();
        if (isOn && !IsReplacing()) {
#if defined(__APPLE__) || defined(__ANDROID__)
            FetchPlace();
#endif
            BringAll();
        }
        return;
    }
    const std::string folder = GetFolder();
    if (isOn != s_WasOn || folder != s_Folder) {
        const bool isNew = folder != s_Folder;
        s_WasOn = isOn;
        s_Folder = folder;
        s_Asks.clear();
        std::error_code error;
        if (isOn && !stdfs::equivalent(stdfs::u8path(folder), shared::GetSaveFolder() / "data", error)) {
            StartWithFolder(isNew);
        }
    }
    if (!features::IsFieldFree() || features::IsModeOn() || features::IsPageOpen() || shared::IsPageOpen()) {
        return;
    }
    if (s_IsWaiting) {
        s_IsWaiting = false;
        shared::ShowNotice(GetText("SAVE_SYNC_WAITS"));
    }
    if (s_Brought > 0) {
        shared::ShowNotice(GetText("SAVE_SYNC_BROUGHT", {ToText(s_Brought)}));
        s_Brought = 0;
    }
    if (!s_Asks.empty() && !shared::IsGoingToTitle()) {
        const int slot = *s_Asks.begin();
        s_Asks.erase(s_Asks.begin());  // left with the B Button: asked again after the next save or start
        OpenQuestion(slot);
    }
}

features::EachFrame s_EachFrame(Update);
shared::WhenSaved s_WhenSaved([](int slot, const std::string&) {
    if (IsOn() && !IsReplacing()) {
        PutOne(slot);
    }
});

}  // namespace
}  // namespace save_sync
}  // namespace pce
