#pragma once
// Every change this module makes to the disk goes through here, so that a test can have the disk fill up, or the
// process end, at each single step of it.

#include <stdint.h>
#include <stdio.h>

#include <filesystem>
#include <functional>
#include <string>
#include <vector>

namespace pcc {
namespace saves {

enum Action { ACTION_OPEN, ACTION_WRITE, ACTION_SYNC, ACTION_RENAME, ACTION_REMOVE, ACTION_FOLDER };
/** For tests: asked before each change (a rename: with the path it goes to). False: the change fails; a write puts half
 *  of its bytes there first. nullptr: none is asked. */
using Fault = std::function<bool(Action action, const std::string& path)>;
void SetFault(Fault fault);

/** Throws nothing: an empty path when the text isn't UTF-8. */
std::filesystem::path ToPath(const std::string& path);
void SetError(std::string* error, const std::string& why);
std::string GetFolder(const std::string& path);  // empty: none
std::string GetName(const std::string& path);
bool EndsWith(const std::string& text, const std::string& end);
bool BeginsWith(const std::string& text, const std::string& start);
/** Whether `path` is `folder` or in it, whichever separators each is written with, doubled or at the end too. */
bool IsAtOrIn(const std::string& path, const std::string& folder);

enum There { THERE_NOTHING, THERE_FILE, THERE_FOLDER, THERE_OTHER /* a device, a pipe */, THERE_UNKNOWN /* the system won't say */ };
There Look(const std::string& path);
bool IsFile(const std::string& path);
bool ReadText(const std::string& path, std::string* text);

bool MakeFolders(const std::string& path);
bool Rename(const std::string& from, const std::string& to, std::string* error);
bool Remove(const std::string& path);
/** Removes a folder and all in it; a link in it is removed itself, what it points to stays. */
bool RemoveTree(const std::string& path);

/** A file written in pieces, whole or not at all: to PATH + `suffix`, renamed over PATH by Finish. */
class Writer {
public:
    Writer() = default;
    Writer(const Writer&) = delete;
    Writer& operator=(const Writer&) = delete;
    ~Writer();  // an unfinished file is removed

    bool Open(const std::string& path, const std::string& suffix = ".tmp");
    bool Write(const void* data, size_t size);
    /** The bytes are on the disk and the file is closed; for a look at it (GetTempPath) before Finish. */
    bool Close();
    bool Finish();

    const std::string& GetTempPath() const { return temp_; }
    const std::string& GetError() const { return error_; }

private:
    bool Fail(const std::string& why);

    std::string path_, temp_, error_;
    FILE* file_ = nullptr;
    bool isOpen_ = false;  // the temporary file is ours
};

bool WriteWhole(const std::string& path, const void* data, size_t size, std::string* error);
bool WriteWhole(const std::string& path, const std::string& text, std::string* error);
/** The copy has the file's time too: dates of backups and "which is newer" are read from it. */
bool Copy(const std::string& from, const std::string& to, std::string* error);

/** The names in a folder, sorted; a folder that isn't there has none. */
bool ListNames(const std::string& folder, std::vector<std::string>* names, std::string* error);
struct ListOptions {
    std::function<bool(const std::string& path)> skips;  // a file or a folder; relative, with '/'
    bool hasFileLinks = true;                            // a link to a file counts as the file; one to a folder never
};
/** The files in a folder and the ones below, sorted. False: a part of it couldn't be read, so the list isn't whole. */
bool ListFiles(const std::string& folder, const ListOptions& options, std::vector<std::string>* files, std::string* error);

}  // namespace saves
}  // namespace pcc
