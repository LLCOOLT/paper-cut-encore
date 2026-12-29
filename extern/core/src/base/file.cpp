#include "pcc/file.h"

#include <algorithm>
#include <filesystem>
#include <system_error>

#include "system.h"

namespace pcc {
namespace {

const size_t STEP = 64 * 1024;

/** False: the path is not UTF-8. */
bool ToPath(const std::string& path, std::filesystem::path* out) {
    try {
        *out = std::filesystem::u8path(path);
        return !path.empty();
    } catch (const std::exception&) {
        return false;
    }
}

void SetError(std::string* error, const std::string& why) {
    if (error != nullptr) {
        *error = why;
    }
}

}  // namespace

bool ReadFile(const std::string& path, std::vector<uint8_t>* out, uint64_t maxBytes) {
    out->clear();
    uint64_t size = 0;
    if (GetFileKind(path, &size) != KIND_FILE || size > maxBytes) {
        return false;
    }
    FILE* file = OpenFile(path, "rb");
    if (file == nullptr) {
        return false;
    }
    // (in steps, stopping past the cap: a file grown since the check is still never read whole)
    bool ok = true;
    std::vector<uint8_t> step(STEP);
    out->reserve(size_t(size));
    for (;;) {
        const size_t got = fread(step.data(), 1, step.size(), file);
        if (got == 0) {
            ok = ferror(file) == 0;
            break;
        }
        if (got > maxBytes - out->size()) {
            ok = false;
            break;
        }
        out->insert(out->end(), step.begin(), step.begin() + std::ptrdiff_t(got));
    }
    fclose(file);
    if (!ok) {
        out->clear();
    }
    return ok;
}

bool WriteFile(const std::string& path, const void* data, size_t size, Sync sync, std::string* error) {
    const std::string temp = path + ".tmp";
    FILE* file = path.empty() ? nullptr : OpenFile(temp, "wb");
    if (file == nullptr) {
        SetError(error, path.empty() ? "no path" : GetSystemError());
        return false;
    }
    std::string why;  // (kept from the first failure: not the clean-up's)
    bool ok = (size == 0 || fwrite(data, 1, size, file) == size) && fflush(file) == 0 && (sync == NO_SYNC || SyncFile(file));
    if (!ok) {
        why = GetSystemError();
    }
    // (a full disk or a removed SD card can show up only here: never renamed in)
    if (fclose(file) != 0 && ok) {
        why = GetSystemError();
        ok = false;
    }
    if (ok) {
        if (ReplaceFile(temp, path, sync == SYNC)) {
            return true;
        }
        why = GetSystemError();
    }
    RemoveFile(temp);
    SetError(error, why);
    return false;
}

bool WriteFile(const std::string& path, const std::string& text, Sync sync, std::string* error) {
    return WriteFile(path, text.data(), text.size(), sync, error);
}

FileKind GetFileKind(const std::string& path, uint64_t* size) {
    if (size != nullptr) {
        *size = 0;
    }
    std::filesystem::path at;
    std::error_code error;
    if (!ToPath(path, &at)) {
        return KIND_NONE;
    }
    const std::filesystem::file_status status = std::filesystem::status(at, error);
    if (!std::filesystem::exists(status)) {
        return KIND_NONE;
    }
    if (std::filesystem::is_directory(status)) {
        return KIND_FOLDER;
    }
    if (size != nullptr) {
        const uintmax_t bytes = std::filesystem::file_size(at, error);
        *size = error ? 0 : uint64_t(bytes);
    }
    return KIND_FILE;
}

bool MakeFolder(const std::string& path) {
    std::filesystem::path at;
    std::error_code error;
    if (!ToPath(path, &at)) {
        return false;
    }
    std::filesystem::create_directories(at, error);
    return GetFileKind(path) == KIND_FOLDER;
}

bool RenameFile(const std::string& from, const std::string& to) { return ReplaceFile(from, to, true); }

bool RemoveFile(const std::string& path) {
    std::filesystem::path at;
    std::error_code error;
    if (!ToPath(path, &at)) {
        return false;
    }
    std::filesystem::remove(at, error);
    return !error;
}

}  // namespace pcc
