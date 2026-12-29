#include <stdlib.h>
#include <string.h>
#include <time.h>

#include <algorithm>
#include <chrono>
#include <map>
#include <set>
#include <sstream>

#include "disk.h"
#include "hash.h"
#include "pcc/file.h"
#include "pcc/log.h"
#include "pcc/path.h"
#include "pcc/saves_folder.h"
#include "system.h"
#include "zip.h"

namespace pcc {
namespace saves {
namespace {

const std::string DATA = "Saves/";  // where the data folder's files are in a zip
const char* const NO_FILE = "-";
const char* const MADE_AT = "made at (ns since 1970, UTC): ";
const char* const BEFORE_RESTORE = "before-restore";
const char* const BEFORE_FINISH = "before-finish";
const char* const STILL_WAITS = "files that waited from before can't be removed (are they open in another program?)";

const std::function<void(int)> NO_PERCENT;

std::function<void(int)> ForStep(const Progress& progress, Step step) {
    if (!progress) {
        return NO_PERCENT;
    }
    progress(step, 0);
    return [progress, step](int percent) { progress(step, percent); };
}

/** Small letters, digits, dots and dashes: a part of a file's name. */
bool IsWord(const std::string& text) {
    return !text.empty() && text.size() <= 64 && text.find_first_not_of("abcdefghijklmnopqrstuvwxyz0123456789.-") == std::string::npos;
}

/** The text without a "-2" at its end. */
std::string CutNumber(const std::string& text) {
    const size_t dash = text.rfind('-');
    const bool isNumbered = dash != std::string::npos && dash > 0 && dash + 1 < text.size() &&
                            text.find_first_not_of("0123456789", dash + 1) == std::string::npos;
    return isNumbered ? text.substr(0, dash) : text;
}

bool IsReason(const std::string& text) { return IsWord(text) && text.back() != '.' && CutNumber(text) == text; }

std::string GetStamp() {
    const tm now = ToLocalTime(time(nullptr));
    char stamp[32];
    strftime(stamp, sizeof(stamp), "%Y%m%d-%H%M%S", &now);
    return stamp;
}

/** What was left out, for the line the player reads; empty: nothing. */
std::string DescribeLeft(const std::vector<std::string>& names) {
    std::string text;
    for (size_t i = 0; i < names.size() && i < 8; i++) {
        text += (i > 0 ? ", " : "") + names[i];
    }
    for (char& c : text) {
        c = (unsigned char)c < 0x20 ? ' ' : c;
    }
    if (names.size() > 8) {
        text += " and " + std::to_string(names.size() - 8) + " more";
    }
    return text.empty() ? text : " Left out, because of their names: " + text + ".";
}

/** What keeps a file from ever being put at `to`; empty: nothing. (One in use now may be free at the next start.) */
std::string FindObstacle(const std::string& to) {
    if (IsLockedByMark(to)) {
        return to + " is read-only";
    }
    std::string at = to;
    for (std::string folder = GetFolder(at); !folder.empty() && folder != at; folder = GetFolder(at)) {
        const There there = Look(folder);
        if (there == THERE_FOLDER) {
            break;
        }
        if (there != THERE_NOTHING) {
            return folder + " is not a folder";
        }
        at = folder;
    }
    return std::string();
}

}  // namespace

Keeper::Keeper(Folders folders, Rules rules) : folders_(std::move(folders)), rules_(std::move(rules)) {}

std::string Keeper::GetJournalPath() const { return JoinPath(folders_.work, "journal.txt"); }
std::string Keeper::GetRequestPath(const char* name) const { return JoinPath(folders_.work, std::string(name) + ".txt"); }
std::string Keeper::GetMarkerPath(const std::string& from) const { return JoinPath(folders_.work, "imported-" + from + ".txt"); }
std::string Keeper::GetFirstPath() const { return JoinPath(folders_.work, "backup-" + rules_.firstBackup + ".txt"); }

bool Keeper::IsSkipped(const std::string& path) const {
    const std::string full = JoinPath(folders_.data, path);
    return EndsWith(path, ".tmp") || EndsWith(path, ".part") || BeginsWith(path, "." + rules_.tag + "-") ||
           IsAtOrIn(full, folders_.backups) || IsAtOrIn(full, folders_.work) || IsAtOrIn(full, folders_.staging) ||
           (rules_.skips && rules_.skips(path));
}

bool Keeper::ListData(std::vector<std::string>* files, std::string* error) const {
    ListOptions options;
    options.skips = [this](const std::string& path) { return IsSkipped(path); };
    return ListFiles(folders_.data, options, files, error);
}

// --- backups ---

/** A name not taken yet: two backups in the same second (a restore undone at once) mustn't meet. */
std::string Keeper::GetFreeName(const std::string& reason) const {
    const std::string base = rules_.tag + "-backup-" + GetStamp() + "-" + reason;
    std::string name = base + ".zip";
    // (.part: one that is being written now)
    for (int n = 2; Look(JoinPath(folders_.backups, name)) != THERE_NOTHING ||
                    Look(JoinPath(folders_.backups, name + ".part")) != THERE_NOTHING; n++) {
        name = base + "-" + std::to_string(n) + ".zip";
    }
    return name;
}

bool Keeper::BackUp(const std::string& reason, std::string* file, std::string* error, const Progress& progress) {
    std::vector<std::string> paths;
    if (!IsReason(reason)) {
        SetError(error, "that is no reason for a backup's name");
        return false;
    }
    if (!ListData(&paths, error)) {
        return false;
    }
    if (!MakeFolders(folders_.backups)) {
        SetError(error, "the backups' folder can't be made");
        return false;
    }
    const auto now = std::chrono::system_clock::now().time_since_epoch();
    std::string note = rules_.game + " backup (" + reason + ")\n" + DATA + ": the data folder.\n" + MADE_AT +
                       std::to_string(std::chrono::duration_cast<std::chrono::nanoseconds>(now).count()) + "\n";
    std::vector<ZipFile> files;
    for (const std::string& path : paths) {
        const std::string full = JoinPath(folders_.data, path);
        uint64_t size = 0;
        GetFileKind(full, &size);
        if (size > rules_.maxFileBytes) {
            note += "not in this backup (very large): " + path + "\n";
        } else {
            files.push_back({DATA + path, full});
        }
    }
    const std::string name = GetFreeName(reason);
    if (!WriteZip(JoinPath(folders_.backups, name), {{rules_.tag + "-backup.txt", note}}, files, ForStep(progress, STEP_BACKUP),
                  error)) {
        return false;
    }
    Log("[saves] backup %s (%d files)", name.c_str(), int(files.size()));
    if (file != nullptr) {
        *file = name;
    }
    return true;
}

std::vector<FolderBackup> Keeper::ListBackups() {
    const std::string begin = rules_.tag + "-backup-";
    std::vector<std::string> names;
    std::vector<FolderBackup> backups;
    ListNames(folders_.backups, &names, nullptr);
    for (auto it = names.rbegin(); it != names.rend(); ++it) {
        // TAG-backup-YYYYMMDD-HHMMSS-REASON.zip
        if (!BeginsWith(*it, begin) || !EndsWith(*it, ".zip")) {
            continue;
        }
        const std::string rest = it->substr(begin.size(), it->size() - begin.size() - 4);
        FolderBackup backup;
        backup.file = *it;
        const char* const FORM = "00000000-000000-";
        bool isOurs = rest.size() > 16;
        for (size_t i = 0; isOurs && i < 16; i++) {
            isOurs = FORM[i] == '0' ? rest[i] >= '0' && rest[i] <= '9' : rest[i] == FORM[i];
        }
        if (isOurs) {
            backup.date = rest.substr(0, 4) + "-" + rest.substr(4, 2) + "-" + rest.substr(6, 2) + " " + rest.substr(9, 2) + ":" +
                          rest.substr(11, 2);
            backup.reason = CutNumber(rest.substr(16));
        }
        backups.push_back(backup);
    }
    return backups;
}

/** When a backup was made, in real time (its name has the local time, which a clock or time zone change reorders):
 *  from its note, else the file's own. */
int64_t Keeper::GetTimeMade(const std::string& file) const {
    const std::string path = JoinPath(folders_.backups, file);
    std::string note;
    if (ReadZipText(path, rules_.tag + "-backup.txt", &note, nullptr)) {
        const size_t at = note.find(MADE_AT);
        const int64_t made = at == std::string::npos ? 0 : strtoll(note.c_str() + at + strlen(MADE_AT), nullptr, 10);
        if (made > 0) {
            return made;
        }
    }
    int64_t seconds = 0;
    GetModifiedTime(path, &seconds);
    return seconds * 1000000000;
}

/** The backups that restores made by themselves, past the newest `keep` of each kind, go: swapping two states back and
 *  forth would pile up copies of everything. (Of each kind: a restore that can't finish at many starts would push out
 *  the one of what was there before it.) `spare` stays. */
void Keeper::Prune(const std::string& spare) {
    const std::vector<FolderBackup> backups = ListBackups();
    for (const char* reason : {BEFORE_RESTORE, BEFORE_FINISH}) {
        std::vector<std::pair<int64_t, std::string>> made;
        for (const FolderBackup& backup : backups) {
            if (backup.reason == reason) {
                made.push_back({GetTimeMade(backup.file), backup.file});
            }
        }
        std::sort(made.rbegin(), made.rend());
        for (size_t i = size_t(std::max(rules_.keep, 1)); i < made.size(); i++) {
            if (made[i].second != spare) {
                Remove(JoinPath(folders_.backups, made[i].second));
            }
        }
    }
}

// --- the journal ---
//
// TAG-journal 2
// M HASH PATH     the staged file at PATH goes to PATH in the data folder, where a file with that hash is now ("-": none)
// K NAME<tab>TEXT the file NAME in the work folder gets the text
// O TEXT          the origin file gets the text
// commit
//
// Paths are relative: a phone's app folder moves with an update, a stick gets another drive letter. Version 1 had them
// whole ("M FROM<tab>TO", "K PATH<tab>TEXT") and no hashes.

bool Keeper::Commit(const std::vector<std::string>& paths, const Lines& texts, std::string* error) {
    std::string text = rules_.tag + "-journal 2\n";
    for (const std::string& path : paths) {
        const std::string to = JoinPath(folders_.data, path);
        const std::string obstacle = FindObstacle(to);
        if (!obstacle.empty()) {  // (the change would be made in part, and be tried again at each start without end)
            SetError(error, obstacle);
            return false;
        }
        const There there = Look(to);
        const std::string hash = there == THERE_NOTHING ? NO_FILE : HashFile(to);
        if (hash.empty()) {
            SetError(error, path + " can't be read");
            return false;
        }
        text += "M " + hash + " " + path + "\n";
    }
    for (const auto& line : texts) {
        text += line.first + line.second + "\n";
    }
    text += "commit\n";
    return WriteWhole(GetJournalPath(), text, error);
}

/** Makes the journal's renames. `isLater`: at another start than the one that wrote it; `before` then gets the backup
 *  that was needed, if any. False: some couldn't be made, and the journal stays. */
bool Keeper::FinishJournal(bool isLater, std::string* before, std::string* error) {
    const std::string journal = GetJournalPath();
    std::string text;
    const There there = Look(journal);
    if (there == THERE_NOTHING) {
        return true;
    }
    if (there != THERE_FILE || !ReadText(journal, &text)) {
        SetError(error, "what was under way can't be read");
        return false;
    }
    if (!EndsWith(text, "\ncommit\n")) {
        Log("[saves] an unfinished journal dropped: nothing had been changed");
        return Remove(journal);
    }
    const bool isOld = BeginsWith(text, rules_.tag + "-journal 1\n");
    std::vector<Move> moves;
    Lines texts;
    std::istringstream lines(text);
    for (std::string line; std::getline(lines, line);) {
        const std::string rest = line.size() > 2 ? line.substr(2) : std::string();
        const size_t tab = rest.find('\t'), space = rest.find(' ');
        if (BeginsWith(line, "M ") && isOld && tab != std::string::npos) {
            moves.push_back({rest.substr(0, tab), rest.substr(tab + 1), ""});
        } else if (BeginsWith(line, "M ") && !isOld && space != std::string::npos) {
            const std::string path = rest.substr(space + 1);
            moves.push_back({JoinPath(folders_.staging, path), JoinPath(folders_.data, path), rest.substr(0, space)});
        } else if (BeginsWith(line, "K ") && tab != std::string::npos) {
            const std::string name = rest.substr(0, tab);
            texts.push_back({isOld ? name : JoinPath(folders_.work, name), rest.substr(tab + 1)});
        } else if (BeginsWith(line, "O ") && !folders_.origin.empty()) {
            texts.push_back({folders_.origin, rest});
        }
    }
    // (one that isn't there was put in place before an end part way)
    moves.erase(std::remove_if(moves.begin(), moves.end(), [](const Move& move) { return Look(move.from) == THERE_NOTHING; }),
                moves.end());
    // A file that was in use kept its rename from being made, and the player went on: what was saved there since is in
    // no backup yet.
    const bool isPlayedOn = isLater && std::any_of(moves.begin(), moves.end(), [](const Move& move) {
        return !move.hash.empty() && Look(move.to) != THERE_NOTHING && HashFile(move.to) != move.hash;
    });
    if (isPlayedOn) {
        if (!BackUp(BEFORE_FINISH, before, error)) {
            return false;
        }
        Prune("");
    }
    bool ok = true;
    for (const Move& move : moves) {
        ok = MakeFolders(GetFolder(move.to)) && Rename(move.from, move.to, error) && ok;
    }
    for (const auto& line : texts) {
        ok = ok && MakeFolders(GetFolder(line.first)) && WriteWhole(line.first, line.second, error);
    }
    Log("[saves] journal: %d files to put in place, %s", int(moves.size()), ok ? "done" : "NOT all done");
    return ok && Remove(journal);
}

// --- restores ---

bool Keeper::RequestRestore(const std::string& backup, std::string* error) {
    if (backup.empty() || backup.find_first_of("/\\") != std::string::npos || !IsFile(JoinPath(folders_.backups, backup))) {
        SetError(error, "that backup isn't there");
        return false;
    }
    if (!MakeFolders(folders_.work) || !WriteWhole(GetRequestPath("restore"), backup, error)) {
        SetError(error, "the restore couldn't be written down");
        return false;
    }
    return true;
}

Notice Keeper::Restore(const Progress& progress) {
    std::string name, why, before;
    ReadText(GetRequestPath("restore"), &name);
    // (first of all: a restore that ends the program isn't tried again at each start)
    if (!Remove(GetRequestPath("restore"))) {
        return {true, "Nothing was restored: the request can't be removed."};
    }
    const auto onPercent = ForStep(progress, STEP_RESTORE);
    const std::string zip = JoinPath(folders_.backups, name);
    std::vector<ZipEntry> entries;
    if (!CheckZip(zip, -1, &why) || !ListZip(zip, &entries, &why)) {
        return {true, "That backup is damaged (" + why + "). Nothing was changed."};
    }
    if (Look(folders_.staging) != THERE_NOTHING) {
        return {true, std::string("Nothing was restored: ") + STILL_WAITS + "."};
    }
    if (!BackUp(BEFORE_RESTORE, &before, &why, progress)) {
        return {true, "Nothing was restored: the saves as they are now couldn't be backed up first (" + why +
                          "). Free some space and try again."};
    }
    std::vector<std::string> paths, left;
    std::set<std::string> seen;
    for (size_t i = 0; i < entries.size(); i++) {
        if (!BeginsWith(entries[i].name, DATA) || entries[i].name.back() == '/') {
            continue;
        }
        const std::string path = entries[i].name.substr(DATA.size());
        const std::string at = JoinPath(folders_.staging, path);
        // (there already: a phone's "A.ogg" and "a.ogg" are one file on Windows)
        if (!CanPut(path) || IsSkipped(path) || (seen.count(path) == 0 && Look(at) != THERE_NOTHING)) {
            left.push_back(path);
            continue;
        }
        if (!ExtractZipEntry(zip, entries[i], at, &why)) {
            DropStaging();
            return {true, "Nothing was restored: the backup couldn't be unpacked (" + why + ")."};
        }
        if (seen.insert(path).second) {
            paths.push_back(path);
        }
        if (onPercent) {
            onPercent(int((i + 1) * 100 / entries.size()));
        }
    }
    if (!Commit(paths, {}, &why)) {
        DropStaging();
        return {true, "Nothing was restored: " + why + "."};
    }
    if (!FinishJournal(false, nullptr, &why)) {
        return {true, "The restore didn't finish (" + why + "): it finishes at the next start. What was there before is in " +
                          before + "."};
    }
    DropStaging();
    Prune(name);
    return {false, "Restored the backup " + name + ". What was there before is in " + before + "." + DescribeLeft(left)};
}

// --- moves ---
//
// The move file is a zip with TAG-move.txt and Saves/PATH for each file. TAG-move.txt: "TAG-move 1", "from APP", then
// "SHA-256 SIZE PATH" for each.

bool Keeper::WriteMoveFile(const std::string& from, const std::string& path, int* files, std::string* error) {
    std::vector<std::string> paths;
    if (!IsReason(from)) {
        SetError(error, "that isn't an app's name");
        return false;
    }
    if (!ListData(&paths, error)) {
        return false;
    }
    std::string list = rules_.tag + "-move 1\nfrom " + from + "\n";
    std::vector<ZipFile> entries;
    for (const std::string& file : paths) {
        const std::string full = JoinPath(folders_.data, file), hash = HashFile(full);
        uint64_t size = 0;
        if (hash.empty() || GetFileKind(full, &size) != KIND_FILE) {
            SetError(error, "couldn't read " + file);
            return false;
        }
        list += hash + " " + std::to_string(size) + " " + file + "\n";
        entries.push_back({DATA + file, full});
    }
    if (files != nullptr) {
        *files = int(entries.size());
    }
    return WriteZip(path, {{rules_.tag + "-move.txt", list}}, entries, NO_PERCENT, error);
}

void Keeper::DropStaging() {
    if (Look(GetJournalPath()) != THERE_NOTHING) {
        return;  // (what waits there is a change under way: without its files it would count as done)
    }
    Remove(GetRequestPath("import"));
    RemoveTree(folders_.staging);
}

bool Keeper::WasImported(const std::string& from) { return IsWord(from) && IsFile(GetMarkerPath(from)); }

bool Keeper::StageImport(const std::string& path, Staged* staged, std::string* error) {
    *staged = Staged();
    // (what waits for the next start is in the staging folder: the journal's, or another move's)
    if (Look(GetJournalPath()) != THERE_NOTHING) {
        SetError(error, "another change to the data finishes at the next start");
        return false;
    }
    DropStaging();
    if (Look(folders_.staging) != THERE_NOTHING) {
        SetError(error, STILL_WAITS);
        return false;
    }
    const std::string listName = rules_.tag + "-move.txt";
    std::string list, why;
    if (!ReadZipText(path, listName, &list, &why)) {
        SetError(error, "this isn't a " + rules_.game + " move file (" + why + ")");
        return false;
    }
    std::istringstream lines(list);
    std::string line;
    std::getline(lines, line);
    if (line != rules_.tag + "-move 1") {
        SetError(error, "this move file is from a newer " + rules_.game);
        return false;
    }
    std::getline(lines, line);
    staged->from = BeginsWith(line, "from ") ? line.substr(5) : std::string();
    if (!IsReason(staged->from)) {
        SetError(error, "this move file doesn't say which app it came from");
        return false;
    }
    std::map<std::string, std::string> wanted;  // the files' hashes
    while (std::getline(lines, line)) {
        const size_t space = line.find(' '), next = space == std::string::npos ? space : line.find(' ', space + 1);
        // (64: a hash's length; else it is the rest of a name with a line end in it)
        if (next != std::string::npos && space == 64) {
            wanted[line.substr(next + 1)] = line.substr(0, space);
        }
    }
    std::vector<ZipEntry> entries;
    if (!ListZip(path, &entries, error)) {
        return false;
    }
    std::map<std::string, const ZipEntry*> held;
    for (const ZipEntry& entry : entries) {
        held[entry.name] = &entry;
    }
    // One file that can't be put here is left out and named; it never keeps the saves from moving.
    for (const ZipEntry& entry : entries) {
        if (entry.name == listName) {
            continue;
        }
        const std::string file = BeginsWith(entry.name, DATA) ? entry.name.substr(DATA.size()) : std::string();
        if (!file.empty() && !CanPut(file)) {
            staged->left.push_back(file);
            wanted.erase(file);
            const std::string first = file.substr(0, file.find('\n'));
            if (held.count(DATA + first) == 0) {
                wanted.erase(first);  // (its line in the list ended with its name's first line)
            }
        } else if (wanted.count(file) == 0) {
            SetError(error, "the move file has " + entry.name + ", which its list doesn't");
            return false;
        }
    }
    for (const auto& want : wanted) {
        const std::string& file = want.first;
        if (!CanPut(file)) {
            why = "the move file names a file outside the data folder";  // (and doesn't hold it)
        } else if (IsSkipped(file) || (rules_.staysBehind && rules_.staysBehind(file))) {
            continue;
        } else {
            const std::string at = JoinPath(folders_.staging, file);
            if (Look(at) != THERE_NOTHING) {  // (as in Restore: one file by two names)
                staged->left.push_back(file);
                continue;
            }
            const auto entry = held.find(DATA + file);
            why.clear();
            if (entry == held.end()) {
                why = file + " isn't in it";
            } else if (ExtractZipEntry(path, *entry->second, at, &why)) {
                if (HashFile(at) != want.second) {
                    why = file + " didn't arrive whole (its checksum differs)";
                } else if (rules_.check) {
                    const std::string bad = rules_.check(file, at);
                    why = bad.empty() ? bad : "a file to move doesn't look right: " + bad;
                }
            }
        }
        if (!why.empty()) {
            DropStaging();
            *staged = Staged();
            SetError(error, why);
            return false;
        }
        const std::string here = JoinPath(folders_.data, file);
        if (Look(here) != THERE_NOTHING && !(rules_.isMerged && rules_.isMerged(file)) && HashFile(here) != want.second) {
            staged->conflicts.push_back(file);
        }
        staged->files++;
    }
    return true;
}

bool Keeper::RequestImport(const Staged& staged, bool usesMoved, std::string* error) {
    std::string text = "from " + staged.from + "\nuse " + (usesMoved ? "moved" : "mine") + "\nfiles " +
                       std::to_string(staged.files) + "\n";
    for (const std::string& path : staged.conflicts) {
        text += "C " + path + "\n";
    }
    text += "L" + DescribeLeft(staged.left) + "\n";
    if (!IsReason(staged.from) || !MakeFolders(folders_.work) || !WriteWhole(GetRequestPath("import"), text, error)) {
        SetError(error, "the move couldn't be written down");
        return false;
    }
    return true;
}

Notice Keeper::Import(const Progress& progress) {
    std::string request, line, from, left, why, before;
    bool usesMoved = false;
    int expected = -1;
    std::set<std::string> conflicts;
    ReadText(GetRequestPath("import"), &request);
    if (!Remove(GetRequestPath("import"))) {
        return {true, "Nothing was moved: the request can't be removed."};
    }
    const auto onPercent = ForStep(progress, STEP_IMPORT);
    std::istringstream lines(request);
    while (std::getline(lines, line)) {
        if (BeginsWith(line, "from ")) {
            from = line.substr(5);
        } else if (BeginsWith(line, "use ")) {
            usesMoved = line.substr(4) == "moved";
        } else if (BeginsWith(line, "files ")) {
            expected = atoi(line.c_str() + 6);
        } else if (BeginsWith(line, "C ")) {
            conflicts.insert(line.substr(2));
        } else if (BeginsWith(line, "L ")) {
            left = line.substr(1);
        }
    }
    const auto fail = [&](const std::string& text) {
        DropStaging();
        return Notice{true, "Nothing was moved: " + text};
    };
    std::vector<std::string> files;
    ListOptions options;
    if (!ListFiles(folders_.staging, options, &files, &why)) {
        return fail(why + ".");
    }
    if (files.empty()) {
        return fail("there was nothing to bring in.");
    }
    if (int(files.size()) != expected || !IsReason(from)) {
        return fail("the files that waited aren't all there any more.");
    }
    if (!BackUp("before-move-from-" + from, &before, &why, progress)) {
        return fail("the backup that comes first couldn't be made (" + why + "). Free some space and import again.");
    }
    std::vector<std::string> paths;
    std::vector<ZipFile> unused;
    for (size_t i = 0; i < files.size(); i++) {
        const std::string& path = files[i];
        const std::string coming = JoinPath(folders_.staging, path), here = JoinPath(folders_.data, path);
        const bool isMerged = rules_.isMerged && rules_.isMerged(path);
        if (isMerged && rules_.merge) {
            const MergeResult result = rules_.merge(path, coming, here);
            if (result == MERGE_FAILED) {
                return fail(path + " couldn't be joined with the one here.");
            }
            if (result == MERGE_LEAVE) {
                continue;
            }
        }
        if (Look(here) != THERE_NOTHING && HashFile(here) == HashFile(coming)) {
            continue;
        }
        // (also one that came to differ since the move was looked at: the player went on playing)
        if (!usesMoved && (conflicts.count(path) != 0 || (!isMerged && Look(here) != THERE_NOTHING))) {
            unused.push_back({DATA + path, coming});
            continue;
        }
        paths.push_back(path);
        if (onPercent) {
            onPercent(int((i + 1) * 100 / files.size()));
        }
    }
    if (!unused.empty() && !WriteZip(JoinPath(folders_.backups, GetFreeName("moved-from-" + from)),
                                     {{rules_.tag + "-backup.txt", "The moved files not used (the ones here were kept).\n"}}, unused,
                                     NO_PERCENT, &why)) {
        return fail("the files not used couldn't be kept in a backup (" + why + ").");
    }
    Lines texts = {{"K " + GetName(GetMarkerPath(from)) + "\t", std::to_string(time(nullptr)) + " " + std::to_string(files.size())}};
    if (!folders_.origin.empty()) {
        texts.push_back({"O ", from});
    }
    if (!Commit(paths, texts, &why)) {
        return fail(why + ".");
    }
    if (!FinishJournal(false, nullptr, &why)) {
        return {true, "The move didn't finish (" + why + "): it finishes at the next start. Your saves are safe in " + before + "."};
    }
    DropStaging();
    return {false, "Moved the saves and settings of the other " + rules_.game + " (" + from + ") here: " +
                       std::to_string(files.size()) + " files, each checked. What was here before is in the backup " + before + "." +
                       left};
}

// --- at a start ---

bool Keeper::NeedsWork() {
    if (Look(GetJournalPath()) != THERE_NOTHING || Look(GetRequestPath("restore")) != THERE_NOTHING ||
        Look(GetRequestPath("import")) != THERE_NOTHING || Look(folders_.staging) != THERE_NOTHING) {
        return true;  // (the staging folder: a check cut off)
    }
    std::vector<std::string> files;
    return !rules_.firstBackup.empty() && !IsFile(GetFirstPath()) && (!ListData(&files, nullptr) || !files.empty());
}

std::vector<Notice> Keeper::AtStart(const Progress& progress) {
    std::vector<Notice> notices;
    std::string why, before;
    ForStep(progress, STEP_LOOK);
    MakeFolders(folders_.work);
    if (!FinishJournal(true, &before, &why)) {
        return {{true, "A change to your data couldn't finish (" + why + "): it is tried again at the next start."}};
    }
    if (!before.empty()) {
        notices.push_back({false, "The change to your data that couldn't finish is done now. What was saved since is in the backup " +
                                      before + "."});
    }
    if (Look(GetRequestPath("import")) == THERE_NOTHING) {  // (else its checked files wait there)
        DropStaging();
    }
    // backups that a process ended part way left: they only take space
    std::vector<std::string> names;
    ListNames(folders_.backups, &names, nullptr);
    for (const std::string& name : names) {
        if (BeginsWith(name, rules_.tag + "-backup-") && EndsWith(name, ".zip.part")) {
            Remove(JoinPath(folders_.backups, name));
            Log("[saves] a backup cut off part way dropped: %s", name.c_str());
        }
    }
    if (IsFile(GetRequestPath("restore"))) {
        if (Look(GetRequestPath("import")) != THERE_NOTHING) {
            Remove(GetRequestPath("import"));
            DropStaging();
            notices.push_back({true, "The move wasn't done: a restore was asked for too. Import again."});
        }
        notices.push_back(Restore(progress));
    } else if (IsFile(GetRequestPath("import"))) {
        notices.push_back(Import(progress));
    }
    if (!rules_.firstBackup.empty() && !IsFile(GetFirstPath()) && Look(GetJournalPath()) == THERE_NOTHING) {
        std::vector<std::string> files;
        std::string name;
        if (ListData(&files, &why) && files.empty()) {
            WriteWhole(GetFirstPath(), "nothing to back up (a new install)", nullptr);
        } else if (why.empty() && BackUp(rules_.firstBackup, &name, &why, progress)) {
            WriteWhole(GetFirstPath(), name, nullptr);
        } else {
            notices.push_back({true, rules_.game + " couldn't back up your saves before the update: " + why +
                                         ". Nothing was changed. Free some space; it tries again at the next start."});
        }
    }
    return notices;
}

}  // namespace saves
}  // namespace pcc
