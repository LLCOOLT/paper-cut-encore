#pragma once
// The folder with everything a game keeps for its player (saves, settings, lists): where it is, backups of all of it,
// and moving it from one app to another.

#include <stdint.h>

#include <functional>
#include <string>
#include <utility>
#include <vector>

namespace pcc {
namespace saves {

// --- where it is ---

/** What the game knows of its places; empty: there is none. */
struct Places {
    std::string chosen, chosenCache;  // named by the player or a test (an environment variable): these win
    std::string launcher;             // a launcher's folder for what the game writes, which it moves and backs up
    std::string program;              // the folder the program is in (GetProgramFolder); empty on phones
    std::string system, systemCache;  // the system's folders for the game's data
};

enum Source { SOURCE_CHOSEN, SOURCE_LAUNCHER, SOURCE_PORTABLE, SOURCE_SYSTEM };

struct DataFolder {
    std::string data, cache;
    Source source = SOURCE_SYSTEM;  // of `data`
    bool isPortable = false;        // portable.txt is beside the program and counts
    bool isReady = false;           // `data` is there (it is made when it isn't)
};

/** Finds the data folder: the launcher's "User" and "cache"; or, with a file portable.txt beside the program, "User"
 *  and "Cache" there; or the system's. Call it once, before anything reads a setting. The launcher's wins over
 *  portable.txt: under it the program's folder can be one that each update replaces. */
DataFolder FindDataFolder(const Places& places);

/** The folder a portable.txt goes in. `base`: the program's path or its folder with a separator at the end.
 *  `appImage`: $APPIMAGE on Linux, else empty. On macOS it is the folder the .app is in. */
std::string GetProgramFolder(const std::string& base, const std::string& appImage = "");

/** Makes this copy portable from the next start on: copies the data to User beside the program, whole, then writes
 *  portable.txt (`note`: its text). A User that is there from before is kept under another name, with the date. Links
 *  are left out. It can take minutes: call it on a thread. False: nothing changed. */
bool MakePortable(const std::string& data, const std::string& program, const std::string& note, std::string* error);
/** Takes portable.txt away; User stays. */
bool LeavePortable(const std::string& program, std::string* error);

// --- the whole folder: backups and moves ---

enum MergeResult {
    MERGE_USE,     // the file brought in, as it is now, takes the place of the one here
    MERGE_LEAVE,   // it is left out
    MERGE_FAILED,  // nothing is moved at all
};

/** What is the game's own about its folder. A path is relative, with '/'. */
struct Rules {
    std::string game;  // its name in messages and notes: "Paper Cut"
    std::string tag;   // begins the names and first lines of the files made here: "papercut"

    /** Files not kept in backups: caches the game makes again, disc images. */
    std::function<bool(const std::string& path)> skips;
    /** Files a move doesn't bring in besides: each app's own logs, say. */
    std::function<bool(const std::string& path)> staysBehind;
    /** Whether a file brought in (it is at `file` now) looks right: empty, or why not. */
    std::function<std::string(const std::string& path, const std::string& file)> check;
    /** Files that a move joins with the one here (a list both apps have) and never asks about. */
    std::function<bool(const std::string& path)> isMerged;
    /** Joins one: rewrites `coming`, the file brought in. `here` may not be there. */
    std::function<MergeResult(const std::string& path, const std::string& coming, const std::string& here)> merge;

