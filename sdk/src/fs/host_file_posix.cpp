#ifndef _WIN32

#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <sys/stat.h>
#include <unistd.h>

#include "host_file.h"

namespace pce {
namespace host {

File Open(const std::filesystem::path& path, bool write) {
    return open(path.c_str(), (write ? O_RDWR : O_RDONLY) | O_CLOEXEC);
}

File Create(const std::filesystem::path& path) {
    return open(path.c_str(), O_RDWR | O_CREAT | O_EXCL | O_CLOEXEC, 0644);
}

void Close(File file) { close(static_cast<int>(file)); }

int64_t ReadAt(File file, int64_t offset, void* buffer, size_t size) {
    size_t done = 0;
    while (done < size) {
        const ssize_t got = pread(static_cast<int>(file), static_cast<char*>(buffer) + done, size - done, offset + done);
        if (got < 0 && errno == EINTR) {
            continue;
        }
        if (got < 0) {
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
        const ssize_t put =
            pwrite(static_cast<int>(file), static_cast<const char*>(buffer) + done, size - done, offset + done);
        if (put < 0 && errno == EINTR) {
            continue;
        }
        if (put <= 0) {
            return false;
        }
        done += put;
    }
    return true;
}

int64_t Size(File file) {
    struct stat info;
    return fstat(static_cast<int>(file), &info) == 0 ? info.st_size : -1;
}

bool SetSize(File file, int64_t size) { return ftruncate(static_cast<int>(file), size) == 0; }

bool Sync(File file) {
#ifdef __APPLE__
    // fsync alone leaves the data in the drive's cache on Apple systems.
    if (fcntl(static_cast<int>(file), F_FULLFSYNC) == 0) {
        return true;
    }
#endif
    return fsync(static_cast<int>(file)) == 0;
}

bool Rename(const std::filesystem::path& from, const std::filesystem::path& to) {
    if (rename(from.c_str(), to.c_str()) != 0) {
        return false;
    }
    // The new name is on the disk only once its folder is.
    const int folder = open(to.parent_path().c_str(), O_RDONLY | O_CLOEXEC);
    if (folder >= 0) {
        fsync(folder);
        close(folder);
    }
    return true;
}

}  // namespace host
}  // namespace pce

#endif
