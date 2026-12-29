#pragma once
// What each system does its own way, for the other files of this folder. All of it is in system.cpp.

#include <stdio.h>

#include <string>

namespace pcc {

/** fopen with a UTF-8 path. */
FILE* OpenFile(const std::string& path, const char* mode);
/** What was written to the file, on the disk itself. Flush it first. */
bool SyncFile(FILE* file);
/** Renames over an existing file too. `waits`: until the disk has it, where the system can. */
bool ReplaceFile(const std::string& from, const std::string& to, bool waits);
/** The last call's error in words. */
std::string GetSystemError();

}  // namespace pcc