    /** A backup made once, at the first start that finds data: its reason, "before-0.7.0"; empty: none. */
    std::string firstBackup;
    /** The newest backups kept of each kind that a restore makes by itself ("before-restore", "before-finish"). The player's own, and those of moves, stay. */
    int keep = 10;
    uint64_t maxFileBytes = 256 << 20;  // a larger file is named in the backup's note, not kept
};

struct Folders {
    std::string data;
    std::string backups;
    std::string work;     // what is asked for and what is under way
    std::string staging;  // new files before they are put in place; on the volume of `data`, and a folder of its own
    std::string origin;   // the file where a move writes which app it came from; empty: nowhere
};

struct FolderBackup {
    std::string file;    // TAG-backup-20261224-180509-REASON.zip
    std::string date;    // "2026-12-24 18:05"
    std::string reason;  // "before-restore", "before-finish", "before-move-from-X", "moved-from-X" or the game's own
};

/** A move file that was unpacked and checked. */
struct Staged {
    std::string from;                    // the app it came from
    int files = 0;                       // how many wait
    std::vector<std::string> conflicts;  // both apps have them, and they differ
    std::vector<std::string> left;       // not brought in: a name that leaves the folder or can't be written here
};

struct Notice {
    bool isProblem;
    std::string text;  // for the player
};

enum Step { STEP_LOOK, STEP_BACKUP, STEP_RESTORE, STEP_IMPORT };
using Progress = std::function<void(Step step, int percent)>;

/** Backups of the data folder, restores and moves. A backup is a zip that was read back whole before it got its name.
 *
 *  A restore or a move is all or nothing, and happens at a start, before anything reads the folder. The new files are
 *  unpacked into the staging folder and checked; then a journal of the renames is written; then the renames are made.
 *  A start that finds a journal finishes it. One that finds a staging folder without a journal drops it: that change
 *  never got as far as touching anything.
 *
 *  Nothing else may write the folder while one of these functions runs. */
class Keeper {
public:
    Keeper(Folders folders, Rules rules);

    /** False: AtStart would do nothing. */
    bool NeedsWork();
    /** Call at each start, before anything reads the data folder: finishes what was cut off, does the restore or the
     *  move asked for, and makes the first backup. */
    std::vector<Notice> AtStart(const Progress& progress = nullptr);

    /** `reason`: small letters, digits, dots and dashes, not ending in a dash and a number. */
    bool BackUp(const std::string& reason, std::string* file, std::string* error, const Progress& progress = nullptr);
    /** The newest first. */
    std::vector<FolderBackup> ListBackups();
    /** Asks for a restore at the next start. */
    bool RequestRestore(const std::string& backup, std::string* error);

    /** Writes all of the data into a move file for another app. `from`: this app, in small letters, digits, dots and
     *  dashes. `files`, if given, gets their number. */
    bool WriteMoveFile(const std::string& from, const std::string& path, int* files, std::string* error);
    /** Unpacks a move file and checks each file in it. False: nothing waits, and nothing changed. */
    bool StageImport(const std::string& path, Staged* staged, std::string* error);
    /** Asks for the move at the next start. `usesMoved`: the player's answer about the conflicts, true when there are
     *  none; false also keeps a file here that comes to differ until then. The files not used are kept in a backup
     *  either way. */
    bool RequestImport(const Staged& staged, bool usesMoved, std::string* error);
    /** The player doesn't want the move after all: what waits for it goes, and the request too. A change that is under
     *  way already stays. */
    void DropStaging();
    /** Whether a move from that app was finished here once. */
    bool WasImported(const std::string& from);

private:
    struct Move {
        std::string from, to;
        std::string hash;  // of the file at `to` when the journal was written; "-": there was none; empty: not known
    };
    using Lines = std::vector<std::pair<std::string, std::string>>;

    std::string GetJournalPath() const;
    std::string GetRequestPath(const char* name) const;
    std::string GetMarkerPath(const std::string& from) const;
    std::string GetFirstPath() const;
    bool IsSkipped(const std::string& path) const;
    bool ListData(std::vector<std::string>* files, std::string* error) const;
    std::string GetFreeName(const std::string& reason) const;
    bool Commit(const std::vector<std::string>& paths, const Lines& texts, std::string* error);
    bool FinishJournal(bool isLater, std::string* before, std::string* error);
    Notice Restore(const Progress& progress);
    Notice Import(const Progress& progress);
    void Prune(const std::string& spare);
    int64_t GetTimeMade(const std::string& file) const;

    Folders folders_;
    Rules rules_;
};

}  // namespace saves
}  // namespace pcc
