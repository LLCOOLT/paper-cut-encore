// Your games in Paper Cut's launcher. Paper Mario 64, Super Paper Mario and Sticker Star are linked by Paper Cut's own files
// (settings/features/pm64_link.cpp, spm_link.cpp, ss_link.cpp); here are the games that only this one uses, on its own links
// (features/launcher/launcher.cpp), and Add a game, which gives a file to the link it is for.
#include "shared/windows_headers.h"  // before SDL, which brings the processor's own instructions

#include <SDL3/SDL.h>
#include <aurora/aurora.h>

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <map>
#include <memory>
#include <mutex>
#include <string>
#include <vector>

#include "encore/launcher.h"
#include "launcher.h"
#include "launcher_game.h"
#include "enhancement_presets.h"
#include "file_util.h"
#include "port/aurora_pc.h"
#include "port/launcher_chosen_disc.h"
#include "port/link_wait.h"
#include "port/offscreen.h"
#include "port/pm64.h"
#include "port/remake_tree.h"
#include "port/settings.h"
#include "port/spm.h"
#include "port/sticker_star.h"
#include "port/tr.h"
#include "port/your_games.h"

namespace {

using namespace pce;

typedef launcher::LinkedGameInfo Info;

const char GAMECUBE[] = "gc_ttyd";  // the GameCube game, for its music, its sounds, its words and its look

std::vector<Info> s_Games;
bool s_IsRead = false;
bool s_IsStale = false;
std::string s_Said;    // how the last Add a game went, translated
int s_SaidState = 0;   // your_games.h: 1 done, 0 not, 2 still at it

/** Looks for the games again. It opens files, so only when something has changed. */
void Refresh() {
    const paper_cut::LauncherHost* const host = paper_cut::GetLauncherHost();
    s_Games = launcher::GetLinkedGames(host != nullptr ? host->data : "");
    s_IsRead = true;
    s_IsStale = false;
}

/** Never null: a game this version has no link for is one that isn't linked. */
const Info* Find(const char* id) {
    static const Info s_None;
    if (!s_IsRead) {
        Refresh();
    }
    for (const Info& game : s_Games) {
        if (game.id == id) {
            return &game;
        }
    }
    return &s_None;
}

struct Job {
    std::string id, path, error;
    bool isDone = false;
    bool isAdded = false;  // from Add a game, which says how it went
};

void Link(void* user) {
    Job& job = *static_cast<Job*>(user);
    char why[512] = "";
    const char* const path = job.path.c_str();
    const bool isPm64 = job.id == "pm64", isSpm = job.id == "spm", isSs = job.id == "ss";
    if ((isPm64 && portPm64LinkFile(path, why, sizeof(why)) == PM64_NONE) || (isSpm && portSpmLinkPath(path, why, sizeof(why)) != PORT_SPM_LINKED) ||
        (isSs && portSsLinkPath(path, why, sizeof(why)) != PORT_SS_LINKED)) {
        job.error = why;
        return;
    }
    job.isDone = isPm64 || isSpm || isSs || launcher::LinkGame(job.id, job.path, &job.error);
}

/** The name of a game with a link, for a sentence about it. */
const char* GetTitle(const std::string& id) {
    return id == "pm64" ? "Paper Mario 64" : id == "spm" ? "Super Paper Mario" : id == "ss" ? "Sticker Star" : id == GAMECUBE ? "The GameCube game" : Find(id.c_str())->title.c_str();
}

void Finish(void* user, int) {
    Job* const job = static_cast<Job*>(user);
    Refresh();
    if (job->isDone && job->id == "pm64") {
        portPresetPm64Linked();  // the launcher asks whether all of its content shall be on
    }
    if (job->isAdded) {
        s_SaidState = job->isDone ? 1 : 0;
        s_Said = job->isDone ? portTrf("%s is linked.", portTr(GetTitle(job->id))) : job->error;
    }
    printf("[launcher] %s: %s\n", job->id.c_str(), job->isDone ? "linked" : job->error.c_str());
    fflush(stdout);
    delete job;
}

/** Reads the player's file behind the stage, which goes on moving. */
void Start(const char* id, const std::string& path, bool isAdded) {
    Job* const job = new Job;
    job->id = id;
    job->path = path;
    job->isAdded = isAdded;
    portLinkLater("Linking the game", Link, Finish, job, 0);
}

#if PORT_OWN_PICKER
const SDL_DialogFileFilter GAME_FILES[] = {{"A game: disc image or ROM", "bin;romfs;nup;z64;v64;n64;rvz;wia;3ds;cci;cia;ncch;iso;gcm"}, {"All files", "*"}};
const SDL_DialogFileFilter GAMECUBE_FILES[] = {{"A disc image", "iso;gcm"}, {"All files", "*"}};

// What a dialog has answered, on whatever thread the system answers. TakePicked takes it at the next frame.
std::mutex s_PickLock;
std::string s_PickId, s_PickPath, s_PickError;

void SDLCALL OnPicked(void* user, const char* const* files, int) {
    char why[512] = "";
    if (files == nullptr) {
        portPickerError(why, sizeof(why), nullptr);
    }
    const std::lock_guard<std::mutex> lock(s_PickLock);
    s_PickId = static_cast<const char*>(user);
    s_PickPath = files != nullptr && files[0] != nullptr ? files[0] : "";
    s_PickError = why;
}
#endif

/** `id` is asked for by the answer, too: a text that stays. */
void Pick(const char* id, bool isFolder) {
#if PORT_OWN_PICKER
    // The pages go on while the dialog is open. For a system without one, and for a player with a controller, Paper Cut's own
    // file browser opens in its place (settings/features/file_browser.cpp).
    if (isFolder) {
        portShowOpenFolderDialog(OnPicked, const_cast<char*>(id), SDL_GetKeyboardFocus(), nullptr, false);
    } else {
        portShowOpenFileDialog(OnPicked, const_cast<char*>(id), SDL_GetKeyboardFocus(), strcmp(id, GAMECUBE) == 0 ? GAMECUBE_FILES : GAME_FILES, 2, nullptr, false);
    }
#else
    const paper_cut::LauncherHost* const host = paper_cut::GetLauncherHost();
    if (host == nullptr) {
        return;
    }
    const std::string path = isFolder ? host->askForFolder() : host->askForFile(Find(id)->fileFilter);
    if (!path.empty()) {
        Start(id, path, false);
    }
#endif
}

void TakePicked() {
#if PORT_OWN_PICKER
    std::string id, path, error;
    {
        const std::lock_guard<std::mutex> lock(s_PickLock);
        id.swap(s_PickId);
        path.swap(s_PickPath);
        error.swap(s_PickError);
    }
    if (!path.empty()) {
        Start(id.c_str(), path, false);
    } else if (!error.empty()) {
        s_Said = error;
        s_SaidState = 0;
    }
#endif
}

/** "*.rvz;*.wia" as the choice between a file and a folder says it: ".rvz, .wia". */
std::string GetKinds(const std::string& filter) {
    std::string kinds;
    for (const char c : filter) {
        kinds += c == ';' ? ", " : c == '*' ? "" : std::string(1, c);
    }
    return kinds;
}

void Unlink(const char* id) {
    launcher::UnlinkGame(id);
    s_IsStale = true;  // the page being drawn has the old list in its hands
}

bool EndsWith(const std::string& path, std::initializer_list<const char*> endings) {
    for (const char* ending : endings) {
        const size_t length = strlen(ending);
        if (path.size() > length && SDL_strcasecmp(path.c_str() + path.size() - length, ending) == 0) {
            return true;
        }
    }
    return false;
}

/** The file begins as a disc of the GameCube game does: with its number, whatever the region, and the console's own mark. A save
 * from an emulator (.gci) begins with the same number, but has no such mark. */
bool IsGameCubeDisc(const std::filesystem::path& path) {
    char start[0x20] = {};
    std::ifstream file(path, std::ios::binary);
    return file.read(start, sizeof(start)) && memcmp(start, "G8M", 3) == 0 && memcmp(start + 0x1c, "\xC2\x33\x9F\x3D", 4) == 0;
}

/** The link that a file is for: by its kind, else by what the links find in it. Null: no game's. */
const char* GetLinkOf(const std::string& path) {
    std::error_code error;
    if (std::filesystem::is_directory(std::filesystem::u8path(path), error)) {
        // A folder as Dolphin extracts a disc, or one with a 3DS game's files.
        const std::filesystem::path folder = std::filesystem::u8path(path);
        if (IsGameCubeDisc(folder / "sys" / "boot.bin")) {
            return GAMECUBE;
        }
        if (std::filesystem::exists(folder / "sys" / "boot.bin", error) || std::filesystem::exists(folder / "files" / "rel" / "relF.bin", error) ||
            std::filesystem::exists(folder / "rel" / "relF.bin", error)) {
            return "spm";
        }
        return std::filesystem::is_directory(folder / "NWTexture", error) ? "ss" : nullptr;
    }
    if (IsGameCubeDisc(std::filesystem::u8path(path))) {
        return GAMECUBE;
    }
    // (a phone's picker often gives no name, and then the links look into the file)
    return EndsWith(path, {".z64", ".v64", ".n64"}) || portPm64LinkIsRom(path.c_str()) ? "pm64"
           : EndsWith(path, {".rvz", ".wia"}) || portSpmIsCandidate(path.c_str())      ? "spm"
           : EndsWith(path, {".3ds", ".cci", ".cia", ".ncch"}) || portSsIsCandidate(path.c_str())
               ? "ss"
               : nullptr;
}

// --- The game's update, whose files are read over the game's ---

/** The copies on the launcher's list, as they stand in its file. */
std::vector<std::string> GetCopies() {
    std::vector<std::string> copies;
    std::ifstream file(std::filesystem::u8path(portSettingsUserPath()) / "library.txt");
    for (std::string line; std::getline(file, line);) {
        while (!line.empty() && (line.back() == '\r' || line.back() == ' ')) {
            line.pop_back();
        }
        if (!line.empty()) {
            copies.push_back(portfile::resolvePath(line));
        }
    }
    return copies;
}

bool FindCopy(const std::string& path, files::RomSource* game, files::RomVersion* version) {
    std::string ignored;
    const std::shared_ptr<files::RomFiles> opened =
        paper_cut::GetLauncherHost()->findGame(path, game, &ignored) ? files::RomFiles::Open(*game) : nullptr;
    *version = opened != nullptr ? files::GetRomVersion(*opened) : files::ROM_OTHER_GAME;
    return opened != nullptr;
}

/** A copy of the game is added: with the update that was added before it or lies in its folder. Otherwise it is said how it can have one. */
void TakeUpdateFor(const char* path) {
    const paper_cut::LauncherHost& host = *paper_cut::GetLauncherHost();
    files::RomSource game;
    files::RomVersion version;
    if (!FindCopy(path, &game, &version)) {
        return;
    }
    const std::vector<std::string> copies = GetCopies();
    if (std::find(copies.begin(), copies.end(), path) == copies.end() && !host.getUpdateOf(game.game).empty()) {
        // Taken off the list and added again, a copy begins anew.
        host.setUpdateOf(game.game, "");
        FindCopy(path, &game, &version);
    }
    const std::string kept = host.getUpdateOf("");
    std::string update;
    if (version == files::ROM_100 && !kept.empty() && host.findUpdate(kept, &update)) {
        host.setUpdateOf(game.game, update);
        FindCopy(path, &game, &version);
    }
    if (version == files::ROM_101 && !kept.empty()) {
        host.setUpdateOf("", "");
    }
    if (!game.update.empty()) {
        s_Said = portTr("The game and its update are read together, as version 1.0.1.");
    } else if (version == files::ROM_100) {
        const std::string beside = host.findUpdateBeside(game.game);
        s_Said = beside.empty() ? portTr("This is version 1.0.0, and it plays as it is. If you have extracted the update as well, add its folder the same way.")
                                : portTrf("This is version 1.0.0, and it plays as it is. The update lies beside it. To play version 1.0.1, add that folder as well: %s", beside.c_str());
    }
    paper_cut::NoteVersions();
}

/** The update alone is added: to the chosen copy, else to the first that has none, else it is kept until there is one. */
void AddUpdate(const char* path) {
    const paper_cut::LauncherHost& host = *paper_cut::GetLauncherHost();
    std::string update;
    if (!host.findUpdate(path, &update)) {
        return;
    }
    std::vector<std::string> copies = GetCopies();
    char chosen[4096];
    if (portLauncherChosenDisc(chosen, sizeof(chosen)) != 0) {
        copies.insert(copies.begin(), chosen);
    }
    bool hasNewer = false;
    for (const std::string& copy : copies) {
        files::RomSource game;
        files::RomVersion version;
        if (!FindCopy(copy, &game, &version)) {
            continue;
        }
        if (version == files::ROM_100) {
            host.setUpdateOf(game.game, update);
            paper_cut::NoteVersions();
            s_Said = portTr("The update is added to your game, which is version 1.0.1 now.");
            return;
        }
        hasNewer = true;
    }
    if (hasNewer) {
        s_Said = portTr("Your game has this update already.");
        return;
    }
    host.setUpdateOf("", update);
    s_SaidState = 0;
    s_Said = portTr("That is only the update. It is remembered: now add the folder of the game itself.");
}

// The games that only this one uses, in the order of the launcher's cards.
const struct {
    const char* id;
    const char* name;
} OTHERS[] = {{GAMECUBE, "The GameCube game"}, {"ost_cs", "Color Splash music"}, {"ost_tok", "Origami King music"}};

}  // namespace

