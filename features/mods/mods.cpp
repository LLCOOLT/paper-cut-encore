#include "mods.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <algorithm>
#include <atomic>
#include <fstream>
#include <map>
#include <mutex>
#include <set>

#if defined(__APPLE__)
#include <TargetConditionals.h>
#endif

#include "../framework/kit.h"
#include "../framework/package.h"
#include "../framework/settings.h"
#include "../shared/shared.h"
#include "archive.h"
#include "check_file.h"
#include "fs/manager.h"
#include "layout.h"
#include "pce/files.h"
#include "patches.h"
#include "scripts.h"
#include "pictures.h"
#include "wld/res/manager.h"

namespace pce {
namespace paper_cut {
void RunBeforeScan();  // mod_host.cpp
}  // namespace paper_cut

namespace mods {
namespace {

namespace stdfs = std::filesystem;
using shared::GetText;

const char LIST_FILE[] = "mods.txt";  // in the save folder: "+ NAME" or "- NAME", the first one wins
const int DEPTH_MAX = 6;              // folders around "romfs"

std::string ToSmall(std::string text) {
    for (char& c : text) {
        c = c >= 'A' && c <= 'Z' ? static_cast<char>(c - 'A' + 'a') : c;
    }
    return text;
}

/** The mods in the folder in the order of the list file; new ones come last, turned on. */
std::vector<Entry> ReadList() {
    // (with a list that can't be read now, none is on: which ones the player had turned off isn't known)
    const bool isKnown = CanReadList();
    std::set<std::string> found;
    std::error_code error;
    for (stdfs::directory_iterator it(GetModsFolder(), error); !error && it != stdfs::directory_iterator(); it.increment(error)) {
        std::error_code ignored;
        const std::string name = it->path().filename().u8string();
        if (name[0] != '.' && (it->is_directory(ignored) || (it->is_regular_file(ignored) && IsArchiveName(name)))) {
            found.insert(name);
        }
    }
    std::vector<Entry> list;
    for (const std::string& line : shared::ReadLines(shared::GetSaveFolder() / LIST_FILE)) {
        if (line.size() > 2 && (line[0] == '+' || line[0] == '-') && line[1] == ' ' && found.erase(line.substr(2)) != 0) {
            list.push_back({line.substr(2), line[0] == '+'});
        }
    }
    for (const std::string& name : found) {
        list.push_back({name, isKnown});
    }
    return list;
}

/** Notes every file under a "romfs". */
void ReadFiles(const stdfs::path& root, Mod* mod) {
    std::error_code error;
    const auto options = stdfs::directory_options::skip_permission_denied;
    for (stdfs::recursive_directory_iterator it(root, options, error); !error && it != stdfs::recursive_directory_iterator(); it.increment(error)) {
        std::error_code ignored;
        if (it->is_regular_file(ignored)) {
            // The first of two "romfs" folders in one mod counts.
            mod->files.emplace(ToSmall(it->path().lexically_relative(root).generic_u8string()), it->path());
        }
    }
}

/**
 * A usual font file, "fonts/YoshiFont_EN.ttf" or .otf, in the place of the game's outline font of that name. The game's own have
 * another ending and are scrambled; the font library reads both kinds (sdk/src/font/scalable_font.cpp).
 */
void ReadFonts(const stdfs::path& folder, Mod* mod) {
    static const char* const PLACES[] = {"font/yoshifont_en.bfotf", "font/yoshifont_jp.bfotf", "font/cn/yoshifont_cn.bfttf", "font/kr/yoshifont_kr.bfttf",
                                         "font/tw/yoshifont_tw.bfttf"};
    std::error_code error;
    for (stdfs::directory_iterator it(folder / "fonts", error); !error && it != stdfs::directory_iterator(); it.increment(error)) {
        const std::string ending = ToSmall(it->path().extension().u8string()), name = ToSmall(it->path().stem().u8string());
        std::error_code ignored;
        if ((ending != ".ttf" && ending != ".otf") || !it->is_regular_file(ignored)) {
            continue;
        }
        for (const char* const place : PLACES) {
            if (stdfs::path(place).stem().u8string() == name) {
                mod->files.emplace(place, it->path());  // (one in "romfs" counts first)
            }
        }
    }
}

/** Looks for "romfs" and for patches of the program in the folders of the mod. */
void Search(const stdfs::path& folder, int depth, Mod* mod) {
    std::error_code error;
    std::vector<stdfs::path> folders;
    for (stdfs::directory_iterator it(folder, error); !error && it != stdfs::directory_iterator(); it.increment(error)) {
        std::error_code ignored;
        const std::string name = ToSmall(it->path().filename().u8string());
        if (it->is_directory(ignored)) {
            if (name == "romfs") {
                ReadFiles(it->path(), mod);
            } else if (name == "exefs" || name == "exefs_patches") {
                mod->changesProgram = true;
            } else if (depth < DEPTH_MAX && !it->is_symlink(ignored)) {
                folders.push_back(it->path());
            }
        } else if (it->path().extension() == ".pchtxt" || it->path().extension() == ".ips") {
            mod->changesProgram = true;
        }
    }
    std::sort(folders.begin(), folders.end());
    for (const stdfs::path& next : folders) {
        Search(next, depth + 1, mod);
    }
}

int CountLines(const stdfs::path& folder) {
    int count = 0;
    std::error_code error;
    for (stdfs::recursive_directory_iterator it(folder, error); !error && it != stdfs::recursive_directory_iterator(); it.increment(error)) {
        if (it->path().extension() == ".txt") {
            count += static_cast<int>(ReadModFile(it->path()).size());
        }
    }
    return count;
}

// ---------------------------------------------------------------------------------------------------------------------
// Translations
// ---------------------------------------------------------------------------------------------------------------------

/** The folders of the game's texts, and the language that a translation in the place of each is chosen by (comfort_language.cpp). */
const struct {
    const char* folder;
    const char* over;
} TEXT_FOLDERS[] = {
    {"us_english_final", "en-US"}, {"eu_english", "en-GB"}, {"eu_german", "de"}, {"eu_french", "fr"}, {"us_french", "fr-CA"},
    {"eu_spanish", "es-ES"}, {"us_spanish", "es"}, {"eu_italian", "it"}, {"eu_dutch", "nl"}, {"jpja", "ja"},
    {"krko", "ko"}, {"cnzh", "zh"}, {"twzh", "zh-TW"},
};
const int WHOLE_TEXT = 30;  // of the 47 files that a language has: fewer are a mod that changes some texts

std::mutex& s_ChosenMutex = *new std::mutex;
std::string& s_Chosen = *new std::string;  // the mod of the chosen translation

bool IsChosen(const std::string& name) {
    std::lock_guard<std::mutex> lock(s_ChosenMutex);
    return s_Chosen == name;
}

Translation ReadTranslation(const stdfs::path& folder) {
    Translation translation;
    for (const std::string& line : ReadModFile(folder / "translation.txt")) {
        const size_t equals = line.find('=');
        const auto trim = [](std::string text) {
            const size_t begin = text.find_first_not_of(" \t\r");
            return begin == std::string::npos ? std::string() : text.substr(begin, text.find_last_not_of(" \t\r") - begin + 1);
        };
        if (equals == std::string::npos) {
            continue;
        }
        const std::string key = ToSmall(trim(line.substr(0, equals))), value = trim(line.substr(equals + 1));
        if (key == "name") {
            translation.name = value;
        } else if (key == "code") {
            translation.code = ToSmall(value);
        } else if (key == "over") {
            translation.over = value;
        } else if (key == "credits") {
            translation.credits = value;
        }
    }
    if (translation.name.empty()) {
        translation.name = translation.code;
    }
    if (!translation.name.empty() && translation.over.empty()) {
        translation.over = "en-US";
    }
    return translation;
}

/**
 * A translation for the console has no translation.txt and lies in the place of one of the game's languages. Those over another language
 * than American English would never be seen by somebody who doesn't know which one to choose.
 */
Translation GuessTranslation(const stdfs::path& folder, const std::string& name) {
    Translation translation;
    std::vector<stdfs::path> places = {folder};
    std::error_code error;
    for (stdfs::directory_iterator it(folder, error); !error && it != stdfs::directory_iterator(); it.increment(error)) {
        std::error_code ignored;
        if (it->is_directory(ignored)) {
            places.push_back(it->path());  // ("atmosphere/contents/ID" is deeper: the installer takes such folders away)
        }
    }
    for (const stdfs::path& place : places) {
        for (stdfs::directory_iterator it(place / "romfs" / "msg", error); !error && it != stdfs::directory_iterator(); it.increment(error)) {
            const std::string language = ToSmall(it->path().filename().u8string());
            for (const auto& known : TEXT_FOLDERS) {
                if (language != known.folder || strcmp(known.over, "en-US") == 0) {
                    continue;
                }
                int count = 0;
                std::error_code inner;
                for (stdfs::directory_iterator file(it->path(), inner); !inner && file != stdfs::directory_iterator(); file.increment(inner)) {
                    count++;
                }
                if (count >= WHOLE_TEXT) {
                    translation.name = IsArchiveName(name) ? stdfs::u8path(name).stem().u8string() : name;
                    translation.over = known.over;
                    translation.isGuessed = true;
                    return translation;
                }
            }
        }
        error.clear();
    }
    return translation;
}

struct State {
    bool isUsed;
    int number;
    std::vector<Mod> mods;

