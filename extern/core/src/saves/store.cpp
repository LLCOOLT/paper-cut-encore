#include <stdio.h>
#include <stdlib.h>

#include <algorithm>
#include <chrono>

#include "disk.h"
#include "pcc/file.h"
#include "pcc/log.h"
#include "pcc/path.h"
#include "pcc/saves.h"
#include "system.h"

namespace pcc {
namespace saves {
namespace {

const char* const BAD_NAME = "that isn't the name of a save";
const char* const NOT_BACKED_UP = "the save there couldn't be backed up first, so it was left as it was: ";
const size_t DATE_SIZE = 19;  // 2026-12-24 18.05.09

int64_t GetTicks() {
    using namespace std::chrono;
    return duration_cast<milliseconds>(steady_clock::now().time_since_epoch()).count();
}

bool IsName(const std::string& name) { return IsPathPlain(name) && name.find('/') == std::string::npos; }

/** "NAME.EXT" as "NAME" and ".EXT". */
void Split(const std::string& name, std::string* stem, std::string* extension) {
    const size_t dot = name.rfind('.');
    const size_t at = dot == std::string::npos || dot == 0 ? name.size() : dot;
    *stem = name.substr(0, at);
    *extension = name.substr(at);
}

std::string GetDate(int64_t seconds) {
    const tm time = ToLocalTime(seconds);
    char date[80];
    snprintf(date, sizeof(date), "%04d-%02d-%02d %02d.%02d.%02d", time.tm_year + 1900, time.tm_mon + 1, time.tm_mday,
             time.tm_hour, time.tm_min, time.tm_sec);
    return date;
}

std::string GetBackupName(const std::string& name, const std::string& date, int number) {
    std::string stem, extension;
    Split(name, &stem, &extension);
    return stem + " " + date + (number > 1 ? " (" + std::to_string(number) + ")" : "") + extension;
}

/** Whether `file` is a backup of `name`, and which. Exactly as GetBackupName has it: a file with another name (the
 *  player's own copy, one of a save whose name begins the same) is never listed, and so never taken away. */
bool ParseBackup(const std::string& file, const std::string& name, Backup* backup) {
    std::string stem, extension;
    Split(name, &stem, &extension);
    if (file.size() < stem.size() + 1 + DATE_SIZE + extension.size()) {
        return false;
    }
    std::string date = file.substr(stem.size() + 1, DATE_SIZE);
    const char* const FORM = "0000-00-00 00.00.00";
    for (size_t i = 0; i < DATE_SIZE; i++) {
        if (FORM[i] == '0' ? date[i] < '0' || date[i] > '9' : date[i] != FORM[i]) {
            return false;
        }
    }
    int number = 1;
    const size_t open = stem.size() + 1 + DATE_SIZE;
    if (file.compare(open, 2, " (") == 0) {
        number = atoi(file.substr(open + 2, 4).c_str());
    }
    if (number < 1 || file != GetBackupName(name, date, number)) {
        return false;
    }
    std::replace(date.begin(), date.end(), '.', ':');
    backup->file = file;
    backup->date = date;
    backup->number = number;
    return true;
}

}  // namespace

Store::Store(Options options) : options_(std::move(options)) {}

std::string Store::CheckBytes(const std::string& name, const Bytes& bytes) const {
    if (bytes.empty()) {
        return "it is empty";
    }
    if (bytes.size() > options_.maxBytes) {
        return "it is too large";
    }
    return options_.check ? options_.check(name, bytes) : std::string();
}

ReadResult Store::Read(const std::string& name, Bytes* bytes, std::string* error) {
    std::lock_guard<std::mutex> lock(mutex_);
    bytes->clear();
    const std::string path = JoinPath(options_.folder, name);
    if (!IsName(name)) {
        SetError(error, BAD_NAME);
        return READ_MISSING;
    }
    const There there = Look(path);
    if (there == THERE_NOTHING) {
        SetError(error, "there is no such save");
        return READ_MISSING;
    }
    uint64_t size = 0;
    if (GetFileKind(path, &size) == KIND_FILE && size > options_.maxBytes) {
        SetError(error, "it is too large");
        return READ_DAMAGED;
    }
    if (there != THERE_FILE || !ReadFile(path, bytes, options_.maxBytes)) {
        SetError(error, "the save can't be read");
        return READ_UNREADABLE;
    }
    const std::string why = CheckBytes(name, *bytes);
    SetError(error, why);
    return why.empty() ? READ_GOOD : READ_DAMAGED;
}

bool Store::Write(const std::string& name, const Bytes& bytes, std::string* error) {
    MakeFolders(options_.folder);
    return WriteWhole(JoinPath(options_.folder, name), bytes.data(), bytes.size(), error);
}

bool Store::Save(const std::string& name, const Bytes& bytes, std::string* error) {
    std::lock_guard<std::mutex> lock(mutex_);
    if (!IsName(name) || bytes.empty()) {
        SetError(error, bytes.empty() ? "there is nothing to save" : BAD_NAME);
        return false;
    }
    if (bytes.size() > options_.maxBytes) {  // (Read would refuse it)
        SetError(error, "it is too large");
        return false;
    }
    const auto last = backedUp_.find(name);
    const int64_t now = GetTicks();
    if (options_.keep > 0 && (last == backedUp_.end() || now - last->second >= int64_t(options_.backupSeconds) * 1000)) {
        backedUp_[name] = now;
        std::string why;
        if (!BackUpNow(name, "", &why)) {
            Log("[saves] no backup of %s: %s", name.c_str(), why.c_str());
        }
    }
    return Write(name, bytes, error);
}

bool Store::Replace(const std::string& name, const Bytes& bytes, std::string* error) {
    std::lock_guard<std::mutex> lock(mutex_);
    // (a damaged or made-up file would become the game's save)
    std::string why = IsName(name) ? CheckBytes(name, bytes) : BAD_NAME;
    if (why.empty() && !BackUpNow(name, "", &why)) {
        why = NOT_BACKED_UP + why;
    }
    if (!why.empty()) {
        SetError(error, why);
        return false;
    }
    backedUp_.erase(name);  // (the save brought in is a state of its own, which the game's next write must keep)
    return Write(name, bytes, error);
}

bool Store::BackUp(const std::string& name, std::string* error) {
    std::lock_guard<std::mutex> lock(mutex_);
    if (!IsName(name)) {
        SetError(error, BAD_NAME);
        return false;
    }
    return BackUpNow(name, "", error);
}

/** `spare`: a backup that stays, whatever the limit: the one a restore is putting back. */
bool Store::BackUpNow(const std::string& name, const std::string& spare, std::string* error) {
    const std::string path = JoinPath(options_.folder, name);
    const There there = Look(path);
    if (there == THERE_NOTHING) {
        return true;
    }
    int64_t modified = 0;
    Bytes bytes;
    if (there != THERE_FILE || !GetModifiedTime(path, &modified) || !ReadFile(path, &bytes)) {
        SetError(error, "it can't be read");
        return false;
    }
    if (!MakeFolders(options_.backups)) {
        SetError(error, "the backups' folder can't be made");
        return false;
    }
    const std::string date = GetDate(modified);
    std::string made;
    for (int number = 1; made.empty(); number++) {
        const std::string file = GetBackupName(name, date, number);
        const std::string to = JoinPath(options_.backups, file);
        const There taken = Look(to);
        Bytes other;
        if (taken == THERE_NOTHING) {
            std::string why;
            // (whole or not at all: a short copy left as the backup would never be made again)
            if (!Copy(path, to, &why)) {
                SetError(error, why);
                return false;
            }
            made = file;
        } else if (taken == THERE_FILE && ReadFile(to, &other, bytes.size()) && other == bytes) {
            made = file;  // one copy of each state
        } else if (number >= 999) {
            SetError(error, "too many of the same second");
            return false;
        }  // else: another state saved in the same second
    }
    if (options_.keep > 0) {
        std::vector<Backup> backups = FindBackups(name);
        size_t count = backups.size();
        for (auto it = backups.rbegin(); it != backups.rend() && count > size_t(options_.keep); ++it) {  // the oldest first
            // (with the clock set back, the one just made can be the oldest)
            if (it->file != spare && it->file != made) {
                Remove(JoinPath(options_.backups, it->file));
                count--;
            }
        }
    }
    return true;
}

std::vector<Backup> Store::FindBackups(const std::string& name) const {
    std::vector<std::string> names;
    std::vector<Backup> backups;
    ListNames(options_.backups, &names, nullptr);
    for (const std::string& file : names) {
        Backup backup;
        if (ParseBackup(file, name, &backup)) {
            backups.push_back(backup);
        }
    }
    std::sort(backups.begin(), backups.end(), [](const Backup& a, const Backup& b) {
        return a.date != b.date ? a.date > b.date : a.number > b.number;
    });
    return backups;
}

std::vector<Backup> Store::ListBackups(const std::string& name) {
    std::lock_guard<std::mutex> lock(mutex_);
    return IsName(name) ? FindBackups(name) : std::vector<Backup>();
}

bool Store::Restore(const std::string& name, const std::string& backup, std::string* error) {
    std::lock_guard<std::mutex> lock(mutex_);
    Backup parsed;
    if (!IsName(name) || !IsName(backup) || !ParseBackup(backup, name, &parsed)) {
        SetError(error, "that isn't a backup's name");
        return false;
    }
    // (read first, and spared when the save as it is now is backed up: the newest kept would otherwise take the oldest
    // away, the one being restored)
    Bytes bytes;
    if (!ReadFile(JoinPath(options_.backups, backup), &bytes, options_.maxBytes)) {
        SetError(error, "the backup can't be read");
        return false;
    }
    std::string why = CheckBytes(name, bytes);
    if (!why.empty()) {
        SetError(error, "the backup is damaged: " + why);
        return false;
    }
    if (!BackUpNow(name, backup, &why)) {
        SetError(error, NOT_BACKED_UP + why);
        return false;
    }
    backedUp_.erase(name);  // (as in Replace)
    return Write(name, bytes, error);
}

bool Store::Export(const std::string& name, const std::string& path, std::string* error) {
    Bytes bytes;
    const ReadResult result = Read(name, &bytes, error);
    return (result == READ_GOOD || (result == READ_DAMAGED && !bytes.empty())) &&
           WriteWhole(path, bytes.data(), bytes.size(), error);
}

bool FindSaves(const std::string& path, uint64_t maxBytes, const Reader& reader, std::vector<Found>* found,
               std::string* error) {
    Bytes file;
    // (a larger file dropped by mistake is refused by its size, instead of read whole first)
    if (!ReadFile(path, &file, maxBytes)) {
        SetError(error, GetFileKind(path) == KIND_FILE ? "the file can't be read, or is too large" : "there is no such file");
        return false;
    }
    std::vector<Found> saves = reader(file);
    if (saves.empty()) {
        SetError(error, "no save of this game in that file");
        return false;
    }
    for (Found& save : saves) {
        found->erase(std::remove_if(found->begin(), found->end(), [&](const Found& other) { return other.name == save.name; }),
                     found->end());
        found->push_back(std::move(save));
    }
    return true;
}

}  // namespace saves
}  // namespace pcc
