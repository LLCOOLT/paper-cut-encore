#include "launch.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <algorithm>
#include <atomic>
#include <filesystem>
#include <vector>

#include "encore/version.h"
#include "pce/launcher.h"

#if defined(_WIN32)
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <shellapi.h>
#else
#include <dlfcn.h>
#include <unistd.h>
#if defined(__APPLE__)
#include <mach-o/dyld.h>
#include <TargetConditionals.h>
#endif
#if defined(PCE_USE_SDL3)
#include <SDL3/SDL_filesystem.h>
#include <SDL3/SDL_messagebox.h>
#include <SDL3/SDL_system.h>
#include <SDL3/SDL_vulkan.h>
#endif
#endif

namespace pce {
namespace host {
namespace {

namespace stdfs = std::filesystem;

#if defined(_WIN32)
std::string Narrow(const wchar_t* text) {
    std::string narrow(WideCharToMultiByte(CP_UTF8, 0, text, -1, nullptr, 0, nullptr, nullptr), '\0');
    WideCharToMultiByte(CP_UTF8, 0, text, -1, &narrow[0], static_cast<int>(narrow.size()), nullptr, nullptr);
    narrow.resize(strlen(narrow.c_str()));
    return narrow;
}

/** main's own arguments and getenv lose the letters that the system's old code page doesn't have. */
std::vector<std::string> GetArguments(int, char**) {
    std::vector<std::string> arguments;
    int count = 0;
    if (wchar_t** wide = CommandLineToArgvW(GetCommandLineW(), &count)) {
        for (int i = 1; i < count; i++) {
            arguments.push_back(Narrow(wide[i]));
        }
        LocalFree(wide);
    }
    return arguments;
}

std::string GetVariable(const wchar_t* name) {
    const wchar_t* value = _wgetenv(name);
    return value != nullptr ? Narrow(value) : "";
}
#define PCE_VARIABLE(name) GetVariable(L##name)

stdfs::path GetProgramFolder() {
    std::vector<wchar_t> path(32768);
    GetModuleFileNameW(nullptr, path.data(), static_cast<DWORD>(path.size()));
    return stdfs::path(path.data()).parent_path();
}

/** "data" beside the program; in the player's own folder when nothing can be written there, as below Program Files. */
stdfs::path GetDefaultDataFolder() {
    const stdfs::path beside = GetProgramFolder() / "data";
    std::error_code error;
    stdfs::create_directories(beside, error);
    const stdfs::path probe = beside / (L"write-test-" + std::to_wstring(GetCurrentProcessId()));
    const HANDLE file = CreateFileW(probe.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS,
                                    FILE_ATTRIBUTE_TEMPORARY | FILE_FLAG_DELETE_ON_CLOSE, nullptr);
    if (file != INVALID_HANDLE_VALUE) {
        CloseHandle(file);
        return beside;
    }
    const wchar_t* own = _wgetenv(L"LOCALAPPDATA");
    return own != nullptr && own[0] != 0 ? stdfs::path(own) / L"Paper Cut Encore" : beside;
}
#else
std::vector<std::string> GetArguments(int argc, char** argv) {
    std::vector<std::string> arguments;
    for (int i = 1; i < argc; i++) {
#if defined(__APPLE__) && !(defined(TARGET_OS_IPHONE) && TARGET_OS_IPHONE)
        // Finder passes a legacy -psn_* process serial number when launching .app bundles.
        if (strncmp(argv[i], "-psn_", 5) == 0) {
            continue;
        }
#endif
        arguments.emplace_back(argv[i]);
    }
    return arguments;
}

#define PCE_VARIABLE(name) (getenv(name) != nullptr ? std::string(getenv(name)) : std::string())

stdfs::path GetProgramFolder() {
#if defined(__APPLE__)
    uint32_t size = 0;
    _NSGetExecutablePath(nullptr, &size);
    std::string buf(size, '\0');
    if (_NSGetExecutablePath(&buf[0], &size) == 0) {
        std::error_code error;
        return stdfs::weakly_canonical(buf.c_str(), error).parent_path();
    }
    return stdfs::current_path();
#else
    std::error_code error;
    return stdfs::read_symlink("/proc/self/exe", error).parent_path();
#endif
}

#if defined(PCE_USE_SDL3) && !defined(__ANDROID__) && !(defined(TARGET_OS_IPHONE) && TARGET_OS_IPHONE)
/** "data" beside the program when a file portable.txt is there, as on a USB stick; on Windows it is there always. Otherwise empty. */
stdfs::path GetPortableFolder() {
    stdfs::path folder = GetProgramFolder();
    if (const char* image = getenv("APPIMAGE")) {
        folder = stdfs::path(image).parent_path();  // (the program itself lies in the image, which can't be written)
    }
    for (stdfs::path part = folder; part.has_relative_path(); part = part.parent_path()) {
        if (part.extension() == ".app") {
            folder = part.parent_path();
        }
    }
    std::error_code error;
    return stdfs::exists(folder / "portable.txt", error) ? folder / "data" : stdfs::path();
}
#endif

stdfs::path GetDefaultDataFolder() {
#if defined(__ANDROID__) && defined(PCE_USE_SDL3)
    if (const char* internal = SDL_GetAndroidInternalStoragePath()) {
        return stdfs::path(internal);
    }
#elif defined(__APPLE__) && defined(TARGET_OS_IPHONE) && TARGET_OS_IPHONE
    if (const char* home = getenv("HOME")) {
        return stdfs::path(home) / "Documents";
    }
#elif defined(PCE_USE_SDL3)
    const stdfs::path portable = GetPortableFolder();
    if (!portable.empty()) {
        return portable;
    }
    if (char* pref = SDL_GetPrefPath("PaperCut", "PaperCutEncore")) {
        stdfs::path path(pref);
        SDL_free(pref);
        return path;
    }
#endif
    return GetProgramFolder() / "data";
}
#endif

#if !defined(_WIN32)
bool g_HasArguments = false;
#endif

bool IsFolder(const stdfs::path& path) {
    std::error_code error;
    return stdfs::is_directory(path, error);
}

/** The size of a file; -1 when there is none. */
long long GetSize(const stdfs::path& path) {
    std::error_code error;
    const auto size = stdfs::file_size(path, error);
    return error ? -1 : static_cast<long long>(size);
}

std::string MakeAbsolute(const std::string& path) {
    std::error_code error;
    const stdfs::path absolute = stdfs::absolute(stdfs::u8path(path), error);
    return path.empty() || error ? path : absolute.u8string();
}

bool HasGameFolders(const stdfs::path& path) {
    return IsFolder(path / "sound") && IsFolder(path / "ui") && IsFolder(path / "character") && IsFolder(path / "map");
}

// A text that the update to 1.0.1 changed tells the versions apart by its size.
const char VERSION_FILE[] = "msg/US_English_Final/muj.msbt";
const long long VERSION_FILE_SIZE_100 = 128480, VERSION_FILE_SIZE_101 = 128496;

/** Whether the files are a whole copy of version 1.0.0 or 1.0.1. They are only looked at, not read. */
bool CheckGame(const stdfs::path& game, std::string* reason) {
    const long long size = GetSize(game / VERSION_FILE);
    if (size != VERSION_FILE_SIZE_100 && size != VERSION_FILE_SIZE_101) {
        *reason = "This version of the game isn't supported. Paper Cut Encore needs version 1.0.0 or 1.0.1.";
    } else if (!IsFolder(game / "shaders") || !IsFolder(game / "effect")) {
        *reason = "Some of the game's files are missing in that folder. Extract the whole game again, together with its update.";
    } else {
        return true;
    }
    return false;
}

const char PACKAGE_REASON[] = "That is a game package. Paper Cut Encore can't open packages: extract the game's files (its RomFS) from your "
                              "own copy into a folder first, and choose that folder.";

/** Whether a file is one of the console's packages, by its name. They are encrypted: nothing here opens one. */
bool IsPackage(const stdfs::path& file) {
    std::string ending = file.extension().u8string();
    std::transform(ending.begin(), ending.end(), ending.begin(), [](unsigned char c) { return c < 128 ? static_cast<char>(tolower(c)) : static_cast<char>(c); });
    for (const char* package : {".nsp", ".xci", ".nca", ".nsz", ".xcz"}) {
        if (ending == package) {
            return true;
        }
    }
    return false;
}

}  // namespace

bool FindGame(const std::string& folder, std::string* game, std::string* reason) {
    const stdfs::path top = stdfs::u8path(folder);
    std::error_code error;
    if (!IsFolder(top)) {
        *reason = IsPackage(top) && stdfs::exists(top, error) ? PACKAGE_REASON
                  : stdfs::exists(top, error)
                      ? "That is a file. Choose the folder you extracted from your own copy of the game (its RomFS)."
                      : "The folder with your game isn't there any more. Choose it again.";
        return false;
    }
    std::vector<stdfs::path> places = {top, top / "romfs"};
    std::vector<stdfs::path> children;
    for (stdfs::directory_iterator at(top, error), end; !error && at != end; at.increment(error)) {
        children.push_back(at->path());
    }
    std::sort(children.begin(), children.end());
    for (const stdfs::path& child : children) {
        places.push_back(child);
        places.push_back(child / "romfs");
    }
    // The folder may hold several copies: the first that works is taken, and otherwise the first one's fault is told.
    std::string fault;
    for (const stdfs::path& place : places) {
        if (HasGameFolders(place)) {
            if (CheckGame(place, reason)) {
                *game = place.u8string();
                return true;
            }
            if (fault.empty()) {
                fault = *reason;
            }
        } else if (fault.empty() &&
                   (GetSize(place / VERSION_FILE) == VERSION_FILE_SIZE_101 || GetSize(place / VERSION_FILE) == VERSION_FILE_SIZE_100)) {
            fault = "That folder holds only the update. Extract the whole game together with its update.";
        }
    }
    if (fault.empty() && std::any_of(children.begin(), children.end(), IsPackage)) {
        fault = PACKAGE_REASON;  // (the folder that the dump was put in)
    }
    *reason = !fault.empty() ? fault
                             : "The game isn't in that folder. Choose the folder you extracted from your own copy of the game: "
                               "sound, ui, character and map are right inside it.";
    return false;
}

bool ReadLaunch(int argc, char** argv, Launch* launch, int* exitCode) {
#if defined(_WIN32)
    // The program of a package opens no console window. Started from one, --help and --prepare still answer there.
    if (GetConsoleWindow() == nullptr && GetStdHandle(STD_OUTPUT_HANDLE) == nullptr && AttachConsole(ATTACH_PARENT_PROCESS)) {
        freopen("CONOUT$", "w", stdout);
        freopen("CONOUT$", "w", stderr);
    }
#endif
    std::string chosen;
    launch->game = PCE_VARIABLE("PCE_ROM");
    launch->shaders = PCE_VARIABLE("PCE_SHADERS");
    launch->log = PCE_VARIABLE("PCE_LOG");
    launch->dump = PCE_VARIABLE("PCE_DUMP");
    launch->data = PCE_VARIABLE("RECOMPLAUNCHER_DATA");
    std::string save = PCE_VARIABLE("PCE_SAVE");
    launch->isFullScreen = PCE_VARIABLE("RECOMPLAUNCHER_MODE") == "bigpicture";
    const std::vector<std::string> arguments = GetArguments(argc, argv);
#if !defined(_WIN32)
    g_HasArguments = !arguments.empty();
#endif
    for (size_t i = 0; i < arguments.size(); i++) {
        std::string name = arguments[i], value;
        const size_t equals = name.find('=');
        const bool hasValue = name.compare(0, 2, "--") == 0 && equals != std::string::npos;
        if (hasValue) {
            value = name.substr(equals + 1);
            name.resize(equals);
        }
        if (name == "--prepare") {
            launch->isPreparing = true;
            continue;
        }
        if (name == "--launcher") {
            launch->isChoosing = true;
            continue;
        }
        if (name.compare(0, 9, "papercut:") == 0) {
            // A friend's link to an online room. The game asks once it runs (features/paper_cut/device_start.cpp).
#ifdef _WIN32
            _putenv_s("PCE_INVITE", arguments[i].c_str());
#else
            setenv("PCE_INVITE", arguments[i].c_str(), 1);
#endif
            continue;
        }
        if (name == "--version") {
            printf("%s\n", PCE_VERSION);
            *exitCode = 0;
            return false;
        }
        if (hasValue && (name == "--link-pm64" || name == "--link-spm" || name == "--link-ss")) {
            // The player's own copies of the other games, as from the launcher's Link buttons: pce_LinkGames takes them.
            launch->links.push_back({name.substr(7), value});
            continue;
        }
        if (name.compare(0, 1, "-") != 0 && chosen.empty() && launch->game.empty()) {
            // A folder or file dropped on the program.
            std::error_code error;
            if (stdfs::exists(stdfs::u8path(MakeAbsolute(name)), error)) {
                chosen = name;
                continue;
            }
        }
        std::string* target = name == "--game" ? &chosen : name == "--data" ? &launch->data : name == "--rom" ? &launch->game
                                                                          : name == "--save"  ? &save : nullptr;
        if (target == nullptr) {
            fprintf(stderr, "Unknown argument: %s\n", arguments[i].c_str());
            continue;
        }
        if (!hasValue && i + 1 < arguments.size()) {
            value = arguments[++i];
        }
        *target = value;
    }
    if (launch->isPreparing) {
        printf("progress 0 Checking your game files\n");
        fflush(stdout);
    }
    if (!chosen.empty() || launch->isPreparing) {
#if !defined(_WIN32)
        if (!chosen.empty() && !IsFolder(stdfs::u8path(MakeAbsolute(chosen)))) {
            const stdfs::path dataCandidate = GetDefaultDataFolder() / stdfs::u8path(chosen);
            if (IsFolder(dataCandidate)) {
                chosen = dataCandidate.u8string();
            }
        }
#endif
        std::string reason = "No folder was given. Choose the folder you extracted from your own copy of the game (its RomFS).";
        if (chosen.empty() || !FindGame(MakeAbsolute(chosen), &launch->game, &reason)) {
            if (launch->isPreparing) {
                printf("wrong-input game %s\n", reason.c_str());
                fflush(stdout);
            }
            TellProblem(reason);
            *exitCode = EXIT_CODE_GAME;
            return false;
        }
        if (launch->data.empty()) {
            launch->data = GetDefaultDataFolder().u8string();
        }
    }
    launch->isChoosing = !launch->isPreparing && (launch->isChoosing || (launch->game.empty() && IsStartedByHand()));
    if (launch->isChoosing && launch->data.empty()) {
        launch->data = GetDefaultDataFolder().u8string();
    }
    if (launch->game.empty() && !launch->isChoosing) {
        TellProblem("Start Paper Cut Encore with the folder you extracted from your own copy of the game:\n\n"
                    "--game=FOLDER");
        *exitCode = EXIT_CODE_GAME;
        return false;
    }
    if (!launch->data.empty()) {
        launch->data = MakeAbsolute(launch->data);
        const stdfs::path data = stdfs::u8path(launch->data);
        const auto setDefault = [&data](std::string* path, const char* name) {
            if (path->empty()) {
                *path = (data / name).u8string();
            }
        };
        setDefault(&save, "save");
        setDefault(&launch->shaders, "shaders");
        setDefault(&launch->log, "logs/log.txt");
        setDefault(&launch->dump, "logs/crash.dmp");
        std::error_code error;
        stdfs::create_directories(data / "logs", error);
        if (!IsFolder(data / "logs")) {
            TellProblem("Paper Cut Encore can't write to its data folder:\n\n" + launch->data);
            *exitCode = EXIT_CODE_DATA;
            return false;
        }
    }
    if (!save.empty()) {
        launch->save = save;
    }
    for (std::string* path : {&launch->game, &launch->save, &launch->shaders, &launch->log, &launch->dump}) {
        *path = MakeAbsolute(*path);
    }
    // The packages of features are looked for where the program was started. A launcher may start it anywhere.
    std::error_code error;
    if (PCE_VARIABLE("PCE_FEATURES").empty() && !IsFolder("features")) {
        const stdfs::path exeDir = GetProgramFolder();
        std::vector<stdfs::path> candidates;
        if (!exeDir.empty()) {
            candidates.push_back(exeDir);
#if defined(__APPLE__) && !(defined(TARGET_OS_IPHONE) && TARGET_OS_IPHONE)
            candidates.push_back(exeDir / ".." / "Resources");
#endif
        }
#if !defined(_WIN32)
        candidates.push_back(GetDefaultDataFolder());
#endif
        for (const stdfs::path& candidate : candidates) {
            if (!candidate.empty() && IsFolder(candidate / "features")) {
                error.clear();
                stdfs::current_path(candidate, error);
                if (!error) {
                    break;
                }
            }
        }
    }
    return true;
}

bool IsStartedByHand() {
#if defined(_WIN32)
    // A console of its own, with nobody else in it. The launcher gives that up, so it is only looked at once.
    static const bool s_IsByHand = [] {
        DWORD processes[2];
        const DWORD count = GetConsoleProcessList(processes, 2);
        // The program of a package has none (tools/release.py), nor anything else that its words could go to.
        const bool isAlone = count == 1 || (count == 0 && GetStdHandle(STD_OUTPUT_HANDLE) == nullptr);
        return !IsStartedByLauncher() && isAlone;
    }();
    return s_IsByHand;
#elif defined(__ANDROID__) || (defined(__APPLE__) && defined(TARGET_OS_IPHONE) && TARGET_OS_IPHONE)
    return !IsStartedByLauncher() && getenv("PCE_HEADLESS") == nullptr && getenv("PCE_FAST") == nullptr;
#elif defined(PCE_USE_SDL3)
    // Without a word of what to do, as from the desktop or the menu: the launcher has the pages for that.
    return !IsStartedByLauncher() && getenv("PCE_HEADLESS") == nullptr && getenv("PCE_FAST") == nullptr && !g_HasArguments;
#else
    return false;
#endif
}

void TellProblem(const std::string& text) {
    fprintf(stderr, "%s\n", text.c_str());
#if defined(_WIN32)
    // Only for a player who started it by hand, from the desktop: the launcher shows its own text, and in a console or a
    // test the line above is enough.
    if (IsStartedByHand()) {
        std::wstring wide(MultiByteToWideChar(CP_UTF8, 0, text.c_str(), -1, nullptr, 0), L'\0');
        MultiByteToWideChar(CP_UTF8, 0, text.c_str(), -1, &wide[0], static_cast<int>(wide.size()));
        MessageBoxW(nullptr, wide.c_str(), L"Paper Cut Encore", MB_OK | MB_ICONWARNING);
    }
#elif defined(PCE_USE_SDL3)
    if (!IsStartedByLauncher() && (getenv("PCE_HEADLESS") == nullptr && getenv("PCE_FAST") == nullptr)) {
        SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_WARNING, "Paper Cut Encore", text.c_str(), nullptr);
    }
#endif
}

static std::string s_OpenLog;
const std::string& GetOpenLog() { return s_OpenLog; }

void OpenLog(const std::string& path) {
    s_OpenLog = path;
    const stdfs::path file = stdfs::u8path(path);
    std::error_code error;
    stdfs::rename(file, file.parent_path() / stdfs::u8path("previous-" + file.filename().u8string()), error);
#if defined(_WIN32)
    _wfreopen(file.c_str(), L"w", stderr);
    if (IsStartedByLauncher()) {
        FreeConsole();  // the empty console window that Windows gives a program started from one without
    }
#else
    freopen(file.c_str(), "w", stderr);
#endif
}

bool HasVulkan() {
#if defined(_WIN32)
    return LoadLibraryW(L"vulkan-1.dll") != nullptr;
#else
    // Statically linked MoltenVK exposes vkGetInstanceProcAddr directly before SDL video init.
    if (dlsym(RTLD_DEFAULT, "vkGetInstanceProcAddr") != nullptr) {
        return true;
    }
#if defined(PCE_USE_SDL3)
    if (SDL_Vulkan_LoadLibrary(nullptr)) {
        return true;
    }
#endif
    const char* const names[] = {"libvulkan.so.1", "libvulkan.so", "libvulkan.1.dylib", "libMoltenVK.dylib"};
    for (const char* name : names) {
        if (void* library = dlopen(name, RTLD_NOW | RTLD_LOCAL)) {
            const bool found = dlsym(library, "vkGetInstanceProcAddr") != nullptr;
            if (found) {
                return true;
            }
        }
    }
    return false;
#endif
}

}  // namespace host

bool IsStartedByLauncher() {
    const char* value = getenv("RECOMPLAUNCHER");
    return value != nullptr && strcmp(value, "1") == 0;
}

static std::atomic<bool> s_BackToLauncher{false};
void RequestBackToLauncher() { s_BackToLauncher.store(true, std::memory_order_release); }
bool TakeBackToLauncherRequest() { return s_BackToLauncher.exchange(false, std::memory_order_acq_rel); }

}  // namespace pce