    explicit State(int newNumber) : isUsed(features::GetSetting("mods.use") != 0), number(newNumber) {
        std::set<std::string> taken;
        for (const Entry& entry : ReadList()) {
            Mod mod = ReadMod(entry.name);
            mod.isOn = entry.isOn && (mod.translation.name.empty() || IsChosen(mod.name));
            if (mod.isOn) {
                for (const auto& file : mod.files) {
                    mod.conflictCount += taken.insert(file.first).second ? 0 : 1;
                }
            }
            fprintf(stderr, "[mods] %s: %s, %d files, %d texts, %d things, %d files are another mod's%s\n", mod.name.c_str(),
                    !isUsed ? "mods are off" : mod.isOn ? "on" : "off", static_cast<int>(mod.files.size()), mod.textCount,
                    mod.thingCount, mod.conflictCount, mod.changesProgram ? ", changes the program (left out)" : "");
            mods.push_back(std::move(mod));
        }
    }
};

/** Never destroyed, older ones neither: threads that load files may ask until the very end. */
std::mutex& s_StateMutex = *new std::mutex;
std::atomic<const State*> s_State{nullptr};
const State& GetState() {
    const State* state = s_State.load();
    if (state == nullptr) {
        std::lock_guard<std::mutex> lock(s_StateMutex);
        state = s_State.load();
        if (state == nullptr) {
            paper_cut::RunBeforeScan();
            state = new State(1);
            s_State.store(state);
        }
    }
    return *state;
}

/** What the game was given for the names it asked for, and which files of mods can't be used. */
struct Given {
    std::mutex mutex;
    std::map<std::string, std::string> mods;  // by the plain name: the mod whose file it was; empty: the game's own
    std::map<std::string, bool> isSound;      // by the path of a mod's file
    std::map<std::string, std::string> broken;  // by the mod: the first such file and why
};
Given& GetGiven() {
    static Given* s_Given = new Given;
    return *s_Given;
}

bool CheckFile(const Mod& mod, const std::string& name, const stdfs::path& file) {
    Given& given = GetGiven();
    const std::string path = file.u8string();
    {
        std::lock_guard<std::mutex> lock(given.mutex);
        const auto known = given.isSound.find(path);
        if (known != given.isSound.end()) {
            return known->second;
        }
    }
    std::string why;
    const bool isSound = IsFileSound(file, &why);
    std::lock_guard<std::mutex> lock(given.mutex);
    given.isSound[path] = isSound;
    if (!isSound) {
        given.broken.emplace(mod.name, name + ": " + why);
        fprintf(stderr, "[mods] %s: romfs/%s is left out, %s\n", mod.name.c_str(), name.c_str(), why.c_str());
    }
    return isSound;
}

void NoteGiven(const std::string& plain, const std::string& mod) {
    std::lock_guard<std::mutex> lock(GetGiven().mutex);
    GetGiven().mods[plain] = mod;
}

/** The mod that gives a file under this plain name now, if there is one. */
const Mod* FindGiver(const State& state, const std::string& plain) {
    for (const Mod& mod : state.mods) {
        if (state.isUsed && mod.isOn && (mod.files.count(plain) != 0 || mod.files.count(plain + ".zst") != 0)) {
            return &mod;
        }
    }
    return nullptr;
}

/** Files that features have made for the game, by their names among its own. Never destroyed either. */
struct MadeFiles {
    std::mutex mutex;
    std::map<std::string, stdfs::path> files;
};
MadeFiles& GetMadeFiles() {
    static MadeFiles* s_Files = new MadeFiles;
    return *s_Files;
}

/**
 * A file of the game is looked for. The game asks for "NAME.zst" (packed) first and takes NAME when there is none. So a
 * mod that has NAME alone has to hide the game's packed one, and a packed one of a mod below it.
 */
bool Redirect(const std::string& path, std::string* hostPath) {
    {
        std::lock_guard<std::mutex> lock(GetMadeFiles().mutex);
        const auto made = GetMadeFiles().files.find(ToSmall(path));
        if (made != GetMadeFiles().files.end()) {
            *hostPath = made->second.u8string();
            return true;
        }
    }
    const State& state = GetState();
    const std::string name = ToSmall(path);
    const bool isPacked = name.size() > 4 && name.compare(name.size() - 4, 4, ".zst") == 0;
    const std::string plain = isPacked ? name.substr(0, name.size() - 4) : name;
    for (const Mod& mod : state.mods) {
        if (!mod.isOn) {
            continue;
        }
        const auto found = mod.files.find(name);
        if (found != mod.files.end() && CheckFile(mod, name, found->second)) {
            NoteGiven(plain, mod.name);
            *hostPath = found->second.u8string();
            return true;
        }
        const auto unpacked = isPacked ? mod.files.find(plain) : mod.files.end();
        if (unpacked != mod.files.end() && CheckFile(mod, plain, unpacked->second)) {
            hostPath->clear();  // no file has an empty path
            return true;
        }
    }
    NoteGiven(plain, "");
    return false;
}

// Before the game starts, so that no file is opened without it. Nothing is read yet: the folders aren't known.
struct Installer {
    Installer() { files::SetRomRedirect(Redirect); }
} s_Installer;

// ---------------------------------------------------------------------------------------------------------------------
// The list in the menu
// ---------------------------------------------------------------------------------------------------------------------

const Mod* FindMod(const std::string& name) {
    for (const Mod& mod : GetMods()) {
        if (mod.name == name) {
            return &mod;
        }
    }
    return nullptr;
}

std::u16string GetAbout(const std::string& name) {
    const std::u16string title = features::ToWide(name);
    const Mod* mod = FindMod(name);
    if (mod == nullptr) {
        return title;  // it came while the program ran
    }
    const auto number = [](size_t value) { return features::ToWide(std::to_string(value)); };
    if (mod->changesProgram) {
        return GetText("MODS_PROGRAM", {title});
    }
    if (mod->conflictCount > 0) {
        return GetText("MODS_CONFLICT", {title, number(mod->conflictCount)});
    }
    return GetText("MODS_ABOUT", {title, number(mod->files.size()), number(mod->textCount), number(mod->pictureCount), number(mod->thingCount)});
}

/** Changes the entry of the mod in the next list: turns it over, or moves it by `step`. */
void Change(const std::string& name, bool turnsOver, int step) {
    std::vector<Entry> list = GetNextList();
    for (size_t i = 0; i < list.size(); i++) {
        if (list[i].name == name) {
            list[i].isOn = list[i].isOn != turnsOver;
            const size_t to = i + step;
            if (to < list.size()) {
                std::swap(list[i], list[to]);
            }
            SetNextList(list);
            Refresh();
            return;
        }
    }
}

void OpenMod(const std::string& name) {
    shared::Page page;
    page.text = [name] { return GetAbout(name); };
    page.rows = [name] {
        const std::vector<Entry> list = GetNextList();
        std::vector<shared::Row> rows;
        for (size_t i = 0; i < list.size(); i++) {
            if (list[i].name != name) {
                continue;
            }
            rows.push_back({GetText(list[i].isOn ? "MODS_TURN_OFF" : "MODS_TURN_ON"), [name] {
                Change(name, true, 0);
                shared::ClosePage();
            }});
            if (i > 0) {
                rows.push_back({GetText("MODS_UP"), [name] { Change(name, false, -1); shared::ClosePage(); }});
            }
            if (i + 1 < list.size()) {
                rows.push_back({GetText("MODS_DOWN"), [name] { Change(name, false, 1); shared::ClosePage(); }});
            }
        }
        return rows;
    };
    shared::OpenPage(page);
}

void OpenList() {
    shared::Page page;
    page.text = [] { return GetText(GetNextList().empty() ? "MODS_NONE" : "MODS_ALL"); };
    page.rows = [] {
        std::vector<shared::Row> rows;
        for (const Entry& entry : GetNextList()) {
            const std::string name = entry.name;
            rows.push_back({GetText("MODS_ROW", {features::ToWide(name), GetText(entry.isOn ? "FRAMEWORK_ON" : "FRAMEWORK_OFF")}),
                            [name] { OpenMod(name); }});
        }
        return rows;
    };
    shared::OpenPage(page);
}

void Update() {
    if (shared::TakeAction("mods.list")) {
        OpenList();
    }
    if ((features::GetSetting("mods.use") != 0) != AreModsUsed()) {
        Refresh();
    }
    if (AreModsUsed()) {
        ApplyTexts();
        UpdateRooms();
        UpdateScripts();
    }
}

shared::EachFrame s_EachFrame(Update);

std::vector<void (*)()>& GetListeners() {
    static std::vector<void (*)()> s_Listeners;
    return s_Listeners;
}

/** Whether files can be made in a folder, which is made for that. */
bool CanWrite(const stdfs::path& folder) {
    std::error_code error;
    stdfs::create_directories(folder, error);
    const stdfs::path trial = folder / ".write-test";
    FILE* const file = fopen(trial.u8string().c_str(), "wb");
    if (file == nullptr) {
        return false;
    }
    fclose(file);
    stdfs::remove(trial, error);
    return true;
}

stdfs::path FindModsFolder() {
    if (const char* folder = getenv("PCE_MODS")) {
        return stdfs::u8path(folder);
    }
    // Beside the saves ("save" in the folder of all that is the player's): on a phone that is what the Files app shows.
    const stdfs::path own = shared::GetSaveFolder().parent_path() / "mods";
#if defined(__ANDROID__) || (defined(TARGET_OS_IPHONE) && TARGET_OS_IPHONE)
    return own;
#else
    std::error_code error;
#if defined(__APPLE__)
    return stdfs::is_directory("mods", error) ? stdfs::path("mods") : own;  // (the program's folder is inside the app, which is signed)
#else
    // (another launcher that starts this one opens the folder beside the saves, so once it is there it counts)
    return stdfs::is_directory("mods", error) || (!stdfs::is_directory(own, error) && CanWrite("mods")) ? stdfs::path("mods") : own;
#endif
#endif
}

/**
 * The files of a .zip that lies in the mods folder, unpacked into the save folder once, and again when the .zip is another.
 * Empty, with why: it can't be read.
 */
stdfs::path GetUnpacked(const std::string& name, std::string* why) {
    static std::mutex s_Mutex;
    std::lock_guard<std::mutex> lock(s_Mutex);
    std::error_code error;
    const stdfs::path file = GetModsFolder() / stdfs::u8path(name), all = shared::GetSaveFolder() / "mods_unpacked";
    const std::string stamp = std::to_string(stdfs::file_size(file, error)) + "-" + std::to_string(static_cast<long long>(stdfs::last_write_time(file, error).time_since_epoch().count()));
    const stdfs::path place = all / stdfs::u8path(name) / stamp;
    if (!stdfs::is_directory(place, error)) {
        stdfs::remove_all(all / stdfs::u8path(name), error);  // of an older one
        const stdfs::path next = all / stdfs::u8path(name) / ".new";
        stdfs::create_directories(next, error);
        if (!UnpackArchive(file, next, [](uint64_t) {}, why)) {
            stdfs::remove_all(next, error);
            return stdfs::path();
        }
        stdfs::rename(next, place, error);
        fprintf(stderr, "[mods] %s: unpacked\n", name.c_str());
    }
    std::vector<std::string> names;
    for (stdfs::recursive_directory_iterator it(place, error); !error && it != stdfs::recursive_directory_iterator(); it.increment(error)) {
        std::error_code ignored;
        if (it->is_regular_file(ignored)) {
            names.push_back(it->path().lexically_relative(place).generic_u8string());
        }
    }
    const std::vector<Found> found = FindMods(names);
    if (found.empty()) {
        *why = "There is no mod for this game in it.";
        return stdfs::path();
    }
    if (found.size() > 1) {
        *why = "It holds several mods: add it on the Mods page, which takes each of them.";
        return stdfs::path();
    }
    return found[0].root.empty() ? place : place / stdfs::u8path(found[0].root.substr(0, found[0].root.size() - 1));
}

}  // namespace

stdfs::path GetModsFolder() {
    // (kept once the save folder is known; some ask before)
    static std::mutex s_Mutex;
    static stdfs::path s_Folder;
    std::lock_guard<std::mutex> lock(s_Mutex);
    if (s_Folder.empty()) {
        const stdfs::path found = FindModsFolder();
        if (files::GetSaveDirectory().empty()) {
            return found;
        }
        s_Folder = found;
    }
    return s_Folder;
}

/** Where a mod's files are; with why nothing of it can be read, a folder that isn't there. */
static stdfs::path FindFolder(const std::string& name, std::string* problem) {
    const stdfs::path folder = GetModsFolder() / stdfs::u8path(name);
    std::error_code error;
    if (!stdfs::is_regular_file(folder, error)) {
        return folder;
    }
    const stdfs::path unpacked = GetUnpacked(name, problem);
    return unpacked.empty() ? shared::GetSaveFolder() / "mods_unpacked" / "none" : unpacked;
}

std::vector<std::pair<std::string, Translation>> FindTranslations() {
    std::vector<std::pair<std::string, Translation>> found;
    if (features::GetSetting("mods.use") == 0) {
        return found;
    }
    for (const Entry& entry : ReadList()) {
        std::string problem;
        const stdfs::path folder = entry.isOn ? FindFolder(entry.name, &problem) : stdfs::path();
        if (!entry.isOn || !problem.empty()) {
            continue;
        }
        Translation translation = ReadTranslation(folder);
        if (translation.name.empty()) {
            translation = GuessTranslation(folder, entry.name);
        }
        if (!translation.name.empty()) {
            found.emplace_back(entry.name, translation);
        }
    }
    return found;
}

bool ChooseTranslation(const std::string& mod) {
    std::lock_guard<std::mutex> lock(s_ChosenMutex);
    const bool isAnother = s_Chosen != mod;
    s_Chosen = mod;
    return isAnother;
}

Mod ReadMod(const std::string& name) {
    Mod mod;
    mod.name = name;
    std::error_code error;
    mod.folder = FindFolder(name, &mod.problem);
    if (!mod.problem.empty()) {
        return mod;
    }
    mod.translation = ReadTranslation(mod.folder);
    Search(mod.folder, 0, &mod);
    ReadFonts(mod.folder, &mod);
    mod.textCount = CountLines(mod.folder / "texts");
    mod.thingCount = CountLines(mod.folder / "maps");
    mod.patchCount = static_cast<int>(GetPatchTargets(mod).size());
    for (stdfs::recursive_directory_iterator it(mod.folder / "textures", error); !error && it != stdfs::recursive_directory_iterator(); it.increment(error)) {
        mod.pictureCount += IsPicture(it->path()) ? 1 : 0;
    }
    return mod;
}

void AddMadeFile(const std::string& name, const stdfs::path& file) {
    std::lock_guard<std::mutex> lock(GetMadeFiles().mutex);
    GetMadeFiles().files[ToSmall(name)] = file;
}

const std::vector<Mod>& GetMods() { return GetState().mods; }
bool AreModsUsed() { return GetState().isUsed; }
bool IsListRead() { return s_State.load() != nullptr; }
int GetListNumber() { return GetState().number; }

void Refresh() {
    const State* const next = new State(GetState().number + 1);
    {
        std::lock_guard<std::mutex> lock(GetGiven().mutex);
        GetGiven().isSound.clear();  // (a file may have been put right)
        GetGiven().broken.clear();
    }
    s_State.store(next);
    // Copies that the game made of files before use would be the old list's. One that is being read stays for that.
    if (fs::g_Manager != nullptr) {
        std::lock_guard<nn::os::Mutex> lock(fs::g_Manager->m_CacheMutex);
        for (const auto& copy : fs::g_Manager->m_CacheList) {
            nn::fs::DeleteFile(copy.cachePath.c_str());
        }
        fs::g_Manager->m_CacheList.clear();
    }
    ReadPatches();
    ReadTextsAgain();
    RefreshPictures();
    for (void (*const function)() : GetListeners()) {
        function();
    }
}

void OnRefresh(void (*function)()) { GetListeners().push_back(function); }

int CountKeptFiles(const Mod& mod) {
    using namespace wld::res;
    if (g_ResManager == nullptr || fs::g_Manager == nullptr) {
        return 0;
    }
    std::set<std::string> passing, lasting;  // what goes with the room or the battle, and what stays
    for (u32 category = 0; category < Manager::CATEGORY_COUNT; category++) {
        const bool goes = category == RES_CATEGORY_MAP || category == RES_CATEGORY_MAP_SCRIPT || category == RES_CATEGORY_MAP_CACHE || category == RES_CATEGORY_BATTLE;
        for (const Res& resource : g_ResManager->m_Lists[category]) {
            (goes ? passing : lasting).insert(ToSmall(resource.m_Name));
        }
    }
    {
        std::lock_guard<nn::os::Mutex> lock(fs::g_Manager->m_FileMutex);
        for (const fs::File& file : fs::g_Manager->m_Files) {
            const std::string name = file.getName() != nullptr ? ToSmall(file.getName()) : "";
            if (passing.count(name) == 0) {
                lasting.insert(name);
            }
        }
    }
    const State& state = GetState();
    int count = 0;
    std::lock_guard<std::mutex> lock(GetGiven().mutex);
    for (const auto& file : mod.files) {
        const std::string& name = file.first;
        const std::string plain = name.size() > 4 && name.compare(name.size() - 4, 4, ".zst") == 0 ? name.substr(0, name.size() - 4) : name;
        const auto given = GetGiven().mods.find(plain);
        const Mod* const giver = FindGiver(state, plain);
        const std::string wanted = giver != nullptr ? giver->name : "";
        if (given != GetGiven().mods.end() && given->second != wanted && (given->second == mod.name || wanted == mod.name) &&
            lasting.count("contents:/" + plain) != 0) {
            count++;
        }
    }
    return count;
}

std::string GetBrokenFile(const std::string& mod) {
    std::lock_guard<std::mutex> lock(GetGiven().mutex);
    const auto found = GetGiven().broken.find(mod);
    return found != GetGiven().broken.end() ? found->second : "";
}

std::vector<Entry> GetNextList() { return ReadList(); }

std::vector<Entry> GetWrittenList() {
    std::vector<Entry> list;
    for (const std::string& line : shared::ReadLines(shared::GetSaveFolder() / LIST_FILE)) {
        if (line.size() > 2 && (line[0] == '+' || line[0] == '-') && line[1] == ' ') {
            list.push_back({line.substr(2), line[0] == '+'});
        }
    }
    for (const Entry& entry : ReadList()) {
        if (std::none_of(list.begin(), list.end(), [&entry](const Entry& one) { return one.name == entry.name; })) {
            list.push_back(entry);
        }
    }
    return list;
}

bool SetNextList(const std::vector<Entry>& list) {
    if (!CanReadList()) {
        return false;  // (it would lose what the player had chosen)
    }
    std::vector<std::string> lines;
    for (const Entry& entry : list) {
        lines.push_back((entry.isOn ? "+ " : "- ") + entry.name);
    }
    return shared::WriteLines(shared::GetSaveFolder() / LIST_FILE, lines);
}

std::vector<std::string> ReadModFile(const stdfs::path& file) {
    // (all of the game's texts in one language are some 3 MB)
    constexpr uintmax_t LARGEST = 32 * 1024 * 1024;
    std::error_code error;
    const uintmax_t size = stdfs::file_size(file, error);
    if (error || size > LARGEST) {
        if (!error) {
            fprintf(stderr, "[mods] %s is too large and left out\n", file.u8string().c_str());
        }
        return {};
    }
    std::vector<std::string> lines = shared::ReadLines(file);
    if (!lines.empty() && lines[0].compare(0, 3, "\xEF\xBB\xBF") == 0) {
        lines[0].erase(0, 3);  // the mark some editors put before UTF-8
    }
    lines.erase(std::remove_if(lines.begin(), lines.end(), [](const std::string& line) {
        const size_t begin = line.find_first_not_of(" \t");
        return begin == std::string::npos || line[begin] == '#';
    }), lines.end());
    return lines;
}

bool CanReadList() {
    const stdfs::path file = shared::GetSaveFolder() / LIST_FILE;
    std::error_code error;
    const uintmax_t size = stdfs::file_size(file, error);
    return error || size == 0 || std::ifstream(file).get() != std::ifstream::traits_type::eof();
}

}  // namespace mods
}  // namespace pce
