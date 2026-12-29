#include "disc_files.h"

#include <string.h>

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <map>
#include <mutex>

#include "linked_gamecube.h"
#include "nn/settings/settings_Language.h"
#include "port/settings.h"
#include "script/game.h"

namespace linked {
namespace {

namespace stdfs = std::filesystem;

const uint32_t MAGIC = 0xC2339F3D, MAGIC_AT = 0x1c, FILES_AT = 0x424;
const uint32_t LIST_MAX = 4 << 20;  // the disc's list of files is much smaller
const uint32_t FILE_MAX = 32 << 20;

struct Entry {
    std::string path;  // the file on this device: the image, or the file itself
    int64_t offset = 0, size = 0;
};
std::recursive_mutex& s_Lock = *new std::recursive_mutex;
std::map<std::string, Entry>& s_Files = *new std::map<std::string, Entry>;
std::string& s_Source = *new std::string;
unsigned s_Generation = 0;

uint32_t Read32(const uint8_t* p) { return static_cast<uint32_t>(p[0]) << 24 | static_cast<uint32_t>(p[1]) << 16 | static_cast<uint32_t>(p[2]) << 8 | p[3]; }

void ReadImage(const std::string& path) {
    std::ifstream file(stdfs::u8path(path), std::ios::binary);
    uint8_t head[FILES_AT + 8];
    if (!file.read(reinterpret_cast<char*>(head), sizeof(head)) || Read32(head + MAGIC_AT) != MAGIC) {
        return;
    }
    const uint32_t size = Read32(head + FILES_AT + 4);
    if (size < 12 || size > LIST_MAX) {
        return;
    }
    std::vector<uint8_t> list(size);
    file.seekg(Read32(head + FILES_AT));
    if (!file.read(reinterpret_cast<char*>(list.data()), size)) {
        return;
    }
    const uint32_t count = Read32(&list[8]);
    if (count > size / 12) {
        return;
    }
    const char* const names = reinterpret_cast<const char*>(list.data()) + 12 * static_cast<size_t>(count);
    const size_t namesSize = size - 12 * static_cast<size_t>(count);
    // A folder's third number is the entry that comes after everything in it.
    std::vector<std::pair<uint32_t, std::string>> folders = {{count, ""}};
    for (uint32_t i = 1; i < count; i++) {
        while (folders.size() > 1 && i >= folders.back().first) {
            folders.pop_back();
        }
        const uint8_t* const entry = &list[12 * static_cast<size_t>(i)];
        const uint32_t name = Read32(entry) & 0xffffff;
        if (name >= namesSize) {
            continue;
        }
        const std::string whole = folders.back().second + std::string(names + name, strnlen(names + name, namesSize - name));
        if (entry[0] != 0) {
            folders.emplace_back(Read32(entry + 8), whole + "/");
        } else {
            s_Files[whole] = {path, Read32(entry + 4), Read32(entry + 8)};
        }
    }
}

void ReadFolder(const std::string& path) {
    for (const char* below : {"files", "DATA/files", ""}) {
        const stdfs::path root = stdfs::u8path(path) / below;
        std::error_code error;
        if (!stdfs::is_directory(root / "msg", error) && !stdfs::is_directory(root / "a", error)) {
            continue;
        }
        const size_t cut = root.generic_u8string().size() + (*below != '\0' || path.back() != '/' ? 1 : 0);
        for (stdfs::recursive_directory_iterator it(root, error); !error && it != stdfs::recursive_directory_iterator(); it.increment(error)) {
            if (it->is_regular_file(error)) {
                const std::string whole = it->path().generic_u8string();
                s_Files[whole.substr(std::min(cut, whole.size()))] = {it->path().u8string(), 0, static_cast<int64_t>(it->file_size(error))};
            }
        }
        return;
    }
}

/** Under the lock: the list belongs to the disc that is linked now. */
void Update() {
    const std::string source = GetGameCubeTracks() > 0 ? GetGameCubeSource() : "";
    if (source == s_Source) {
        return;
    }
    s_Source = source;
    s_Files.clear();
    s_Generation++;
    std::error_code error;
    if (source.empty()) {
        return;
    }
    if (stdfs::is_directory(stdfs::u8path(source), error)) {
        ReadFolder(source);
    } else {
        ReadImage(source);
    }
    fprintf(stderr, "[gc disc] %d files\n", static_cast<int>(s_Files.size()));
}

}  // namespace

bool HasDisc() {
    const std::lock_guard<std::recursive_mutex> lock(s_Lock);
    Update();
    return !s_Files.empty();
}

unsigned GetDiscGeneration() {
    const std::lock_guard<std::recursive_mutex> lock(s_Lock);
    Update();
    return s_Generation;
}

std::vector<uint8_t> ReadDiscFile(const std::string& path) {
    Entry entry;
    {
        const std::lock_guard<std::recursive_mutex> lock(s_Lock);
        Update();
        const auto found = s_Files.find(path);
        if (found == s_Files.end() || found->second.size <= 0 || found->second.size > FILE_MAX) {
            return {};
        }
        entry = found->second;
    }
    std::ifstream file(stdfs::u8path(entry.path), std::ios::binary);
    std::vector<uint8_t> data(static_cast<size_t>(entry.size));
    file.seekg(entry.offset);
    if (!file.read(reinterpret_cast<char*>(data.data()), static_cast<std::streamsize>(data.size()))) {
        data.clear();
    }
    return data;
}

bool HasDiscFile(const std::string& path) {
    const std::lock_guard<std::recursive_mutex> lock(s_Lock);
    Update();
    return s_Files.count(path) != 0;
}

std::vector<std::string> ListDiscFiles(const std::string& start) {
    const std::lock_guard<std::recursive_mutex> lock(s_Lock);
    Update();
    std::vector<std::string> paths;
    for (auto it = s_Files.lower_bound(start); it != s_Files.end() && it->first.compare(0, start.size(), start) == 0; ++it) {
        paths.push_back(it->first);
    }
    return paths;
}

std::string GetDiscTextFolder(bool* isJapanese) {
    // The European disc has a folder for each of its languages, the others one alone.
    std::vector<const char*> wanted;
    switch (sys::g_Language) {
    case nn::settings::Language_Japanese: wanted = {"msg/gor_00.txt"}; break;
    case nn::settings::Language_German: wanted = {"msg/DE/"}; break;
    case nn::settings::Language_French:
    case nn::settings::Language_CanadianFrench: wanted = {"msg/FR/"}; break;
    case nn::settings::Language_Spanish:
    case nn::settings::Language_LatinAmericanSpanish: wanted = {"msg/SP/"}; break;
    case nn::settings::Language_Italian: wanted = {"msg/IT/"}; break;
    case nn::settings::Language_AmericanEnglish:
    case nn::settings::Language_BritishEnglish: wanted = {"msg/US/"}; break;
    default: break;
    }
    for (const char* const folder : wanted) {
        if (!ListDiscFiles(folder).empty()) {
            *isJapanese = sys::g_Language == nn::settings::Language_Japanese;  // (that disc has its one language in "msg" itself)
            return *isJapanese ? "msg/" : folder;
        }
    }
    return "";
}

bool IsOriginal(const char* key) {
    const int* const all = portSettingsFind("disc_look");
    const int* const part = portSettingsFind(key);
    return all != nullptr && *all != 0 && part != nullptr && *part != 0 && HasDisc();
}

}  // namespace linked
