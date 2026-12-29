#include "files.h"

#include <algorithm>
#include <system_error>

#include "pcc/path.h"
#include "system.h"

namespace pcc {
namespace {

namespace fs = std::filesystem;

std::string ToText(const fs::path& path) {
    const auto text = path.u8string();
    return std::string(text.begin(), text.end());
}

fs::file_type GetType(const std::string& path) {
    std::error_code error;
    return fs::symlink_status(ToPath(path), error).type();
}

/** (With the system's own names: a player's file can have one that UTF-8 can't hold.) */
void RemoveTreeAt(const fs::path& path) {
    std::error_code error;
    if (fs::symlink_status(path, error).type() == fs::file_type::directory && !IsJunction(path)) {
        std::vector<fs::path> entries;
        for (fs::directory_iterator at(path, error), end; !error && at != end; at.increment(error)) {
            entries.push_back(at->path());
        }
        for (const fs::path& entry : entries) {
            RemoveTreeAt(entry);
        }
    }
    fs::remove(path, error);
}

}  // namespace

fs::path ToPath(const std::string& path) { return fs::u8path(path); }

std::string GetParent(const std::string& path) {
    const size_t at = path.find_last_of("/\\");
    return at == std::string::npos ? "." : path.substr(0, at);
}

bool Exists(const std::string& path) {
    const fs::file_type type = GetType(path);
    return type != fs::file_type::not_found && type != fs::file_type::none;
}

std::vector<std::string> ListFolder(const std::string& path) {
    std::vector<std::string> names;
    std::error_code error;
    for (fs::directory_iterator at(ToPath(path), error), end; !error && at != end; at.increment(error)) {
        try {
            names.push_back(ToText(at->path().filename()));
        } catch (const std::exception&) {  // (Windows: a name that is no valid UTF-16 has none in UTF-8)
        }
    }
    std::sort(names.begin(), names.end());
    return names;
}

void RemoveTree(const std::string& path) { RemoveTreeAt(ToPath(path)); }

bool Move(const std::string& from, const std::string& to, std::string* why) {
    std::error_code error;
    fs::rename(ToPath(from), ToPath(to), error);
    if (error) {
        *why = error.message();
    }
    return !error;
}

std::string TrimEnd(std::string path) {
    while (path.size() > 1 && IsSeparator(path.back())) {
        path.pop_back();
    }
    return path;
}

bool IsSamePath(const std::string& a, const std::string& b) {
    std::string paths[2] = {TrimEnd(a), TrimEnd(b)};
    for (std::string& path : paths) {
        for (char& c : path) {
            c = c == '\\' ? '/' : IsWindows() && c >= 'A' && c <= 'Z' ? char(c + 32) : c;
        }
    }
    return paths[0] == paths[1];
}

}  // namespace pcc