std::vector<LauncherOtherGame> launcherOtherGames() {
    // (the launcher asks for this list in every frame)
    TakePicked();
    if (s_IsStale) {
        Refresh();
    }
    std::vector<LauncherOtherGame> games;
    for (const auto& other : OTHERS) {
        const Info& info = *Find(other.id);
        if (info.id.empty()) {
            continue;
        }
        LauncherOtherGame game = {};
        game.id = other.id;
        game.name = other.name;
        game.state = portTr(info.linked ? "Linked" : info.missing ? "Not found" : "Not linked");
        game.linked = info.linked;
        game.lost = info.missing;
        game.file = info.acceptsFile;
        game.folder = info.acceptsFolder;
        static std::map<std::string, std::string> s_Kinds;  // (the launcher keeps the address for the frame)
        game.fileKinds = (s_Kinds[other.id] = GetKinds(info.fileFilter)).c_str();
        game.folderLabel = "A folder...";
        game.about = info.about.c_str();
        game.note = info.error;
        games.push_back(game);
    }
    return games;
}
void launcherOtherGamePick(const char* id, bool folder) {
    for (const auto& other : OTHERS) {
        if (strcmp(other.id, id) == 0) {
            Pick(other.id, folder);
        }
    }
}
void launcherOtherGameUnlink(const char* id) { Unlink(id); }

