// Installing the player's own mods from a drop on the window, a picked file or folder, or Downloads, as Paper Cut's mod
// manager asks for it (settings/mod_manager.h). Its own installer (mods_install.cpp) makes mods of the GameCube disc's
// files; what a mod for this game is made of is in features/mods/layout.h. One with the id of a mod that is there takes its
// place, and the older one goes to "mods_old" beside the mods folder.
// Nothing is downloaded here, and what is given stays where it is.
#include "shared/windows_headers.h"  // before SDL, which brings the processor's own instructions

#include <SDL3/SDL.h>

#if defined(__APPLE__)
#include <TargetConditionals.h>
#endif

#include <algorithm>
#include <atomic>
#include <cstring>
#include <deque>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <map>
#include <mutex>
#include <string>
#include <vector>

#include "file_util.h"
#include "mod_manager.h"
#include "mods/archive.h"
#include "mods/layout.h"
#include "mods/mods.h"
#include "mods/pictures.h"
#include "port/detach.h"
#include "port/ios_pc.h"
#include "port/json.h"
#include "port/map_edits.h"
#include "port/mod_facts.h"
#include "port/mods.h"
#include "port/offscreen.h"
#include "port/pm64.h"
#include "port/safe_path.h"
#include "port/settings.h"
#include "port/statesync.h"
#include "port/tr.h"
#include "settings_ui.h"
#include "shared/shared.h"

extern "C" void portSettingsOpenAt(const char* tab);

namespace pce {
namespace mods {
/** features/mods/mods.cpp: what the mods folder holds under this name now. */
Mod ReadMod(const std::string& name);
}  // namespace mods
}  // namespace pce

