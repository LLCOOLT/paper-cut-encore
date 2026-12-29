#ifdef _WIN32

#include <windows.h>

#include "host_file.h"

namespace pce {
namespace host {
namespace {

HANDLE Native(File file) { return reinterpret_cast<HANDLE>(file); }

OVERLAPPED At(int64_t offset) {
    OVERLAPPED at = {};
    at.Offset = static_cast<DWORD>(offset);
    at.OffsetHigh = static_cast<DWORD>(offset >> 32);
    return at;
}

File Wrap(HANDLE handle) { return handle == INVALID_HANDLE_VALUE ? INVALID_FILE : reinterpret_cast<File>(handle); }

const DWORD SHARE = FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE;

}  // namespace

File Open(const std::filesystem::path& path, bool write) {
    return Wrap(CreateFileW(path.c_str(), write ? GENERIC_READ | GENERIC_WRITE : GENERIC_READ, SHARE, nullptr,
                            OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr));
}

File Create(const std::filesystem::path& path) {
    return Wrap(CreateFileW(path.c_str(), GENERIC_READ | GENERIC_WRITE, SHARE, nullptr, CREATE_NEW,
                            FILE_ATTRIBUTE_NORMAL, nullptr));
}

void Close(File file) { CloseHandle(Native(file)); }

int64_t ReadAt(File file, int64_t offset, void* buffer, size_t size) {
    size_t done = 0;
    while (done < size) {
        const size_t left = size - done;
        const DWORD step = left > 0x40000000 ? 0x40000000 : static_cast<DWORD>(left);
        OVERLAPPED at = At(offset + done);
        DWORD got = 0;
        if (!ReadFile(Native(file), static_cast<char*>(buffer) + done, step, &got, &at)) {
            if (GetLastError() == ERROR_HANDLE_EOF) {
                break;
            }
            return -1;
        }
        if (got == 0) {
            break;
        }
        done += got;
    }
    return static_cast<int64_t>(done);
}

bool WriteAt(File file, int64_t offset, const void* buffer, size_t size) {
    size_t done = 0;
    while (done < size) {
        const size_t left = size - done;
        const DWORD step = left > 0x40000000 ? 0x40000000 : static_cast<DWORD>(left);
        OVERLAPPED at = At(offset + done);
        DWORD put = 0;
        if (!WriteFile(Native(file), static_cast<const char*>(buffer) + done, step, &put, &at) || put == 0) {
            return false;
        }
        done += put;
    }
    return true;
}

int64_t Size(File file) {
    LARGE_INTEGER size;
    return GetFileSizeEx(Native(file), &size) ? size.QuadPart : -1;
}

bool SetSize(File file, int64_t size) {
    FILE_END_OF_FILE_INFO info;
    info.EndOfFile.QuadPart = size;
    return SetFileInformationByHandle(Native(file), FileEndOfFileInfo, &info, sizeof(info)) != 0;
}

bool Sync(File file) { return FlushFileBuffers(Native(file)) != 0; }

bool Rename(const std::filesystem::path& from, const std::filesystem::path& to) {
    // Virus scanners and indexers hold new files open for a moment, which makes a folder rename fail.
    for (int attempt = 0; attempt < 50; attempt++) {
        if (MoveFileExW(from.c_str(), to.c_str(), MOVEFILE_WRITE_THROUGH)) {
            return true;
        }
        Sleep(10);
    }
    return false;
}

}  // namespace host
}  // namespace pce

#endif