extern "C" {

// --- A folder that was linked and isn't there now (port/your_games.h) ---

int portLinkedFolderLost(int game) {
    // (not linked although its address is kept: a phone's folder that it may no longer read, or a file that was moved)
    const bool isLinked = game == PORT_TREE_SPM ? portSpmLinked() != 0 : game != PORT_TREE_SS || portSsLinked() != 0;
    const char* const source = isLinked ? "" : game == PORT_TREE_SPM ? portSpmSource() : portSsSource();
    if (source[0] == '\0') {
        return 0;
    }
    const int lost = portTreeLost(game);
    std::error_code error;
    return lost != 0 ? lost : std::filesystem::exists(std::filesystem::u8path(source), error) ? 0 : 2;
}
/** Says that a folder is gone, or that only a part of it was read. */
const char* portLinkedFolderPart(int game) {
    static char s_Text[PORT_TREE_GAMES][400];
    if (game != PORT_TREE_SPM && game != PORT_TREE_SS) {
        return nullptr;
    }
    const char* const title = portTr(game == PORT_TREE_SPM ? "Super Paper Mario" : "Sticker Star");
    int files = 0;
    if (const int lost = portLinkedFolderLost(game)) {
        snprintf(s_Text[game], sizeof(s_Text[game]), "%s: %s", title,
                 portTr(lost == 1 ? "The phone no longer lets the game read this folder. Pick it again." : "It was moved or deleted. Pick it again."));
        return s_Text[game];
    }
    if (portTreePart(game, &files) == 0 || !(game == PORT_TREE_SPM ? portSpmLinked() : portSsLinked())) {
        return nullptr;
    }
    snprintf(s_Text[game], sizeof(s_Text[game]), "%s: %s", title, portTrf("Only a part of the folder could be read (%d files).", files));
    return s_Text[game];
}

const char* portLinkedFolderFound(int game) {
    static std::string s_Found;
    int missed = 0, reason = 0;
    const char* const code = portTreeCode(game, &missed, &reason);
    s_Found = code == nullptr || code[0] == '\0' ? "" : portTrf("%d files found", portTreeFiles(game)) + (missed > 0 ? std::string(" (") + code + ")" : "");
    return s_Found.c_str();
}

// --- The remake (this game itself: the launcher has no line for it) ---

#if !__has_include("features/music.cpp")
void portRemakeLinkPick(void) {}
void portRemakeLinkTake(int) {}
const char* portRemakeLinkPickError(void) { return ""; }
const char* portRemakeLinkStatus(void) { return ""; }
#endif

// --- Add a game: known by what it is, and then linked ---

int portYourGamesIdentify(const char* path, PortGameFound* found) {
    *found = {};
    files::RomSource game;
    std::string ignored;
    const paper_cut::LauncherHost* const host = paper_cut::GetLauncherHost();
    if (host != nullptr && host->findGame(path, &game, &ignored)) {
        found->kind = PORT_GAME_TTYD;
        found->ttyd = portVersionSelf();
        return found->kind;
    }
    if (host != nullptr && host->findUpdate(path, &ignored)) {
        found->kind = PORT_GAME_REMAKE;  // (files of this game that are no copy to play: here that is its update)
        return found->kind;
    }
    // (dropped on the window, it is no mod: it is said what is needed in its place)
    found->damaged = files::IsGamePackage(path) || files::IsRomContainer(path) ? 1 : 0;
    const char* const id = GetLinkOf(path);
    if (id != nullptr) {
        // (Sticker Star has no kind of its own there; the launcher only asks whether it is a game to link)
        found->kind = strcmp(id, "pm64") == 0 ? PORT_GAME_PM64 : PORT_GAME_SPM;
        found->n64 = found->kind == PORT_GAME_PM64;
    }
    return found->kind;
}

const char* portYourGamesAdvice(const char* path, int own) {
    PortGameFound found;
    if (portYourGamesIdentify(path, &found) == own) {
        return nullptr;
    }
    // (the sentences for the kinds of files that this program knows, as in settings/features/your_games.cpp)
    return found.kind == PORT_GAME_SPM    ? "That's Super Paper Mario, which has its own link: pick it there."
           : found.kind == PORT_GAME_PM64 ? "That's Paper Mario 64, which has its own link: pick it there."
                                          : nullptr;
}

int portYourGamesAddFound(const char* path, const PortGameFound* found) {
    s_Said.clear();
    s_SaidState = 1;
    if (found->kind == PORT_GAME_PM64 || found->kind == PORT_GAME_SPM) {
        s_SaidState = 2;
        s_Said = portTr("Linking the game");
        Start(GetLinkOf(path), path, true);
    } else if (found->kind == PORT_GAME_TTYD) {
        TakeUpdateFor(path);
    } else if (found->kind == PORT_GAME_REMAKE) {
        AddUpdate(path);
    } else if (found->kind == PORT_GAME_NONE) {
        files::RomSource game;
        const paper_cut::LauncherHost* const host = paper_cut::GetLauncherHost();
        s_SaidState = 0;
        if (host != nullptr) {
            host->findGame(path, &game, &s_Said);
            s_Said = portTr(s_Said.c_str());
        }
    }
    return found->kind;
}

int portYourGamesAdd(const char* path) {
    PortGameFound found;
    portYourGamesIdentify(path, &found);
    return portYourGamesAddFound(path, &found);
}

const char* portYourGamesAddMessage(int* state) {
    if (state != nullptr) {
        *state = s_SaidState;
    }
    return s_Said.c_str();
}

void portYourGamesAddClear(void) { s_Said.clear(); }

// The launcher's second button, for a file: a cartridge or a disc of another game.
#if PORT_OWN_PICKER
// As in Paper Cut (src/aurora/disc_aurora.c): the system's dialog alone, waited for without drawing. When it can't open, the
// launcher reads why (portAuroraPickError) and opens its own file browser.
static char s_FilePath[4096];
static char s_FileError[512];
static SDL_AtomicInt s_IsAnswered;

static void SDLCALL OnFilePicked(void*, const char* const* files, int) {
    s_FilePath[0] = '\0';
    if (files != nullptr && files[0] != nullptr) {
        snprintf(s_FilePath, sizeof(s_FilePath), "%s", files[0]);
    } else if (files == nullptr) {
        snprintf(s_FileError, sizeof(s_FileError), "%s", SDL_GetError()[0] != '\0' ? SDL_GetError() : "no file dialog");
        portPickerSystemFailed();
    }
    SDL_SetAtomicInt(&s_IsAnswered, 1);
}

int portAuroraPickDisc(char* out, size_t size) {
    s_FilePath[0] = s_FileError[0] = '\0';
    if (portOffscreen()) {
        return 0;
    }
    SDL_SetAtomicInt(&s_IsAnswered, 0);
    portShowSystemOpenFileDialog(OnFilePicked, nullptr, aurora_get_window(), GAME_FILES, 2, nullptr, false);
    while (SDL_GetAtomicInt(&s_IsAnswered) == 0) {
        SDL_PumpEvents();  // (Linux's portal answers through them; the window's own wait for the next frame)
        SDL_Delay(10);
    }
    snprintf(out, size, "%s", s_FilePath);
    return s_FilePath[0] != '\0' ? 1 : 0;
}
const char* portAuroraPickError(void) { return s_FileError; }
#else
int portAuroraPickDisc(char* out, size_t size) {
    const paper_cut::LauncherHost* const host = paper_cut::GetLauncherHost();
    const std::string path = host != nullptr ? host->askForFile("*.bin;*.romfs;*.nup;*.z64;*.v64;*.n64;*.rvz;*.wia;*.3ds;*.cci;*.cia;*.ncch;*.iso;*.gcm") : "";
    snprintf(out, size, "%s", path.c_str());
    return path.empty() ? 0 : 1;
}
const char* portAuroraPickError(void) { return ""; }
#endif

// (Android's dialog returns with its answer here, too)
static std::string s_Picked;
int portAuroraPickDiscBegin(void) {
    char path[4096];
    s_Picked = portAuroraPickDisc(path, sizeof(path)) != 0 ? path : "";
    return s_Picked.empty() ? 0 : 1;
}
int portAuroraPickDiscPoll(char* out, size_t size) {
    snprintf(out, size, "%s", s_Picked.c_str());
    s_Picked.clear();
    return 1;
}

}  // extern "C"

// (the launcher's lines say it; the question over the stage is for the remake's folder, which this game doesn't link)
void portLinkedPartDraw(float) {}

/** --link-pm64=FILE and the like (host/src/main.cpp), for who starts the game from a list of games. */
void pce_LinkGame(const std::string& game, const std::string& path) {
    Job job;
    job.id = game;
    job.path = path;
    Link(&job);
    fprintf(stderr, "[link] %s: %s\n", game.c_str(), job.isDone ? "linked" : job.error.c_str());
}