namespace {

namespace stdfs = std::filesystem;

const size_t RESULTS_MAX = 8;
const int DEPTH_MAX = 16;  // of folders in a folder that was given
const size_t COPY_SIZE = 1 << 20;
const uint64_t PICKED_MAX = 4ull << 30;  // of a file from a phone's picker, which is copied before it is read
const size_t TEXT_MAX = 4 << 20;         // of a mod.json, a script or a map

std::mutex s_Lock;
std::deque<std::string> s_Queue;
std::map<std::string, std::pair<std::string, std::string>> s_TexturesFor;  // a path in the queue: the folder, the game's name
modmgr::Progress s_Progress;
std::vector<modmgr::Result> s_Results;  // the newest last
/** A mod whose place in the list a newer one takes, by their names in the mods folder. */
struct Replaced {
    std::string old, next;
};
std::vector<Replaced> s_Replaced;
bool s_IsWorking = false;
std::atomic<int> s_Finished{0};
std::atomic<bool> s_IsDragging{false};
std::atomic<uint64_t> s_DroppedAt{0};

std::string ToSmall(std::string text) {
    std::transform(text.begin(), text.end(), text.begin(), [](char c) { return c >= 'A' && c <= 'Z' ? static_cast<char>(c + 32) : c; });
    return text;
}

bool EndsWith(const std::string& text, const std::string& end) {
    return text.size() >= end.size() && text.compare(text.size() - end.size(), end.size(), end) == 0;
}

/** A single file that the installer makes something of or can say something about, by its ending. */
enum FileKind { FILE_OTHER, FILE_ARCHIVE, FILE_LUA, FILE_PICTURE, FILE_MAP, FILE_CONSOLE, FILE_DISC };
FileKind GetFileKind(const std::string& path) {
    const std::string name = ToSmall(path);
    if (pce::mods::IsArchiveName(name)) {
        return FILE_ARCHIVE;
    }
    static const std::pair<const char*, FileKind> KINDS[] = {
        {".lua", FILE_LUA}, {".png", FILE_PICTURE}, {".dds", FILE_PICTURE}, {".json", FILE_MAP}, {".ips", FILE_CONSOLE}, {".pchtxt", FILE_CONSOLE},
        {".xdelta", FILE_DISC}, {".bps", FILE_DISC}, {".ppf", FILE_DISC}, {".iso", FILE_DISC}, {".gcm", FILE_DISC}, {".rvz", FILE_DISC}, {".ciso", FILE_DISC},
    };
    for (const auto& [ending, kind] : KINDS) {
        if (EndsWith(name, ending)) {
            return kind;
        }
    }
    return FILE_OTHER;
}

/** The name of a file or folder as given, also of one with a '/' at its end. */
stdfs::path CleanPath(const std::string& path) {
    stdfs::path clean = stdfs::u8path(path).lexically_normal();
    return clean.has_filename() ? clean : clean.parent_path();
}

void Report(bool ok, const std::string& text) {
    printf("[mods] install %s: %s\n", ok ? "done" : "failed", text.c_str());
    fflush(stdout);
    std::lock_guard<std::mutex> lock(s_Lock);
    s_Results.push_back({ok, text, SDL_GetTicks()});
    if (s_Results.size() > RESULTS_MAX) {
        s_Results.erase(s_Results.begin());
    }
    if (ok) {
        s_Finished++;
    }
}

/** The files in a folder with their paths in it. Links aren't followed: one to a folder above would never end. */
std::vector<std::pair<std::string, uint64_t>> ListFolder(const stdfs::path& folder) {
    std::vector<std::pair<std::string, uint64_t>> files;
    std::error_code error;
    stdfs::recursive_directory_iterator it(folder, stdfs::directory_options::skip_permission_denied, error), end;
    for (; !error && it != end; it.increment(error)) {
        std::error_code ignored;
        if (it->is_symlink(ignored) || it.depth() >= DEPTH_MAX) {
            it.disable_recursion_pending();
        } else if (it->is_regular_file(ignored)) {
            files.emplace_back(it->path().lexically_relative(folder).generic_u8string(), it->file_size(ignored));
        }
    }
    return files;
}

std::vector<std::string> GetNames(const std::vector<std::pair<std::string, uint64_t>>& files) {
    std::vector<std::string> names;
    for (const auto& file : files) {
        names.push_back(file.first);
    }
    return names;
}

/** `name`, or the first "name (2)", "name (3)" that isn't there. */
stdfs::path GetFreePlace(const stdfs::path& folder, const std::string& name) {
    std::error_code error;
    stdfs::path place = folder / stdfs::u8path(name);
    for (int i = 2; stdfs::exists(place, error); i++) {
        place = folder / stdfs::u8path(name + " (" + std::to_string(i) + ")");
    }
    return place;
}

/** Copies a file in pieces, for the bar. One from a phone's picker is opened by its `address`. */
bool CopyOne(const stdfs::path& from, const stdfs::path& to, std::string* why, const std::string* address = nullptr) {
    std::error_code error;
    stdfs::create_directories(to.parent_path(), error);
    SDL_IOStream* const in = SDL_IOFromFile(address != nullptr ? address->c_str() : from.u8string().c_str(), "rb");
    SDL_IOStream* const out = in != nullptr ? SDL_IOFromFile(to.u8string().c_str(), "wb") : nullptr;
    bool isGood = out != nullptr;
    std::vector<uint8_t> piece(COPY_SIZE);
    uint64_t done = 0;
    while (isGood) {
        const size_t size = SDL_ReadIO(in, piece.data(), piece.size());
        if (size == 0) {
            isGood = SDL_GetIOStatus(in) == SDL_IO_STATUS_EOF;
            break;
        }
        done += size;
        isGood = SDL_WriteIO(out, piece.data(), size) == size;
        if (address != nullptr && done > PICKED_MAX) {
            SDL_SetError("it is too large");
            isGood = false;
        }
        std::lock_guard<std::mutex> lock(s_Lock);
        s_Progress.done += size;
    }
    if (!isGood) {
        *why = SDL_GetError();
    }
    if (in != nullptr) {
        SDL_CloseIO(in);
    }
    if (out != nullptr && !SDL_CloseIO(out) && isGood) {
        *why = SDL_GetError();
        isGood = false;
    }
    return isGood;
}

/** Brings the files of a given file or folder into an empty folder of ours. */
bool Stage(const stdfs::path& from, const stdfs::path& to, std::string* why) {
    std::error_code error;
    stdfs::remove_all(to, error);
    stdfs::create_directories(to, error);
    if (error) {
        *why = error.message();
        return false;
    }
    if (!stdfs::is_directory(from, error)) {
        std::vector<std::pair<std::string, uint64_t>> packed;
        if (!pce::mods::ListArchive(from, &packed, why)) {
            return false;
        }
        uint64_t all = 0;
        for (const auto& file : packed) {
            all += file.second;
        }
        {
            std::lock_guard<std::mutex> lock(s_Lock);
            s_Progress.total = all;
        }
        return pce::mods::UnpackArchive(from, to, [](uint64_t done) {
            std::lock_guard<std::mutex> lock(s_Lock);
            s_Progress.done = done;
        }, why);
    }
    const auto files = ListFolder(from);
    uint64_t total = 0;
    for (const auto& file : files) {
        total += file.second;
    }
    {
        std::lock_guard<std::mutex> lock(s_Lock);
        s_Progress.total = total;
    }
    for (const auto& file : files) {
        const stdfs::path name = stdfs::u8path(file.first);
        if (!CopyOne(from / name, to / name, why)) {
            return false;
        }
    }
    return true;
}

/** The name a mod gets: that of what was given, or, of several in one, that of its folder. */
std::string GetModName(const stdfs::path& given, bool isFolder, const std::string& modRoot, size_t count) {
    if (count > 1 && !modRoot.empty()) {
        const std::string root = modRoot.substr(0, modRoot.size() - 1);
        return stdfs::u8path(root).filename().u8string();
    }
    return isFolder ? given.filename().u8string() : given.stem().u8string();
}

/** What a mod's mod.json says of it; `fallback` as its id and name without one. */
struct Facts {
    std::string id, name, version;
};
Facts GetFacts(const std::vector<uint8_t>& json, const std::string& fallback) {
    Facts facts = {fallback, fallback, ""};
    port_json::Json root;
    std::string why;
    if (!json.empty() && port_json::parseJson(json, root, why) && root.type == port_json::Json::Object) {
        const port_mods::ModFacts read = port_mods::readModFacts(root, PORT_GAME_ID);
        facts.id = read.id.empty() ? facts.id : read.id;
        facts.name = read.name.empty() ? facts.name : read.name;
        facts.version = read.version;
    }
    return facts;
}

std::vector<uint8_t> ReadSmallFile(const stdfs::path& path) {
    std::error_code error;
    if (!stdfs::is_regular_file(path, error) || stdfs::file_size(path, error) > TEXT_MAX || error) {
        return {};
    }
    std::ifstream file(path, std::ios::binary);
    return std::vector<uint8_t>((std::istreambuf_iterator<char>(file)), std::istreambuf_iterator<char>());
}

bool WriteText(const stdfs::path& path, const std::string& text) {
    std::error_code error;
    stdfs::create_directories(path.parent_path(), error);
    std::ofstream file(path, std::ios::binary);
    file.write(text.data(), static_cast<std::streamsize>(text.size()));
    file.close();
    return !file.fail();
}

/** The mod that is there already with this id: its name in the mods folder, or empty; and what it says of itself. */
std::string FindInstalled(const std::string& id, Facts* facts) {
    for (const pce::mods::Entry& entry : pce::mods::GetNextList()) {
        const stdfs::path name = stdfs::u8path(entry.name);
        const std::string plain = pce::mods::IsArchiveName(entry.name) ? name.stem().u8string() : entry.name;
        *facts = GetFacts(ReadSmallFile(pce::mods::ReadMod(entry.name).folder / "mod.json"), plain);
        if (facts->id == id) {
            return entry.name;
        }
    }
    return std::string();
}

/** Gives a mod that is whole its place in the mods folder. Returns what to say, or nothing: it has been said that it couldn't. */
std::string GivePlace(const stdfs::path& from, const std::string& wantedName) {
    const stdfs::path mods = pce::mods::GetModsFolder();
    const Facts facts = GetFacts(ReadSmallFile(from / "mod.json"), wantedName);
    std::error_code error;
    // A name that a folder can have on every system, and that the list doesn't pass over.
    std::string name = wantedName;
    std::replace_if(name.begin(), name.end(), [](char c) { return static_cast<unsigned char>(c) < 32 || strchr("<>:\"/\\|?*", c) != nullptr; }, '_');
    while (!name.empty() && (name.back() == '.' || name.back() == ' ')) {
        name.pop_back();
    }
    name = name.empty() || name[0] == '.' ? "mod" + name : name;

    Facts oldFacts;
    const std::string old = FindInstalled(facts.id, &oldFacts);
    if (!old.empty()) {
        const stdfs::path kept = stdfs::absolute(mods, error).parent_path() / "mods_old";
        stdfs::create_directories(kept, error);
        stdfs::rename(mods / stdfs::u8path(old), GetFreePlace(kept, old), error);
        // (when the game has a file of it open it stays, off, and the new one lies beside it)
        name = !error && !pce::mods::IsArchiveName(old) ? old : name;
    }
    const stdfs::path place = GetFreePlace(mods, name);
    stdfs::rename(from, place, error);
    if (error) {
        Report(false, portTrf("Couldn't install %s: %s", facts.name.c_str(), error.message().c_str()));
        return std::string();
    }
    if (old.empty()) {
        return portTrf("Installed %s.", facts.name.c_str());
    }
    {
        std::lock_guard<std::mutex> lock(s_Lock);
        s_Replaced.push_back({old, place.filename().u8string()});
    }
    return oldFacts.version != facts.version && !oldFacts.version.empty() && !facts.version.empty()
               ? portTrf("Updated %s from %s to %s.", facts.name.c_str(), oldFacts.version.c_str(), facts.version.c_str())
               : portTrf("Updated %s.", facts.name.c_str());
}

stdfs::path GetStage() { return pce::mods::GetModsFolder() / ".new-dropped"; }

/** Why nothing of these files is a mod for this game. */
std::string GetRefusal(const std::string& shown, const std::vector<std::string>& names) {
    return portTrf(pce::mods::IsForGameCube(names)    ? "%s is for the GameCube version. This game is another program, so it can't work here."
                   : pce::mods::HasProgramCode(names) ? "%s only changes the console's program. Such mods can't work here."
                                                      : "%s: no mod for this game in it", shown.c_str());
}

void InstallMods(const stdfs::path& given) {
    const std::string shown = given.filename().u8string();
    std::error_code error;
    const bool isFolder = stdfs::is_directory(given, error);
    std::vector<std::pair<std::string, uint64_t>> listed;
    std::string why;
    if (isFolder) {
        listed = ListFolder(given);
    } else if (!pce::mods::ListArchive(given, &listed, &why)) {
        Report(false, portTrf("Couldn't install %s: %s", shown.c_str(), why.c_str()));
        return;
    }
    const std::vector<pce::mods::Found> expected = pce::mods::FindMods(GetNames(listed));
    // (the GameCube game's textures have other names, so a pack of nothing else would do nothing)
    const bool isOnlyPictures = std::all_of(expected.begin(), expected.end(), [](const pce::mods::Found& mod) {
        return mod.kind == pce::mods::FOUND_PICTURES || mod.kind == pce::mods::FOUND_LOOSE_PICTURES;
    });
    if (expected.empty() || (isOnlyPictures && pce::mods::IsForGameCube(GetNames(listed)))) {
        Report(false, GetRefusal(shown, GetNames(listed)));
        return;
    }
    // On the same disk as its place, under a name that is no mod's until it is whole.
    const stdfs::path unpacked = GetStage();
    if (!Stage(given, unpacked, &why)) {
        stdfs::remove_all(unpacked, error);
        Report(false, portTrf("Couldn't install %s: %s", shown.c_str(), why.c_str()));
        return;
    }
    // Looked for again in the real folder: links and names that lead out of it are gone.
    const std::vector<pce::mods::Found> found = pce::mods::FindMods(GetNames(ListFolder(unpacked)));
    for (const pce::mods::Found& mod : found) {
        const std::string root = mod.root.empty() ? "" : mod.root.substr(0, mod.root.size() - 1);
        stdfs::path from = root.empty() ? unpacked : unpacked / stdfs::u8path(root);
        const std::vector<std::string> files = GetNames(ListFolder(from));
        if (mod.kind == pce::mods::FOUND_LOOSE_PICTURES) {
            const stdfs::path made = pce::mods::GetModsFolder() / ".new-pictures";
            stdfs::remove_all(made, error);
            stdfs::create_directories(made, error);
            stdfs::rename(from, made / "textures", error);
            from = made;
        }
        std::string text = GivePlace(from, GetModName(given, isFolder, mod.root, found.size()));
        if (text.empty()) {
            continue;
        }
        if (mod.kind == pce::mods::FOUND_CHARACTER) {
            text += std::string(" ") + portTr("Its character is there from the next start.");
        }
        // (its files stay in the mod's folder, where features/mods passes them over)
        if (pce::mods::HasProgramCode(files)) {
            text += std::string(" ") + portTr("Its code part is left out: it changes the console's program, which can't work here.");
        }
        Report(true, text);
    }
    stdfs::remove_all(unpacked, error);
}

/** A mod of one file, a script or a map. */
void InstallSingle(const stdfs::path& given, const std::string& place, const char* idStart) {
    const std::string shown = given.filename().u8string(), stem = given.stem().u8string();
    const std::vector<uint8_t> bytes = ReadSmallFile(given);
    std::error_code error;
    std::string id = idStart, name;
    for (const char c : ToSmall(stem)) {
        id += (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') ? c : '-';
    }
    for (const char c : stem) {
        name += static_cast<unsigned char>(c) < 32 ? "" : c == '"' || c == '\\' ? std::string("\\") + c : std::string(1, c);
    }
    const stdfs::path made = GetStage();
    stdfs::remove_all(made, error);
    if (bytes.empty() || !WriteText(made / stdfs::u8path(place), std::string(bytes.begin(), bytes.end())) ||
        !WriteText(made / "mod.json", "{\n  \"id\": \"" + id + "\",\n  \"name\": \"" + name + "\"\n}\n")) {
        stdfs::remove_all(made, error);
        Report(false, portTrf("Couldn't install %s: %s", shown.c_str(), portTr("The file can't be read, or it is too large.")));
        return;
    }
    const std::string text = GivePlace(made, stem);
    if (!text.empty()) {
        Report(true, text);
    }
}

/** The room of a map made in the map editor; empty: the file is something else. */
std::string GetMapRoom(const stdfs::path& path) {
    const std::vector<uint8_t> bytes = ReadSmallFile(path);
    std::string room;
    std::vector<PortMapThing> things;
    std::vector<std::string> errors;
    const bool isMap = !bytes.empty() && portMapEditsParse(std::string(bytes.begin(), bytes.end()), path.filename().u8string(), room, things, errors);
    return isMap && !things.empty() && portPathPlain(room.c_str()) ? room : std::string();
}

/** One picture goes to the player's own textures folder, where a texture is put by hand, too. */
void InstallPicture(const stdfs::path& given) {
    const std::string shown = given.filename().u8string();
    const stdfs::path folder = pce::mods::GetTexturesFolder(), place = folder / given.filename();
    std::error_code error;
    if (stdfs::exists(place, error)) {
        const stdfs::path kept = stdfs::absolute(pce::mods::GetModsFolder(), error).parent_path() / "mods_old";
        stdfs::create_directories(kept, error);
        stdfs::rename(place, GetFreePlace(kept, shown), error);
    }
    std::string why;
    if (CopyOne(given, place, &why)) {
        Report(true, portTrf("Put %s into the textures folder.", shown.c_str()));
    } else {
        stdfs::remove(place, error);
        Report(false, portTrf("Couldn't install %s: %s", shown.c_str(), why.c_str()));
    }
}

void InstallFile(const stdfs::path& given) {
    const std::string shown = given.filename().u8string();
    switch (GetFileKind(shown)) {
        case FILE_ARCHIVE: InstallMods(given); return;
        case FILE_LUA: InstallSingle(given, "lua/main.lua", "script."); return;
        case FILE_PICTURE: InstallPicture(given); return;
        case FILE_MAP: {
            const std::string room = GetMapRoom(given);
            if (!room.empty()) {
                InstallSingle(given, "maps/" + room + ".json", "map.");
                return;
            }
            break;
        }
        case FILE_CONSOLE: Report(false, portTrf("%s only changes the console's program. Such mods can't work here.", shown.c_str())); return;
        case FILE_DISC: Report(false, portTrf("%s is for the GameCube version. This game is another program, so it can't work here.", shown.c_str())); return;
        case FILE_OTHER: break;
    }
    Report(false, portTrf("%s: no mod for this game in it", shown.c_str()));
}

bool IsAddress(const std::string& path) { return path.find("://") != std::string::npos; }

/**
 * A file of a phone's picker has no name to open it by, only an address (Android's content://...), so it is copied to where
 * the installer can read it. Its name is what the address ends with, if that says something. Empty: it couldn't be copied.
 */
stdfs::path FetchPicked(const std::string& address, std::string* why) {
    std::string name;
    for (size_t i = 0; i < address.size(); i++) {
        const bool isCode = address[i] == '%' && i + 2 < address.size() && isxdigit(static_cast<unsigned char>(address[i + 1])) && isxdigit(static_cast<unsigned char>(address[i + 2]));
        name += isCode ? static_cast<char>(strtol(address.substr(i + 1, 2).c_str(), nullptr, 16)) : address[i];
        i += isCode ? 2 : 0;
    }
    name = name.substr(name.find_last_of("/\\:") + 1);
    const stdfs::path folder = pce::shared::GetSaveFolder() / "mods_picked";
    std::error_code error;
    stdfs::remove_all(folder, error);
    if (!portPathPlain(name.c_str())) {
        name = "mod";
    }
    if (GetFileKind(name) == FILE_OTHER) {
        // Named by a number: what it begins with says what it is.
        uint8_t head[8] = {};
        if (SDL_IOStream* const file = SDL_IOFromFile(address.c_str(), "rb")) {
            SDL_ReadIO(file, head, sizeof(head));
            SDL_CloseIO(file);
        }
        name += memcmp(head, "PK\3\4", 4) == 0 ? ".zip" : memcmp(head, "7z\xBC\xAF", 4) == 0 ? ".7z" : memcmp(head, "\x89PNG", 4) == 0 ? ".png" : "";
    }
    return CopyOne(stdfs::u8path(address), folder / stdfs::u8path(name), why, &address) ? folder / stdfs::u8path(name) : stdfs::path();
}

/** A linked game's texture pack, as it is, to where that game's packs are looked for. */
void InstallTextures(const stdfs::path& given, const std::string& folder, const std::string& game) {
    const stdfs::path user = stdfs::u8path(portSettingsUserPath()), packs = user / "textures" / stdfs::u8path(folder);
    const std::string shown = given.filename().u8string();
    std::error_code error;
    const bool isFolder = stdfs::is_directory(given, error);
    const bool isZip = !isFolder && EndsWith(ToSmall(shown), ".zip");  // (the loader reads a zip in place)
    const std::string name = isFolder || isZip ? shown : given.stem().u8string();
    const stdfs::path unpacked = packs / ".new-dropped";
    std::string why;
    bool isGood;
    if (isZip) {
        stdfs::create_directories(packs, error);
        {
            std::lock_guard<std::mutex> lock(s_Lock);
            s_Progress.total = stdfs::file_size(given, error);
        }
        isGood = CopyOne(given, unpacked, &why);
    } else {
        isGood = Stage(given, unpacked, &why);
    }
    if (isGood && stdfs::exists(packs / stdfs::u8path(name), error)) {
        stdfs::create_directories(user / "mods_old", error);
        stdfs::rename(packs / stdfs::u8path(name), GetFreePlace(user / "mods_old", name), error);
    }
    if (isGood) {
        stdfs::rename(unpacked, packs / stdfs::u8path(name), error);
        isGood = !error;
        why = error ? error.message() : "";
    }
    if (isGood) {
        Report(true, portTrf("Installed %s: a texture pack for %s", name.c_str(), game.c_str()));
    } else {
        stdfs::remove_all(unpacked, error);
        Report(false, portTrf("Couldn't install %s: %s", shown.c_str(), why.c_str()));
    }
}

void Work() {
    for (;;) {
        std::string path;
        std::pair<std::string, std::string> textures;
        {
            std::lock_guard<std::mutex> lock(s_Lock);
            if (s_Queue.empty()) {
                s_Progress = modmgr::Progress();
                s_IsWorking = false;
                return;
            }
            path = s_Queue.front();
            s_Queue.pop_front();
            const auto it = s_TexturesFor.find(path);
            if (it != s_TexturesFor.end()) {
                textures = it->second;
                s_TexturesFor.erase(it);
            }
            s_Progress.busy = true;
            s_Progress.item = IsAddress(path) ? "" : CleanPath(path).filename().u8string();
            s_Progress.done = s_Progress.total = 0;
            s_Progress.waiting = static_cast<int>(s_Queue.size());
        }
        std::string why;
        std::error_code error;
        const stdfs::path given = IsAddress(path) ? FetchPicked(path, &why) : CleanPath(path);
        if (given.empty()) {
            Report(false, portTrf("Couldn't install %s: %s", "", why.c_str()));
        } else if (!textures.first.empty()) {
            InstallTextures(given, textures.first, textures.second);
        } else if (stdfs::is_directory(given, error)) {
            InstallMods(given);
        } else {
            InstallFile(given);
        }
        if (IsAddress(path)) {
            stdfs::remove_all(pce::shared::GetSaveFolder() / "mods_picked", error);
        }
#if defined(TARGET_OS_IPHONE) && TARGET_OS_IPHONE
        portIosPickedDone(path.c_str());  // (the picker's own copy)
#endif
    }
}

void SDLCALL Picked(void*, const char* const* files, int) {
    if (files == nullptr) {  // the window couldn't open
        char why[1200];
        Report(false, portPickerError(why, sizeof(why), pce::mods::GetModsFolder().u8string().c_str()));
        return;
    }
    for (int i = 0; files[i] != nullptr; i++) {
        modmgr::install(files[i]);
    }
}

/** Whether a dropped file is for the installer: a picture or a list of values may be for another part of the program. */
bool IsWanted(const char* path) {
    const FileKind kind = GetFileKind(path);
    return kind == FILE_ARCHIVE || kind == FILE_LUA || kind == FILE_PICTURE || kind == FILE_CONSOLE || (kind == FILE_MAP && !GetMapRoom(stdfs::u8path(path)).empty()) ||
           (kind == FILE_DISC && EndsWith(ToSmall(path), "a")) || (kind == FILE_DISC && EndsWith(ToSmall(path), "ps"));
}

/** What is dropped on the window. Links to online rooms and the games that can be linked are for others. */
int OnEvent(const void* sdlEvent) {
    const SDL_Event* const event = static_cast<const SDL_Event*>(sdlEvent);
    switch (event->type) {
        case SDL_EVENT_DROP_BEGIN:
        case SDL_EVENT_DROP_POSITION:
            s_IsDragging = true;
            return 0;
        case SDL_EVENT_DROP_COMPLETE:
            s_IsDragging = false;
            return 0;
        case SDL_EVENT_DROP_FILE: {
            const char* const path = event->drop.data;
            std::error_code error;
            // Only what a mod can come in: this game's own files are dropped here, too (host/src/launcher.cpp).
            if (path == nullptr || portIsInviteLink(path) ||
                (!IsWanted(path) && !stdfs::is_directory(stdfs::u8path(path), error)) || portPm64LinkIsRom(path)) {
                return 0;
            }
            s_IsDragging = false;
            s_DroppedAt = SDL_GetTicks();
            modmgr::install(path);
            if (!gPortLauncherShown) {
                portSettingsOpenAt("Mods");
            }
            return 1;
        }
        default:
            return 0;
    }
}

struct Register {
    Register() { portSettingsAddOverlay(nullptr, OnEvent); }
} s_Register;

}  // namespace

namespace modmgr {

void install(const std::string& path) {
    if (path.empty()) {
        return;
    }
    std::lock_guard<std::mutex> lock(s_Lock);
    s_Queue.push_back(path);
    s_Progress.busy = true;
    if (!s_IsWorking) {
        s_IsWorking = true;
        portDetach(Work);
    } else {
        s_Progress.waiting = static_cast<int>(s_Queue.size());
    }
}

void installTexturesFor(const std::string& path, const std::string& folder, const std::string& game) {
    if (path.empty() || folder.empty() || folder.find_first_of("/\\.") != std::string::npos) {
        return;
    }
    {
        std::lock_guard<std::mutex> lock(s_Lock);
        s_TexturesFor[path] = {folder, game};
    }
    install(path);
}

bool canPickFiles() { return true; }
#ifdef __ANDROID__
// Its folder picker answers with an address that only Java can list; a mod comes there as one file.
bool canPickFolder() { return false; }
#else
bool canPickFolder() { return true; }
#endif

void pickFiles() {
#if defined(__ANDROID__) || (defined(TARGET_OS_IPHONE) && TARGET_OS_IPHONE)
    // (their pickers know kinds of files and not every ending: with a filter a .ttydmod couldn't be chosen)
    portShowOpenFileDialog(Picked, nullptr, SDL_GetKeyboardFocus(), nullptr, 0, nullptr, true);
#else
    static const SDL_DialogFileFilter FILTERS[] = {{"Mods (.zip, .ttydmod, .7z, .rar, .lua, .png, .dds, .json)", "zip;ttydmod;7z;rar;lua;png;dds;json"}, {"All files", "*"}};
    portShowOpenFileDialog(Picked, nullptr, SDL_GetKeyboardFocus(), FILTERS, 2, nullptr, true);
#endif
}

void pickFolder() { portShowOpenFolderDialog(Picked, nullptr, SDL_GetKeyboardFocus(), nullptr, false); }

Progress progress() {
    std::lock_guard<std::mutex> lock(s_Lock);
    return s_Progress;
}

std::vector<Result> results() {
    std::lock_guard<std::mutex> lock(s_Lock);
    return s_Results;
}

void clearResults() {
    std::lock_guard<std::mutex> lock(s_Lock);
    s_Results.clear();
}

bool poll() {
    if (s_Finished.exchange(0) == 0) {
        return false;
    }
    std::vector<Replaced> replaced;
    {
        std::lock_guard<std::mutex> lock(s_Lock);
        replaced.swap(s_Replaced);
    }
    if (!replaced.empty()) {
        // The new one stands where the old one stood, and is on if that was. (The list on the disk still has the old name.)
        std::vector<pce::mods::Entry> list;
        const std::vector<pce::mods::Entry> before = pce::mods::GetWrittenList();
        for (const Replaced& change : replaced) {
            if (list.empty()) {
                list = before;
            }
            const auto old = std::find_if(list.begin(), list.end(), [&](const pce::mods::Entry& entry) { return entry.name == change.old; });
            if (old == list.end() || change.old == change.next) {
                continue;
            }
            list.erase(std::remove_if(list.begin(), list.end(), [&](const pce::mods::Entry& entry) { return entry.name == change.next; }), list.end());
            const auto place = std::find_if(list.begin(), list.end(), [&](const pce::mods::Entry& entry) { return entry.name == change.old; });
            const bool isOn = place->isOn;
            place->isOn = false;
            list.insert(place, {change.next, isOn});
        }
        if (!list.empty()) {
            pce::mods::SetNextList(list);
        }
    }
    portModsReload();  // (it stands in the list at once, and the game takes what it can)
    listChanged(PORT_MOD_KIND_LANG);
    return true;
}

bool dragging() { return s_IsDragging; }

uint64_t droppedAt() { return s_DroppedAt; }

void listChanged(unsigned kinds) {
    if ((kinds & PORT_MOD_KIND_LANG) != 0) {
        portTrReloadPacks();
    }
}

Recognised recognise(const std::string& path) {
    Recognised result;
    const stdfs::path given = CleanPath(path);
    std::error_code error;
    const bool isFolder = stdfs::is_directory(given, error);
    result.name = given.filename().u8string();
    std::vector<std::pair<std::string, uint64_t>> listed;
    if (isFolder) {
        listed = ListFolder(given);
    } else {
        const FileKind kind = GetFileKind(result.name);
        if (kind == FILE_LUA || kind == FILE_PICTURE || (kind == FILE_MAP && !GetMapRoom(given).empty())) {
            result.ok = true;
            result.kind = kind == FILE_LUA ? kRecognisedLua : kind == FILE_PICTURE ? kRecognisedTexture : kRecognisedMod;
            result.name = result.id = given.stem().u8string();
            return result;
        }
        if (kind != FILE_ARCHIVE) {
            result.why = kind == FILE_DISC ? "for the GameCube version" : kind == FILE_CONSOLE ? "only patches for the console's program" : "not a mod file";
            return result;
        }
        if (!pce::mods::ListArchive(given, &listed, &result.why)) {
            return result;
        }
    }
    const std::vector<std::string> names = GetNames(listed);
    const std::vector<pce::mods::Found> found = pce::mods::FindMods(names);
    if (found.empty()) {
        result.why = pce::mods::IsForGameCube(names) ? "for the GameCube version" : pce::mods::HasProgramCode(names) ? "only patches for the console's program" : "no mod for this game in it";
        return result;
    }
    result.ok = true;
    result.name = isFolder ? given.filename().u8string() : given.stem().u8string();
    if (found.size() > 1) {
        result.kind = kRecognisedModFolder;
        return result;
    }
    const pce::mods::FoundKind kind = found[0].kind;
    result.kind = kind == pce::mods::FOUND_LANGUAGE    ? kRecognisedLangPack
                  : kind == pce::mods::FOUND_CHARACTER ? kRecognisedCharPack
                  : kind == pce::mods::FOUND_MOD       ? kRecognisedMod
                                                       : kRecognisedTexturePack;
    std::vector<uint8_t> json;
    if (isFolder) {
        json = ReadSmallFile(given / stdfs::u8path(found[0].root) / "mod.json");
    } else {
        pce::mods::ReadFromArchive(given, found[0].root + "mod.json", TEXT_MAX, &json);
    }
    const Facts facts = GetFacts(json, result.name);
    result.name = facts.name;
    result.id = facts.id;
    return result;
}

}  // namespace modmgr
