#include "disk.h"

#include <algorithm>
#include <fstream>
#include <sstream>
#include <system_error>

#include "../base/system.h"
#include "pcc/file.h"
#include "pcc/path.h"
#include "system.h"

namespace fs = std::filesystem;

namespace pcc {
namespace saves {
namespace {

const int MAX_DEPTH = 32;
const char* const SIMULATED = "the disk is full (a test)";

Fault gFault;

bool IsAllowed(Action action, const std::string& path) { return !gFault || gFault(action, path); }

std::string ToText(const fs::path& path) {
    const auto text = path.u8string();
    return std::string(text.begin(), text.end());
}

/** With one '/' between its parts and none at the end. */
std::string Simplify(const std::string& path) {
    std::string simple;
    for (const char c : path) {
        if (!IsSeparator(c)) {
            simple += c;
        } else if (simple.empty() || simple.back() != '/') {
            simple += '/';
        }
    }
    if (simple.size() > 1 && simple.back() == '/') {
        simple.pop_back();
    }
    return simple;
}

bool AddFiles(const std::string& folder, const std::string& below, int depth, const ListOptions& options,
              std::vector<std::string>* files, std::string* error) {
    std::vector<std::string> names;
    if (depth > MAX_DEPTH) {
        SetError(error, "too many folders in each other: " + below);
        return false;
    }
    if (!ListNames(below.empty() ? folder : JoinPath(folder, below), &names, error)) {
        return false;
    }
    for (const std::string& name : names) {
        const std::string path = below.empty() ? name : below + "/" + name;
        const std::string full = JoinPath(folder, path);
        if (options.skips && options.skips(path)) {
            continue;
        }
        const There there = Look(full);
        if (there == THERE_UNKNOWN) {
            SetError(error, path + " can't be read");
            return false;
        }
        if (there == THERE_FILE) {
            if (options.hasFileLinks || !IsLink(full)) {
                files->push_back(path);
            }
        } else if (there == THERE_FOLDER && !IsLink(full)) {  // (one to a parent would go on without end)
            if (!AddFiles(folder, path, depth + 1, options, files, error)) {
                return false;
            }
        }
    }
    return true;
}

}  // namespace

void SetFault(Fault fault) { gFault = std::move(fault); }

fs::path ToPath(const std::string& path) {
    try {
        return fs::u8path(path);
    } catch (const std::exception&) {
        return fs::path();
    }
}

void SetError(std::string* error, const std::string& why) {
    if (error != nullptr) {
        *error = why;
    }
}

std::string GetFolder(const std::string& path) {
    return ToText(ToPath(path).parent_path());  // (by the system's rules: "a\\b" is one name outside Windows)
}

std::string GetName(const std::string& path) { return path.substr(path.find_last_of("/\\") + 1); }

bool EndsWith(const std::string& text, const std::string& end) {
    return text.size() >= end.size() && text.compare(text.size() - end.size(), end.size(), end) == 0;
}

bool BeginsWith(const std::string& text, const std::string& start) { return text.compare(0, start.size(), start) == 0; }

bool IsAtOrIn(const std::string& path, const std::string& folder) {
    const std::string at = Simplify(path), in = Simplify(folder);
    return !in.empty() && BeginsWith(at, in) && (at.size() == in.size() || in.back() == '/' || at[in.size()] == '/');
}

There Look(const std::string& path) {
    std::error_code error;
    const fs::path at = ToPath(path);
    if (at.empty()) {
        return THERE_NOTHING;
    }
    const fs::file_status status = fs::status(at, error);
    switch (status.type()) {
        case fs::file_type::not_found: return THERE_NOTHING;
        case fs::file_type::regular: return THERE_FILE;
        case fs::file_type::directory: return THERE_FOLDER;
        case fs::file_type::none:
        case fs::file_type::unknown: return THERE_UNKNOWN;
        default: return THERE_OTHER;
    }
}

bool IsFile(const std::string& path) { return Look(path) == THERE_FILE; }

bool ReadText(const std::string& path, std::string* text) {
    std::vector<uint8_t> bytes;
    const bool ok = ReadFile(path, &bytes);
    text->assign(bytes.begin(), bytes.end());
    return ok;
}

bool MakeFolders(const std::string& path) {
    if (path.empty() || Look(path) == THERE_FOLDER) {
        return true;
    }
    return IsAllowed(ACTION_FOLDER, path) && MakeFolder(path);
}

bool Rename(const std::string& from, const std::string& to, std::string* error) {
    if (!IsAllowed(ACTION_RENAME, to)) {
        SetError(error, SIMULATED);
        return false;
    }
    if (!ReplaceFile(from, to, true)) {
        SetError(error, GetSystemError());
        return false;
    }
    return true;
}

bool Remove(const std::string& path) { return IsAllowed(ACTION_REMOVE, path) && RemoveFile(path); }

bool RemoveTree(const std::string& path) {
    bool ok = true;
    if (Look(path) == THERE_FOLDER && !IsLink(path)) {
        std::vector<std::string> names;
        ok = ListNames(path, &names, nullptr);
        for (const std::string& name : names) {
            ok = RemoveTree(JoinPath(path, name)) && ok;
        }
    }
    return ok && Remove(path);
}

Writer::~Writer() {
    if (file_ != nullptr) {
        fclose(file_);
    }
    if (isOpen_) {
        Remove(temp_);
    }
}

bool Writer::Fail(const std::string& why) {
    if (error_.empty()) {  // (the first failure's: not the clean-up's)
        error_ = why;
    }
    return false;
}

bool Writer::Open(const std::string& path, const std::string& suffix) {
    path_ = path;
    temp_ = path + suffix;
    if (!IsAllowed(ACTION_OPEN, temp_)) {
        return Fail(SIMULATED);
    }
    file_ = OpenFile(temp_, "wb");
    if (file_ == nullptr) {
        return Fail(GetSystemError());
    }
    isOpen_ = true;
    return true;
}

bool Writer::Write(const void* data, size_t size) {
    if (file_ == nullptr || !error_.empty()) {
        return Fail("the file isn't open");
    }
    if (size == 0) {
        return true;
    }
    if (!IsAllowed(ACTION_WRITE, temp_)) {
        fwrite(data, 1, size / 2, file_);
        return Fail(SIMULATED);
    }
    return fwrite(data, 1, size, file_) == size || Fail(GetSystemError());
}

bool Writer::Close() {
    if (file_ == nullptr) {
        return Fail("the file isn't open");
    }
    if (error_.empty()) {
        if (!IsAllowed(ACTION_SYNC, temp_)) {
            Fail(SIMULATED);
        } else if (fflush(file_) != 0 || !SyncFile(file_)) {
            Fail(GetSystemError());
        }
    }
    // (a full disk or a removed SD card can show up only here: never renamed in)
    if (fclose(file_) != 0) {
        Fail(GetSystemError());
    }
    file_ = nullptr;
    return error_.empty();
}

bool Writer::Finish() {
    if (file_ != nullptr) {
        Close();
    }
    if (!error_.empty() || !isOpen_) {
        return Fail("the file isn't open");
    }
    std::string why;
    if (!Rename(temp_, path_, &why)) {
        return Fail(why);
    }
    isOpen_ = false;
    return true;
}

bool WriteWhole(const std::string& path, const void* data, size_t size, std::string* error) {
    Writer writer;
    if (writer.Open(path) && writer.Write(data, size) && writer.Finish()) {
        return true;
    }
    SetError(error, writer.GetError());
    return false;
}

bool WriteWhole(const std::string& path, const std::string& text, std::string* error) {
    return WriteWhole(path, text.data(), text.size(), error);
}

bool Copy(const std::string& from, const std::string& to, std::string* error) {
    Writer writer;
    FILE* file = OpenFile(from, "rb");
    if (file == nullptr) {
        SetError(error, GetSystemError());
        return false;
    }
    uint64_t size = 0, copied = 0;
    GetFileKind(from, &size);
    std::vector<char> piece(1 << 18);
    bool ok = writer.Open(to);
    for (size_t got; ok && (got = fread(piece.data(), 1, piece.size(), file)) > 0;) {
        ok = writer.Write(piece.data(), got);
        copied += got;
    }
    std::string why = writer.GetError();
    if (ok && (ferror(file) != 0 || copied != size)) {
        why = "the copy came out short";
        ok = false;
    }
    fclose(file);
    if (ok && writer.Close()) {
        std::error_code ignored;
        const auto time = fs::last_write_time(ToPath(from), ignored);
        if (!ignored) {
            fs::last_write_time(ToPath(writer.GetTempPath()), time, ignored);
        }
        if (writer.Finish()) {
            return true;
        }
    }
    SetError(error, why.empty() ? writer.GetError() : why);
    return false;
}

bool ListNames(const std::string& folder, std::vector<std::string>* names, std::string* error) {
    names->clear();
    if (Look(folder) == THERE_NOTHING) {
        return true;
    }
    std::error_code code;
    try {
        for (fs::directory_iterator it(ToPath(folder), code), end; !code && it != end; it.increment(code)) {
            names->push_back(ToText(it->path().filename()));
        }
    } catch (const std::exception&) {  // (a name that is no text)
        code = std::make_error_code(std::errc::illegal_byte_sequence);
    }
    if (code) {
        names->clear();
        SetError(error, "the folder " + folder + " can't be read");
        return false;
    }
    std::sort(names->begin(), names->end());
    return true;
}

bool ListFiles(const std::string& folder, const ListOptions& options, std::vector<std::string>* files, std::string* error) {
    files->clear();
    if (!AddFiles(folder, "", 0, options, files, error)) {
        files->clear();
        return false;
    }
    std::sort(files->begin(), files->end());
    return true;
}

}  // namespace saves
}  // namespace pcc
