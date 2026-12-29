#include "mod_list.h"

#include <stdio.h>

#include <algorithm>
#include <fstream>
#include <iterator>
#include <set>

#include "framework/kit.h"
#include "mods/mods.h"
#include "pcc/json.h"

namespace pce {
namespace code_mods {
namespace {

namespace stdfs = std::filesystem;
using pcc::json::Json;

const char OPTIONS_FILE[] = "mod_options.txt";  // "ID KEY = NUMBER"
const int DEPTH_MAX = 8;                        // folders in "lua"
const size_t FILE_SIZE_MAX = 4 << 20;

#if defined(_WIN32) && defined(__aarch64__)
const char SYSTEM[] = "windows-arm64", LIBRARY_ENDING[] = ".dll";
#elif defined(_WIN32)
const char SYSTEM[] = "windows-x64", LIBRARY_ENDING[] = ".dll";
#elif defined(__APPLE__)
const char SYSTEM[] = "macos", LIBRARY_ENDING[] = ".dylib";
#elif defined(__ANDROID__)
const char SYSTEM[] = "android-arm64", LIBRARY_ENDING[] = ".so";
#elif defined(__aarch64__)
const char SYSTEM[] = "linux-arm64", LIBRARY_ENDING[] = ".so";
#else
const char SYSTEM[] = "linux-x64", LIBRARY_ENDING[] = ".so";
#endif

std::string ReadFile(const stdfs::path& path) {
    std::error_code error;
    if (stdfs::file_size(path, error) > FILE_SIZE_MAX || error) {
        return std::string();
    }
    std::ifstream file(path, std::ios::binary);
    return std::string(std::istreambuf_iterator<char>(file), std::istreambuf_iterator<char>());
}

/** The entries of a folder in the order of their names. */
std::vector<stdfs::path> List(const stdfs::path& folder) {
    std::vector<stdfs::path> entries;
    std::error_code error;
    for (stdfs::directory_iterator it(folder, error); !error && it != stdfs::directory_iterator(); it.increment(error)) {
        entries.push_back(it->path());
    }
    std::sort(entries.begin(), entries.end());
    return entries;
}

template <class Function>
void VisitLuaFiles(const stdfs::path& folder, const std::string& name, int depth, const Function& visit) {
    for (const stdfs::path& path : List(folder)) {
        std::error_code error;
        const stdfs::file_status status = stdfs::symlink_status(path, error);
        const std::string next = name + "/" + path.filename().u8string();
        if (stdfs::is_directory(status) && depth < DEPTH_MAX) {
            VisitLuaFiles(path, next, depth + 1, visit);
        } else if (stdfs::is_regular_file(status) && path.extension() == ".lua") {
            visit(path, next);
        }
    }
}

int ToNumber(const Json* value, int fallback) {
    if (value == nullptr) {
        return fallback;
    }
    return value->type == Json::Bool ? value->b : value->type == Json::Number && value->n > -1e9 && value->n < 1e9 ? static_cast<int>(value->n) : fallback;
}

void ReadOptions(const Json& list, Mod* mod) {
    for (const Json& item : list.items) {
        ModOption option;
        option.key = item.GetString("key");
        option.label = item.GetString("label");
        const std::string type = item.GetString("type");
        option.kind = type == "int" ? ModOption::KIND_NUMBER : type == "choice" ? ModOption::KIND_CHOICE : ModOption::KIND_SWITCH;
        if (const Json* choices = item.Get("choices")) {
            for (const Json& choice : choices->items) {
                option.choices.push_back(choice.s);
            }
        }
        if (option.kind != ModOption::KIND_SWITCH) {
            option.maximum = option.kind == ModOption::KIND_CHOICE ? static_cast<int>(option.choices.size()) - 1 : ToNumber(item.Get("max"), 100);
            option.minimum = option.kind == ModOption::KIND_CHOICE ? 0 : ToNumber(item.Get("min"), 0);
        }
        option.standard = ToNumber(item.Get("default"), option.minimum);
        // The file of the values is made of words and lines.
        if (option.key.empty() || option.key.find_first_of(" \t\r\n=") != std::string::npos || option.maximum < option.minimum) {
            fprintf(stderr, "[mod] %s: mod.json has an option that can't be read\n", mod->id.c_str());
            continue;
        }
        option.label = option.label.empty() ? option.key : option.label;
        option.standard = std::min(std::max(option.standard, option.minimum), option.maximum);
        mod->options.push_back(option);
    }
}

Mod ReadMod(const stdfs::path& folder, const std::string& name) {
    Mod mod;
    mod.folder = folder;
    mod.id = mod.name = name;
    std::error_code error;
    if (stdfs::exists(folder / "mod.json", error)) {
        Json json;
        std::string reason;
        if (!pcc::json::Parse(ReadFile(folder / "mod.json"), &json, &reason) || json.type != Json::Object) {
            fprintf(stderr, "[mod] %s: mod.json can't be read: %s\n", mod.id.c_str(), reason.c_str());
        } else {
            const std::string id = json.GetString("id"), title = json.GetString("name");
            mod.id = id.empty() ? mod.id : id;
            mod.name = title.empty() ? mod.name : title;
            mod.version = json.GetString("version");
            mod.author = json.GetString("author");
            if (const Json* options = json.Get("options")) {
                ReadOptions(*options, &mod);
            }
        }
    }
    std::replace_if(mod.id.begin(), mod.id.end(), [](char c) { return c == ' ' || c == '\t' || c == '\n' || c == '\r' || c == '='; }, '_');
    mod.hasLua = stdfs::is_regular_file(folder / "lua" / "main.lua", error);
    for (const stdfs::path& path : List(folder / "lib" / SYSTEM)) {
        if (mod.library.empty() && path.extension() == LIBRARY_ENDING) {
            mod.library = path;
        }
    }
    mod.hasOtherLibraries = mod.library.empty() && stdfs::is_directory(folder / "lib", error);
    return mod;
}

std::vector<Mod> ReadMods() {
    std::vector<Mod> found;
    if (!mods::AreModsUsed()) {
        return found;
    }
    std::set<std::string> ids;
    for (const mods::Mod& listed : mods::GetMods()) {
        if (!listed.isOn) {
            continue;
        }
        const std::string& name = listed.name;
        Mod mod = ReadMod(listed.folder, name);
        if (!mod.hasLua && mod.library.empty() && !mod.hasOtherLibraries) {
            continue;
        }
        if (!ids.insert(mod.id).second) {
            fprintf(stderr, "[mod] %s: another mod has the id %s already, so its code is left out\n", name.c_str(), mod.id.c_str());
            continue;
        }
        fprintf(stderr, "[mod] %s (%s)%s%s\n", name.c_str(), mod.id.c_str(), mod.hasLua ? ", Lua" : "", !mod.library.empty() ? ", native" : "");
        found.push_back(std::move(mod));
    }
    return found;
}

/** What the player has set, by "ID KEY"; also that of mods which aren't there now. */
std::map<std::string, int>& GetValues() {
    static std::map<std::string, int> s_Values;
    static bool s_IsRead = false;
    if (!s_IsRead) {
        s_IsRead = true;
        for (const std::string& line : features::ReadLines(OPTIONS_FILE)) {
            const size_t equals = line.find(" = ");
            if (equals != std::string::npos) {
                s_Values[line.substr(0, equals)] = atoi(line.c_str() + equals + 3);
            }
        }
    }
    return s_Values;
}

}  // namespace

std::vector<Mod>& GetMods() {
    static std::vector<Mod> s_Mods;
    static int s_Number = 0;
    if (s_Number != mods::GetListNumber()) {
        s_Number = mods::GetListNumber();
        std::vector<Mod> read = ReadMods();
        for (Mod& mod : read) {
            // A library that runs may have added options of its own to its mod.
            const auto old = std::find_if(s_Mods.begin(), s_Mods.end(), [&mod](const Mod& one) { return one.id == mod.id && one.folder == mod.folder; });
            if (old != s_Mods.end() && !old->library.empty()) {
                mod.options = old->options;
            }
        }
        s_Mods.swap(read);
    }
    return s_Mods;
}

Mod* FindMod(const std::string& id) {
    for (Mod& mod : GetMods()) {
        if (mod.id == id) {
            return &mod;
        }
    }
    return nullptr;
}

int GetModOption(const std::string& id, const std::string& key, int fallback) {
    const Mod* mod = FindMod(id);
    if (mod == nullptr) {
        return fallback;
    }
    for (const ModOption& option : mod->options) {
        if (option.key == key) {
            const auto found = GetValues().find(id + " " + key);
            const bool isGood = found != GetValues().end() && found->second >= option.minimum && found->second <= option.maximum;
            return isGood ? found->second : option.standard;
        }
    }
    return fallback;
}

void SetModOption(const std::string& id, const std::string& key, int value) {
    GetValues()[id + " " + key] = value;
    std::vector<std::string> lines;
    for (const auto& entry : GetValues()) {
        lines.push_back(entry.first + " = " + std::to_string(entry.second));
    }
    if (!features::WriteLines(OPTIONS_FILE, lines)) {
        fprintf(stderr, "[mod] %s can't be written\n", OPTIONS_FILE);
    }
}

std::map<std::string, std::string> ReadLuaFiles(const stdfs::path& folder) {
    std::map<std::string, std::string> files;
    VisitLuaFiles(folder / "lua", "lua", 0, [&files](const stdfs::path& path, const std::string& name) { files[name] = ReadFile(path); });
    return files;
}

unsigned long long GetLuaStamp(const stdfs::path& folder) {
    unsigned long long stamp = 0xcbf29ce484222325ull;
    const auto add = [&stamp](unsigned long long value) { stamp = (stamp ^ value) * 0x100000001b3ull; };
    VisitLuaFiles(folder / "lua", "lua", 0, [&add](const stdfs::path& path, const std::string& name) {
        std::error_code error;
        for (const char c : name) {
            add(static_cast<unsigned char>(c));
        }
        add(static_cast<unsigned long long>(stdfs::last_write_time(path, error).time_since_epoch().count()));
        add(stdfs::file_size(path, error));
    });
    return stamp;
}

}  // namespace code_mods
}  // namespace pce
