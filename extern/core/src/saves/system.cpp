// The one file of this module with system headers and system differences.
#include "system.h"

#include <stdio.h>

#include "pcc/path.h"

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
// (after windows.h)
#include <bcrypt.h>
#include <sys/stat.h>
#include <sys/types.h>
#else
#include <stdlib.h>
#include <sys/stat.h>
#endif

namespace pcc {
namespace saves {

#ifdef _WIN32

namespace {

std::wstring Widen(const std::string& text) {
    const int size = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, text.c_str(), -1, nullptr, 0);
    if (size <= 0) {
        return std::wstring();
    }
    std::wstring wide(size_t(size), L'\0');
    MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, text.c_str(), -1, &wide[0], size);
    wide.pop_back();  // the end's zero
    return wide;
}

}  // namespace

bool GetRandom(uint8_t* bytes, size_t size) {
    return BCryptGenRandom(nullptr, bytes, ULONG(size), BCRYPT_USE_SYSTEM_PREFERRED_RNG) == 0;
}

bool IsLink(const std::string& path) {
    WIN32_FIND_DATAW found;
    const HANDLE handle = FindFirstFileW(Widen(path).c_str(), &found);
    if (handle == INVALID_HANDLE_VALUE) {
        return false;
    }
    FindClose(handle);
    // (only links and junctions: a cloud folder's placeholders are reparse points too)
    return (found.dwFileAttributes & FILE_ATTRIBUTE_REPARSE_POINT) != 0 &&
           (found.dwReserved0 == IO_REPARSE_TAG_SYMLINK || found.dwReserved0 == IO_REPARSE_TAG_MOUNT_POINT);
}

bool IsLockedByMark(const std::string& path) {
    const DWORD marks = GetFileAttributesW(Widen(path).c_str());
    return marks != INVALID_FILE_ATTRIBUTES && (marks & FILE_ATTRIBUTE_READONLY) != 0 && (marks & FILE_ATTRIBUTE_DIRECTORY) == 0;
}

bool GetModifiedTime(const std::string& path, int64_t* seconds) {
    struct _stat64 info;
    if (_wstat64(Widen(path).c_str(), &info) != 0) {
        return false;
    }
    *seconds = int64_t(info.st_mtime);
    return true;
}

tm ToLocalTime(int64_t seconds) {
    const __time64_t time = seconds;
    tm local = {};
    _localtime64_s(&local, &time);
    return local;
}

// (a name with one of * ? " < > |, from a phone, can't be written either: left out like the others, where it would
// otherwise stop the whole restore)
bool CanPut(const std::string& path) { return IsPathPlain(path); }

#else

bool GetRandom(uint8_t* bytes, size_t size) {
#ifdef __APPLE__
    arc4random_buf(bytes, size);
    return true;
#else
    FILE* file = fopen("/dev/urandom", "rb");
    if (file == nullptr) {
        return false;
    }
    const bool ok = fread(bytes, 1, size, file) == size;
    fclose(file);
    return ok;
#endif
}

bool IsLink(const std::string& path) {
    struct stat info;
    return lstat(path.c_str(), &info) == 0 && S_ISLNK(info.st_mode);
}

bool IsLockedByMark(const std::string&) { return false; }

bool GetModifiedTime(const std::string& path, int64_t* seconds) {
    struct stat info;
    if (stat(path.c_str(), &info) != 0) {
        return false;
    }
    *seconds = int64_t(info.st_mtime);
    return true;
}

tm ToLocalTime(int64_t seconds) {
    const time_t time = time_t(seconds);
    tm local = {};
    localtime_r(&time, &local);
    return local;
}

bool CanPut(const std::string& path) {
    if (path.empty() || path[0] == '/' || path.find_first_of(std::string("\n\r\t\0", 4)) != std::string::npos) {
        return false;
    }
    return ("/" + path + "/").find("/../") == std::string::npos;
}

#endif

bool HasAppFolders() {
#ifdef __APPLE__
    return true;
#else
    return false;
#endif
}

}  // namespace saves
}  // namespace pcc
