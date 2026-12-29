#pragma once
// Whole files read and written. Paths are UTF-8 on every system: Windows' own narrow calls read them in the ANSI code
// page, where an account named "José" never had a file written.

#include <stddef.h>
#include <stdint.h>

#include <string>
#include <vector>

namespace pcc {

/** The file's bytes. False, with none: it can't be read, is a folder or has more than `maxBytes`; never reads more than
 *  one step past those, even when the file grows meanwhile. */
bool ReadFile(const std::string& path, std::vector<uint8_t>* out, uint64_t maxBytes = UINT64_MAX);

/** How WriteFile leaves the file. SYNC (saves, lists, settings: anything written on a player's action): on the disk
 *  before the rename, so a power cut just after can't leave an empty file in its place. NO_SYNC, for small files
 *  written often or worth little: the rename alone keeps them whole against a crash; a physical flush each time would
 *  stall the caller on a slow disk or SD card. */
enum Sync { SYNC, NO_SYNC };

/** Writes the file whole or not at all: to PATH.tmp, then renamed over PATH. A file rewritten in place is left empty or
 *  cut short when the process dies half way (a phone's system ending the app, a flat battery, a crash on another
 *  thread). False: the old file is as it was, no .tmp is left, and `error`, if given, says why. */
bool WriteFile(const std::string& path, const void* data, size_t size, Sync sync = SYNC, std::string* error = nullptr);
bool WriteFile(const std::string& path, const std::string& text, Sync sync = SYNC, std::string* error = nullptr);

enum FileKind { KIND_NONE, KIND_FILE, KIND_FOLDER };

/** What is at the path; `size`, if given, gets a file's bytes, else 0. */
FileKind GetFileKind(const std::string& path, uint64_t* size = nullptr);
/** Makes the folder and those above it. True: it is there now. */
bool MakeFolder(const std::string& path);
/** Renames a file, over one that is at `to` too. */
bool RenameFile(const std::string& from, const std::string& to);
/** Removes a file or an empty folder. True: there is none now. */
bool RemoveFile(const std::string& path);

}  // namespace pcc
