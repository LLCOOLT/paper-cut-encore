// The list of mods as Paper Cut's mod manager asks for it (extern/paper_cut/include/port/mods.h): the folders and the list
// of features/mods, what each mod.json says, the options of features/code_mods, and what two mods both change.
//
// Turning a mod on or off, or moving it, counts at once: its pictures, texts, sounds and scripts there and then, its files
// when the game reads them next. What the game reads only at its start, and libraries, wait for that; portModsRestartFiles
// says how many.
#include <SDL3/SDL_timer.h>
#include <stdio.h>
#include <stdlib.h>

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <map>
#include <memory>
#include <set>
#include <string>
#include <vector>

#include "code_mods/mod_list.h"
#include "code_mods/native.h"
#include "encore/features.h"
#include "framework/kit.h"
#include "framework/settings.h"
#include "mods/mods.h"
#include "mods/patches.h"
#include "mods/pictures.h"
#include "port/json.h"
#include "port/map_edits.h"
#include "port/mod_facts.h"
#include "port/mod_host.h"
#include "port/mods.h"
#include "port/safe_path.h"
#include "shared/shared.h"

namespace pce {
namespace mods {
/** features/mods/mods.cpp: what a folder of the mods folder holds now, as at the program's start; no list is asked. */
Mod ReadMod(const std::string& name);
}  // namespace mods
namespace paper_cut {
void RunBeforeScan();  // mod_host.cpp
}  // namespace paper_cut
}  // namespace pce

