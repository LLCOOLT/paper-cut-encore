#include "known_games.h"

#include <filesystem>
#include <fstream>
#include <mutex>
#include <utility>
#include <vector>

#if defined(__APPLE__)
#include <TargetConditionals.h>
#if defined(PCE_USE_SDL3) && defined(TARGET_OS_IPHONE) && TARGET_OS_IPHONE
#define KEEPS_SHORT_PATHS 1
extern "C" void pce_ios_store_path(const char* path, char* out, size_t size);
extern "C" void pce_ios_resolve_path(const char* stored, char* out, size_t size);
#endif
#endif

namespace pce {
namespace host {
namespace {

namespace stdfs = std::filesystem;

std::mutex s_Mutex;  // (the launcher looks at a copy on a thread of its own)

std::vector<std::string> ReadLines(const std::string& data, const char* name) {
    std::vector<std::string> lines;
    std::ifstream file(stdfs::u8path(data) / name);
    for (std::string line; std::getline(file, line);) {
        if (!line.empty() && line.back() == '\r') {
            line.pop_back();
        }
        lines.push_back(line);
    }
    return lines;
}

void WriteLines(const std::string& data, const char* name, const std::vector<std::string>& lines) {
    std::ofstream file(stdfs::u8path(data) / name, std::ios::trunc);
    for (const std::string& line : lines) {
        file << line << '\n';
    }
}

/** One spelling for a place that may come with other slashes, or with one at its end. */
std::string GetKey(const std::string& game) {
    std::string key = stdfs::u8path(game).lexically_normal().generic_u8string();
    while (key.size() > 1 && key.back() == '/') {
        key.pop_back();
    }
    return key;
}

typedef std::vector<std::pair<std::string, std::string>> Updates;  // the game and its update, as they are kept

Updates ReadUpdates(const std::string& data) {
    Updates updates;
    for (const std::string& line : ReadLines(data, "updates.txt")) {
        const size_t tab = line.find('\t');
        if (tab != std::string::npos && tab + 1 < line.size()) {
            updates.push_back({line.substr(0, tab), line.substr(tab + 1)});
        }
    }
    return updates;
}

}  // namespace

std::string StoreRememberedPath(const std::string& path) {
#if KEEPS_SHORT_PATHS
    char out[4096] = {};
    pce_ios_store_path(path.c_str(), out, sizeof(out));
    return out;
#else
    return path;
#endif
}

std::string ResolveRememberedPath(const std::string& stored) {
#if KEEPS_SHORT_PATHS
    char out[4096] = {};
    pce_ios_resolve_path(stored.c_str(), out, sizeof(out));
    return out;
#else
    return stored;
#endif
}

std::string GetLastGame(const std::string& data) {
    std::lock_guard<std::mutex> lock(s_Mutex);
    for (const std::string& line : ReadLines(data, "games.txt")) {
        if (!line.empty()) {
            return ResolveRememberedPath(line);
        }
    }
    return "";
}

void SetLastGame(const std::string& data, const std::string& game) {
    std::error_code error;
    std::vector<std::string> lines = {StoreRememberedPath(game)};
    if (!stdfs::is_directory(stdfs::u8path(game), error)) {
        lines.insert(lines.begin(), "");
    }
    std::lock_guard<std::mutex> lock(s_Mutex);
    WriteLines(data, "games.txt", lines);
}

std::string GetUpdateOf(const std::string& data, const std::string& game) {
    if (data.empty()) {
        return "";
    }
    const std::string kept = game.empty() ? "" : StoreRememberedPath(game);
    std::lock_guard<std::mutex> lock(s_Mutex);
    for (const auto& pair : ReadUpdates(data)) {
        if (GetKey(pair.first) == GetKey(kept)) {
            return ResolveRememberedPath(pair.second);
        }
    }
    return "";
}

void SetUpdateOf(const std::string& data, const std::string& game, const std::string& update) {
    const std::string kept = game.empty() ? "" : StoreRememberedPath(game);
    std::lock_guard<std::mutex> lock(s_Mutex);
    const Updates before = ReadUpdates(data);
    std::vector<std::string> lines;
    for (const auto& pair : before) {
        if (GetKey(pair.first) != GetKey(kept)) {
            lines.push_back(pair.first + '\t' + pair.second);
        }
    }
    if (!update.empty()) {
        lines.push_back(kept + '\t' + StoreRememberedPath(update));
    }
    if (!before.empty() || !lines.empty()) {
        WriteLines(data, "updates.txt", lines);
    }
}

}  // namespace host
}  // namespace pce