namespace {

namespace stdfs = std::filesystem;
using pce::mods::Entry;
using port_mods::ModChange;

const std::uintmax_t ICON_SIZE_MAX = 4u * 1024 * 1024;
const std::uintmax_t JSON_SIZE_MAX = 4u * 1024 * 1024;

struct Option {
    port_mods::ModOptionFacts facts;
    std::vector<const char*> choices;
    PortModOption info = {};
};

struct Conflict {
    std::string what, other;
    PortModConflict info = {};
};

/** A mod with every text and list that the page gets a pointer to. */
struct Shown {
    pce::mods::Mod mod;
    std::string id, name, version, author, description, icon, path, codeError;
    std::string warning;  // of its mod.json
    std::string said;     // the warning the page shows
    std::vector<std::unique_ptr<Option>> options;
    std::vector<ModChange> changes[PORT_MOD_CHANGE_COUNT];
    std::vector<std::unique_ptr<Conflict>> conflicts;
    int luaFiles = 0;
    int musicFiles = 0;
    bool hasLibrary = false;    // for this system
    bool hasLibraries = false;  // for any
    bool isPack = false;
    PortModInfo info = {};
};

std::vector<std::unique_ptr<Shown>> s_Mods;
std::vector<int> s_Restarts;    // for each mod: what changes at the next start. Empty: to be counted
uint64_t s_RestartsAt = 0;      // when they were counted
bool s_IsRead = false;
/**
 * The game's frames have begun. Before that, in the launcher, nothing here asks features/mods and features/code_mods for the
 * mods in use: they would read a list that the launcher's page may still change.
 */
bool s_IsRunning = false;
void ReadMaps();
pce::features::EachFrame s_EachFrame([] {
    if (!s_IsRunning) {
        s_IsRunning = true;
        ReadMaps();
    }
});
[[maybe_unused]] const bool s_HasNote = [] {
    gPortTexturePackNote = "Pictures in place of the game's: put a pack's folder in the textures folder, or in a mod's textures folder. Each is "
                           "named after the texture it replaces, as Dump textures writes them: .dds or .png, larger ones too.";
    gPortTexturesDir = [] {
        static std::string s_Folder;
        s_Folder = pce::mods::GetTexturesFolder().u8string();
        return s_Folder.c_str();
    };
    return true;
}();

std::string ToSmall(std::string text) {
    std::transform(text.begin(), text.end(), text.begin(), [](char c) { return c >= 'A' && c <= 'Z' ? static_cast<char>(c + 32) : c; });
    return text;
}

bool ReadFile(const stdfs::path& path, std::uintmax_t limit, std::vector<uint8_t>* bytes) {
    std::error_code error;
    if (!stdfs::is_regular_file(path, error) || stdfs::file_size(path, error) > limit || error) {
        return false;
    }
    std::ifstream file(path, std::ios::binary);
    bytes->assign(std::istreambuf_iterator<char>(file), std::istreambuf_iterator<char>());
    return !file.bad();
}

/** Calls `visit` for each file under `folder`, in the order of their names. */
template <class Function>
void VisitFiles(const stdfs::path& folder, const Function& visit) {
    std::vector<stdfs::path> files;
    std::error_code error;
    const auto options = stdfs::directory_options::skip_permission_denied;
    for (stdfs::recursive_directory_iterator it(folder, options, error); !error && it != stdfs::recursive_directory_iterator(); it.increment(error)) {
        std::error_code ignored;
        if (it->is_regular_file(ignored)) {
            files.push_back(it->path());
        }
    }
    std::sort(files.begin(), files.end());
    for (const stdfs::path& file : files) {
        visit(file);
    }
}

// ---------------------------------------------------------------------------------------------------------------------
// Reading the folder
// ---------------------------------------------------------------------------------------------------------------------

/** The id under which features/code_mods knows the mod: its files are made of words and lines. */
std::string ToId(std::string id) {
    std::replace_if(id.begin(), id.end(), [](char c) { return c == ' ' || c == '\t' || c == '\n' || c == '\r' || c == '='; }, '_');
    return id;
}

/** What the player has set, by "ID KEY" (features/code_mods writes the file; its own list knows only the mods in use). */
std::map<std::string, int> ReadValues() {
    std::map<std::string, int> values;
    for (const std::string& line : pce::features::ReadLines("mod_options.txt")) {
        const size_t equals = line.find(" = ");
        if (equals != std::string::npos) {
            values[line.substr(0, equals)] = atoi(line.c_str() + equals + 3);
        }
    }
    return values;
}

void ReadFacts(Shown* shown, const std::map<std::string, int>& values) {
    std::vector<uint8_t> bytes;
    if (!ReadFile(shown->mod.folder / "mod.json", JSON_SIZE_MAX, &bytes)) {
        return;  // it needs none here
    }
    port_json::Json root;
    std::string why;
    if (!port_json::parseJson(bytes, root, why) || root.type != port_json::Json::Object) {
        shown->warning = "mod.json can't be read: " + (why.empty() ? std::string("not an object") : why);
        return;
    }
    port_mods::ModFacts facts = port_mods::readModFacts(root, PORT_GAME_ID);
    // This game uses such a mod all the same, so it is a warning and no error.
    if (!facts.id.empty() && !facts.error.empty()) {
        shown->warning = "The mod " + facts.error;
    }
    shown->id = facts.id.empty() ? shown->id : ToId(facts.id);
    shown->name = facts.name.empty() ? shown->name : facts.name;
    shown->version = facts.version;
    shown->author = facts.author;
    shown->description = facts.description;
    shown->icon = facts.icon.empty() ? shown->icon : facts.icon;
    for (port_mods::ModOptionFacts& read : facts.options) {
        if (read.key.find_first_of(" \t\r\n=") != std::string::npos || read.max < read.min) {
            continue;  // features/code_mods leaves it out, too
        }
        std::unique_ptr<Option> option(new Option);
        option->facts = std::move(read);
        port_mods::ModOptionFacts& own = option->facts;
        own.fallback = std::clamp(own.fallback, own.min, own.max);
        for (const std::string& choice : own.choices) {
            option->choices.push_back(choice.c_str());
        }
        const auto found = values.find(shown->id + " " + own.key);
        const bool isGood = found != values.end() && found->second >= own.min && found->second <= own.max;
        option->info = {own.key.c_str(), own.label.c_str(), own.type, own.min, own.max, isGood ? found->second : own.fallback,
                        static_cast<int>(option->choices.size()), option->choices.data(), own.note.c_str(), own.fallback,
                        own.nextStart ? 1 : 0};
        shown->options.push_back(std::move(option));
    }
}

void ReadChanges(Shown* shown) {
    const auto add = [shown](int kind, const std::string& key, const std::string& label) {
        shown->changes[kind].push_back({key, label, 0});
    };
    for (const auto& file : shown->mod.files) {
        // A file and its packed form stand in for each other.
        const std::string& name = file.first;
        const bool isPacked = name.size() > 4 && name.compare(name.size() - 4, 4, ".zst") == 0;
        add(PORT_MOD_CHANGE_FILE, isPacked ? name.substr(0, name.size() - 4) : name, name);
    }
    VisitFiles(shown->mod.folder / "textures", [&add](const stdfs::path& file) {
        if (pce::mods::IsPicture(file)) {
            const std::string name = file.stem().u8string();
            add(PORT_MOD_CHANGE_TEXTURE, ToSmall(name), name);
        }
    });
    const stdfs::path texts = shown->mod.folder / "texts";
    std::set<std::string> known;
    VisitFiles(texts, [&](const stdfs::path& file) {
        if (file.extension() != ".txt") {
            return;
        }
        const stdfs::path place = file.parent_path().lexically_relative(texts);
        const std::string language = place == "." ? "" : place.begin()->u8string() + "/";  // "fr/LABEL" for one alone
        for (const std::string& line : pce::mods::ReadModFile(file)) {
            const size_t equals = line.find('='), begin = line.find_first_not_of(" \t");
            const size_t end = equals != std::string::npos && equals > 0 ? line.find_last_not_of(" \t", equals - 1) : std::string::npos;
            if (end == std::string::npos || begin > end) {
                continue;
            }
            const std::string label = line.substr(begin, end - begin + 1);
            if (known.insert(language + label).second) {
                add(PORT_MOD_CHANGE_MESSAGE, label, language + label);
            }
        }
    });
    VisitFiles(shown->mod.folder / "maps", [&add](const stdfs::path& file) {
        if (file.extension() == ".txt" || file.extension() == ".json") {
            const std::string map = file.stem().u8string();
            add(PORT_MOD_CHANGE_MAP, map, map);
        }
    });
    for (const std::string& target : pce::mods::GetPatchTargets(shown->mod)) {
        add(PORT_MOD_CHANGE_PATCH, target, target);
    }
    for (const stdfs::path& file : pce::mods::FindMusic(shown->mod)) {
        const std::string track = file.stem().u8string();
        add(PORT_MOD_CHANGE_MUSIC, ToSmall(track), track);
        shown->musicFiles++;
    }
    for (const std::string& function : pce::code_mods::native::GetHooks(shown->id)) {
        add(PORT_MOD_CHANGE_HOOK, function, function);
    }
}

std::unique_ptr<Shown> ReadShown(const Entry& entry, const std::map<std::string, int>& values) {
    std::unique_ptr<Shown> shown(new Shown);
    shown->mod = pce::mods::ReadMod(entry.name);
    shown->mod.isOn = entry.isOn;
    const stdfs::path& folder = shown->mod.folder;
    std::error_code error;
    const stdfs::path whole = stdfs::absolute(folder, error);
    shown->path = (error ? folder : whole).u8string();
    shown->id = ToId(entry.name);
    shown->name = entry.name;
    shown->icon = "icon.png";
    shown->luaFiles = static_cast<int>(pce::code_mods::ReadLuaFiles(folder).size());
    shown->hasLibraries = stdfs::is_directory(folder / "lib", error);
    shown->isPack = !stdfs::exists(folder / "mod.json", error) && stdfs::is_regular_file(folder / "lang" / "pack.txt", error);
    ReadFacts(shown.get(), values);
    ReadChanges(shown.get());
    return shown;
}

/** What it holds, and how its code stands. */
void Describe(Shown* shown) {
    const pce::mods::Mod& mod = shown->mod;
    PortModInfo& info = shown->info;
    info = {};
    info.files = static_cast<int>(mod.files.size());
    info.textures = mod.pictureCount;
    info.messages = mod.textCount;
    info.lua = shown->luaFiles;
    info.pack = shown->isPack;
    std::error_code error;
    const auto has = [](bool isThere, unsigned kind) { return isThere ? kind : 0u; };
    info.kinds = has(info.files > 0, PORT_MOD_KIND_FILES) | has(info.textures > 0, PORT_MOD_KIND_TEXTURES) |
                 has(info.messages > 0, PORT_MOD_KIND_TEXT) | has(mod.thingCount > 0, PORT_MOD_KIND_MAPS) |
                 has(stdfs::is_regular_file(mod.folder / "lua" / "main.lua", error), PORT_MOD_KIND_LUA) |
                 has(shown->hasLibraries, PORT_MOD_KIND_CODE) | has(stdfs::is_directory(mod.folder / "sounds", error), PORT_MOD_KIND_SOUNDS) |
                 has(stdfs::is_regular_file(mod.folder / "lang" / "pack.txt", error), PORT_MOD_KIND_LANG) |
                 has(mod.patchCount > 0, PORT_MOD_KIND_DATA) | has(stdfs::is_directory(mod.folder / "scripts", error), PORT_MOD_KIND_SCRIPTS) | has(shown->musicFiles > 0, PORT_MOD_KIND_MUSIC) |
                 has(stdfs::is_directory(mod.folder / "creations", error), PORT_MOD_KIND_CREATIONS);
    // The rooms of this game compare no mods; Mod notes warn of the ones that change more than pictures and texts.
    const unsigned CHANGES_GAME = PORT_MOD_KIND_FILES | PORT_MOD_KIND_SCRIPTS | PORT_MOD_KIND_MAPS | PORT_MOD_KIND_LUA | PORT_MOD_KIND_CODE | PORT_MOD_KIND_DATA;
    info.online = (info.kinds & CHANGES_GAME) != 0 ? PORT_MOD_ONLINE_SHARED : PORT_MOD_ONLINE_OWN;

    std::string warning = !mod.problem.empty() ? mod.problem : shown->warning;
    if (warning.empty() && mod.isOn && s_IsRunning) {
        warning = pce::mods::GetPatchProblem(mod.name);
        const std::string broken = pce::mods::GetBrokenFile(mod.name);
        if (!broken.empty()) {
            warning = "The game's own file is used instead of a damaged one: romfs/" + broken;
        }
    }
    if (warning.empty() && mod.changesProgram) {
        warning = "It has patches for the console's program, which do nothing here.";
    }
    if (!pce::mods::CanReadList()) {
        warning = "The list of your mods can't be read now, so none is used. Reload tries again.";
    }
    if (pce::features::GetSetting("mods.use") == 0) {
        warning = "Mods are switched off as a whole, so it isn't used.";
    }
    shown->codeError.clear();
    info.code = PORT_MOD_CODE_NONE;
    if (shown->hasLibraries) {
        const bool isWanted = mod.isOn && pce_GetOption("code_mods.native") != 0;
        std::string reason;
        const bool runs = s_IsRunning && pce::code_mods::native::IsRunning(shown->id, &reason);
        info.code = runs ? (isWanted ? PORT_MOD_CODE_RUNNING : PORT_MOD_CODE_STOPS_NEXT_START)
                    : !isWanted        ? PORT_MOD_CODE_OFF
                    : !reason.empty()  ? PORT_MOD_CODE_FAILED
                                       : PORT_MOD_CODE_STARTS_NEXT_START;
        shown->codeError = info.code == PORT_MOD_CODE_FAILED ? reason : "";
        if (warning.empty() && mod.isOn && !isWanted) {
            warning = "Its library doesn't start: switch on Native mods in Settings, General, Encore's own options, Tools.";
        }
    }
    shown->said = warning;
    info.warning = shown->said.empty() ? nullptr : shown->said.c_str();
    info.codeError = shown->codeError.empty() ? nullptr : shown->codeError.c_str();
    info.optionCount = static_cast<int>(shown->options.size());
    info.enabled = mod.isOn;
    info.id = shown->id.c_str();
    info.name = shown->name.c_str();
    info.version = shown->version.c_str();
    info.author = shown->author.c_str();
    info.description = shown->description.c_str();
    info.path = shown->path.c_str();
    info.folder = shown->mod.name.c_str();
}

/** The conflicts of the mods that are on, in the order of the list. */
void Compare() {
    s_Restarts.clear();
    for (const auto& shown : s_Mods) {
        shown->conflicts.clear();
        Describe(shown.get());
    }
    for (int kind = 0; kind < PORT_MOD_CHANGE_COUNT; kind++) {
        std::vector<const std::vector<ModChange>*> changes;
        for (const auto& shown : s_Mods) {
            changes.push_back(shown->mod.isOn ? &shown->changes[kind] : nullptr);
        }
        for (port_mods::ModClash& clash : port_mods::findModClashes(changes, kind)) {
            std::unique_ptr<Conflict> conflict(new Conflict);
            conflict->what = std::move(clash.what);
            conflict->other = s_Mods[clash.other]->name;
            conflict->info = {kind, clash.count, conflict->what.c_str(), conflict->other.c_str(), clash.wins};
            s_Mods[clash.mod]->conflicts.push_back(std::move(conflict));
        }
    }
}

void Read() {
    s_IsRead = true;
    pce::paper_cut::RunBeforeScan();
    const std::map<std::string, int> values = ReadValues();
    std::vector<std::unique_ptr<Shown>> mods;
    std::set<std::string> ids;
    for (const Entry& entry : pce::mods::GetNextList()) {
        std::unique_ptr<Shown> shown = ReadShown(entry, values);
        if (!ids.insert(shown->id).second) {
            // The page tells the mods apart by it. Of two with one id only the upper one's code runs.
            shown->warning = "Another mod has the same id (" + shown->id + "): its code is left out.";
            while (!ids.insert(shown->id += "_").second) {
            }
        }
        mods.push_back(std::move(shown));
    }
    s_Mods.swap(mods);
    Compare();
}

/**
 * The things of the map editor's that the mods have for rooms (maps/ROOM.json), in the mods' order; they are there from the
 * next room on. The files of a level (maps/ROOM.txt) are read by features/mods.
 */
void ReadMaps() {
    if (!s_IsRead) {
        Read();
    }
    portMapEditsBegin();
    for (const auto& shown : s_Mods) {
        if (!shown->mod.isOn || pce::features::GetSetting("mods.use") == 0) {
            continue;
        }
        VisitFiles(shown->mod.folder / "maps", [&shown](const stdfs::path& file) {
            std::error_code error;
            const std::uintmax_t size = stdfs::file_size(file, error);
            if (file.extension() != ".json" || error || size > JSON_SIZE_MAX) {
                return;
            }
            std::ifstream stream(file, std::ios::binary);
            const std::string text((std::istreambuf_iterator<char>(stream)), std::istreambuf_iterator<char>());
            std::string room;
            std::vector<PortMapThing> things;
            std::vector<std::string> errors;
            portMapEditsParse(text, "maps/" + file.filename().u8string(), room, things, errors);
            for (const std::string& line : errors) {
                fprintf(stderr, "[mods] %s: %s\n", shown->id.c_str(), line.c_str());
            }
            if (!errors.empty() && shown->warning.empty()) {
                shown->warning = errors[0];
                Describe(shown.get());
            }
            for (const PortMapThing& thing : things) {
                portMapEditsAdd(shown->id.c_str(), room.c_str(), &thing);
            }
        });
    }
    portMapEditsCommit();
}

/** The mod with this number, or null. */
Shown* Get(int index) {
    if (!s_IsRead) {
        Read();
    }
    return index >= 0 && static_cast<size_t>(index) < s_Mods.size() ? s_Mods[static_cast<size_t>(index)].get() : nullptr;
}

bool s_IsOwnRefresh = false;
void RefreshGame() {
    s_IsOwnRefresh = true;
    pce::mods::Refresh();
    s_IsOwnRefresh = false;
}

/** After a change of the page: the list is written, and the game takes it. */
void Write() {
    std::vector<Entry> list;
    for (const auto& shown : s_Mods) {
        list.push_back({shown->mod.name, shown->mod.isOn});
    }
    if (!pce::mods::SetNextList(list)) {
        fprintf(stderr, "[mods] the list of mods can't be written\n");
    }
    if (s_IsRunning) {
        RefreshGame();
    }
    Compare();
}

/** The list that the game uses is another: what this file gives it follows. */
void OnRefresh() {
    s_Restarts.clear();
    if (!s_IsOwnRefresh) {
        Read();  // (changed by another page)
    }
    if (s_IsRunning) {
        ReadMaps();
    }
}
[[maybe_unused]] const bool s_IsHeard = (pce::mods::OnRefresh(OnRefresh), true);

/** What of each mod the game takes up or gives up only when it starts again. */
void CountRestarts() {
    s_Restarts.clear();
    for (const auto& shown : s_Mods) {
        const int code = shown->info.code;
        s_Restarts.push_back(pce::mods::CountKeptFiles(shown->mod) + (code == PORT_MOD_CODE_STARTS_NEXT_START || code == PORT_MOD_CODE_STOPS_NEXT_START ? 1 : 0));
    }
}

// ---------------------------------------------------------------------------------------------------------------------
// Pictures
// ---------------------------------------------------------------------------------------------------------------------

struct Collision {
    std::string name, mods;
};
std::vector<Collision> s_Collisions;

stdfs::path GetDumpFolder() { return pce::shared::GetSaveFolder() / "texture_dumps"; }

}  // namespace

// ---------------------------------------------------------------------------------------------------------------------
// The answers
// ---------------------------------------------------------------------------------------------------------------------

extern "C" {

// (the list is read when it is asked for: shared::ReadLines waits for one that another program holds)
int portModsListAgain(void) { return 0; }
int portModsListUnread(void) { return 0; }

int portModsCount(void) {
    Get(0);
    return static_cast<int>(s_Mods.size());
}

const PortModInfo* portModsGet(int index) {
    const Shown* const shown = Get(index);
    return shown != nullptr ? &shown->info : nullptr;
}

void portModsPreview(const char*) {
    if (!s_IsRunning && !s_IsRead) {
        Read();
    }
}

void portModsReload(void) {
    Read();
    if (s_IsRunning) {
        RefreshGame();
        Compare();  // (which files are damaged is known anew)
    }
}

void portModsSetEnabled(int index, int enabled) {
    if (Shown* const shown = Get(index)) {
        shown->mod.isOn = enabled != 0;
        Write();
    }
}

void portModsMove(int index, int delta) {
    if (Get(index) != nullptr && Get(index + delta) != nullptr) {
        std::swap(s_Mods[static_cast<size_t>(index)], s_Mods[static_cast<size_t>(index + delta)]);
        Write();
    }
}

const char* portModsDir(void) {
    static std::string s_Folder;
    std::error_code error;
    const stdfs::path folder = pce::mods::GetModsFolder(), whole = stdfs::absolute(folder, error);
    const std::string now = (error ? folder : whole).u8string();
    if (s_Folder != now) {  // (others keep the pointer; it changes once, when it is known where the player's files are)
        s_Folder = now;
    }
    return s_Folder.c_str();
}

const char* portModsPath(int index) {
    const Shown* const shown = Get(index);
    return shown != nullptr ? shown->path.c_str() : "";
}

const char* portModsRemove(int index) {
    static std::string s_Why;
    Shown* const shown = Get(index);
    if (shown == nullptr) {
        return "There is no such mod.";
    }
    if (shown->info.code == PORT_MOD_CODE_RUNNING || shown->info.code == PORT_MOD_CODE_STOPS_NEXT_START) {
        return "Its library is running: turn it off and start the game again first.";
    }
    if (shown->mod.isOn) {
        // So that nothing of it is read any more.
        shown->mod.isOn = false;
        Write();
    }
    std::error_code error;
    const stdfs::path folder = stdfs::absolute(pce::mods::GetModsFolder(), error), kept = folder.parent_path() / "mods_old";
    const stdfs::path name = stdfs::u8path(shown->mod.name);
    stdfs::create_directories(kept, error);
    stdfs::path to = kept / name;
    for (int n = 2; stdfs::exists(to, error); n++) {
        // an older one of the same name is there already: this one beside it
        to = kept / stdfs::u8path(name.stem().u8string() + " (" + std::to_string(n) + ")" + name.extension().u8string());
    }
    stdfs::rename(folder / name, to, error);
    if (error) {
        s_Why = "It couldn't be moved (is a file of it open?): " + error.message();
        return s_Why.c_str();
    }
    Read();
    return nullptr;
}

int portModsRestartFiles(int index) {
    if (Get(index) == nullptr || !s_IsRunning) {
        return 0;
    }
    // The page asks in every frame, and a mod can have thousands of files.
    if (s_Restarts.size() != s_Mods.size() || SDL_GetTicks() - s_RestartsAt > 2000) {
        s_RestartsAt = SDL_GetTicks();
        CountRestarts();
    }
    return s_Restarts[static_cast<size_t>(index)];
}

// This game is the remake: no models are drawn over those of a mod.
int portModsCharacterFiles(int) { return 0; }

const PortModOption* portModsGetOption(int index, int option) {
    const Shown* const shown = Get(index);
    return shown != nullptr && option >= 0 && static_cast<size_t>(option) < shown->options.size()
               ? &shown->options[static_cast<size_t>(option)]->info
               : nullptr;
}

void portModsSetOption(int index, int option, int value) {
    if (portModsGetOption(index, option) == nullptr) {
        return;
    }
    Shown* const shown = Get(index);
    PortModOption& info = shown->options[static_cast<size_t>(option)]->info;
    info.value = std::max(info.min, std::min(value, info.max));
    pce::code_mods::SetModOption(shown->id, info.key, info.value);
}

int portModsChangeCount(int index, int kind) {
    const Shown* const shown = Get(index);
    return shown != nullptr && kind >= 0 && kind < PORT_MOD_CHANGE_COUNT ? static_cast<int>(shown->changes[kind].size()) : 0;
}

const char* portModsChange(int index, int kind, int i) {
    return i >= 0 && i < portModsChangeCount(index, kind) ? Get(index)->changes[kind][static_cast<size_t>(i)].label.c_str() : nullptr;
}

int portModsConflictCount(int index) {
    const Shown* const shown = Get(index);
    return shown != nullptr ? static_cast<int>(shown->conflicts.size()) : 0;
}

const PortModConflict* portModsGetConflict(int index, int i) {
    return i >= 0 && i < portModsConflictCount(index) ? &Get(index)->conflicts[static_cast<size_t>(i)]->info : nullptr;
}

// (a start with the mods left out for once: failed_start.cpp)

const char* portModsDumpDir(void) {
    static std::string s_Folder;
    s_Folder = GetDumpFolder().u8string();
    return s_Folder.c_str();
}

// (features/mods/textures.cpp reads the setting in every frame)
void portModsSetTextureDumps(int) {}

void portModsTextureStats(PortTextureStats* out) {
    *out = {};
    s_Collisions.clear();
    Get(0);
    std::map<std::string, std::pair<std::string, std::vector<std::string>>> packs;  // by the texture: its name, the mods
    std::set<std::string> places;                                                  // and by "file/texture"
    const auto count = [&](const stdfs::path& pack, const std::string& packName) {
        VisitFiles(pack, [&](const stdfs::path& file) {
            if (pce::mods::IsPicture(file)) {
                const std::string folder = ToSmall(file.parent_path().filename().u8string()), name = ToSmall(file.stem().u8string());
                // Every picture also stands for its name alone; one for the same texture of another file is no second one.
                places.insert(name);
                auto& entry = packs[folder + "/" + name];
                entry.first = file.filename().u8string();
                entry.second.push_back(packName);
                out->files++;
            }
        });
    };
    for (const auto& shown : s_Mods) {
        if (shown->mod.isOn && pce::features::GetSetting("mods.use") != 0) {
            count(shown->mod.folder / "textures", shown->name);
        }
    }
    count(pce::mods::GetTexturesFolder(), "textures");
    out->replacements = static_cast<int>(packs.size());
    for (const auto& pack : packs) {
        if (pack.second.second.size() > 1) {
            std::string list;
            for (const std::string& mod : pack.second.second) {
                list += (list.empty() ? "" : ", ") + mod;
            }
            s_Collisions.push_back({pack.second.first, list});
        }
    }
    out->collisions = static_cast<int>(s_Collisions.size());
    // "FILE/TEXTURE.dds"
    std::set<std::string> dumped;
    VisitFiles(GetDumpFolder(), [&dumped](const stdfs::path& file) {
        if (pce::mods::IsPicture(file)) {
            dumped.insert(ToSmall(file.parent_path().filename().u8string()) + "/" + ToSmall(file.stem().u8string()));
        }
    });
    out->dumped = static_cast<int>(dumped.size());
    for (const std::string& texture : dumped) {
        out->dumpedCovered += places.count(texture.substr(texture.find('/') + 1)) != 0 ? 1 : 0;
    }
}

const char* portModsTextureCollision(int i, const char** packs) {
    if (i < 0 || static_cast<size_t>(i) >= s_Collisions.size()) {
        return nullptr;
    }
    *packs = s_Collisions[static_cast<size_t>(i)].mods.c_str();
    return s_Collisions[static_cast<size_t>(i)].name.c_str();
}

// Missing: libraries made for the GameCube game's mod API, old or new. The ones this game runs are its own kind
// (features/code_mods/native.h), so none is of an API that Paper Cut's page knows.
int portModHostApiOf(const char*) { return 0; }

}  // extern "C"

bool portModsReadIcon(int index, std::vector<uint8_t>& out) {
    const Shown* const shown = Get(index);
    return shown != nullptr && portPathInside(shown->icon.c_str()) &&
           ReadFile(shown->mod.folder / stdfs::u8path(shown->icon), ICON_SIZE_MAX, &out);
}

// The files of a mod's folder below `dir` ("creations/levels/"), by their path in the mod.
std::vector<std::string> portModsFiles(int index, const std::string& dir) {
    std::vector<std::string> files;
    const stdfs::path root = stdfs::u8path(portModsPath(index));
    std::error_code error;
    if (!portPathInside(dir.c_str()) || root.empty() || !stdfs::is_directory(root / stdfs::u8path(dir), error)) {
        return files;
    }
    for (auto at = stdfs::recursive_directory_iterator(root / stdfs::u8path(dir), error); !error && at != stdfs::recursive_directory_iterator(); at.increment(error)) {
        if (at->is_regular_file(error)) {
            files.push_back(at->path().lexically_relative(root).generic_u8string());
        }
    }
    std::sort(files.begin(), files.end());
    return files;
}

bool portModsReadFile(int index, const std::string& rel, std::vector<uint8_t>& out) {
    const stdfs::path root = stdfs::u8path(portModsPath(index));
    std::error_code error;
    if (!portPathInside(rel.c_str()) || root.empty()) {
        return false;
    }
    const stdfs::path path = root / stdfs::u8path(rel);
    const uintmax_t size = stdfs::file_size(path, error);
    if (error || size > 16u * 1024 * 1024) {
        return false;
    }
    std::ifstream file(path, std::ios::binary);
    out.assign(std::istreambuf_iterator<char>(file), std::istreambuf_iterator<char>());
    return file.good() || file.eof();
}
