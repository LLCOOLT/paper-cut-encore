// Starting the program again for a setting of Paper Cut's (extern/paper_cut/include/port/restart.h). Its button is
// Paper Cut's own (settings/restart_button.cpp).
//
// The game's main loop never ends, so the process is ended here, once no save is being read or written.
#include <stdio.h>
#include <stdlib.h>

#include <chrono>
#include <filesystem>
#include <string>
#include <thread>
#include <vector>

#include "encore/features.h"
#include "framework/kit.h"
#include "framework/mode.h"
#include "framework/package.h"
#include "game_ui/game_ui.h"
#include "hud/hud.h"
#include "paper_cut/settings_tab.h"
#include "pce/files.h"
#include "port/flight.h"
#include "port/restart.h"
#include "port/settings.h"
#include "port/tr.h"
#include "quick_resume/quick_resume.h"
#include "shared/save_files.h"
#include "shared/shared.h"

#if defined(__APPLE__)
#include <TargetConditionals.h>
#endif
#if defined(__APPLE__) && TARGET_OS_IPHONE
#define CAN_RESTART 0  // an app there can't start itself; the launcher comes over the game (device_launcher_back.cpp)
#else
#define CAN_RESTART 1
#endif

#ifdef _WIN32
#include "shared/windows_headers.h"
#include <process.h>
#include <shellapi.h>
#else
#include <unistd.h>
#if defined(__APPLE__)
#include <crt_externs.h>
#include <mach-o/dyld.h>
#include <spawn.h>
#else
#include <fcntl.h>
#include <signal.h>
#include <sys/stat.h>
#endif
#endif

void pce_StartIsDone();  // failed_start.cpp
bool pce_KeepPlaceToLeave();
extern "C" int portSettingsIsOpen(void);
extern "C" void portSettingsToggle(void);
#if defined(__ANDROID__)
bool pce_StartAppAgain(const std::string& arguments);  // android.cpp
#endif

namespace {

namespace stdfs = std::filesystem;
using namespace pce;

bool s_IsAsked = false;
int s_Resume = 0;
int (*s_WhenIdle)() = nullptr;
std::string s_Failed;

/** What the program was started with, without its own name. */
std::vector<std::string> GetArguments() {
    std::vector<std::string> arguments;
#if defined(_WIN32)
    int count = 0;
    wchar_t** all = CommandLineToArgvW(GetCommandLineW(), &count);
    for (int i = 1; all != nullptr && i < count; i++) {
        arguments.push_back(stdfs::path(all[i]).u8string());
    }
    LocalFree(all);
#elif defined(__APPLE__)
    for (int i = 1; i < *_NSGetArgc(); i++) {
        arguments.emplace_back((*_NSGetArgv())[i]);
    }
#elif defined(__ANDROID__)
    // (the process has the app's name for its only one)
#else
    if (FILE* file = fopen("/proc/self/cmdline", "rb")) {
        std::string one;
        bool isFirst = true;
        for (int c = fgetc(file); c != EOF; c = fgetc(file)) {
            if (c != 0) {
                one += static_cast<char>(c);
                continue;
            }
            if (!isFirst) {
                arguments.push_back(one);
            }
            isFirst = false;
            one.clear();
        }
        fclose(file);
    }
#endif
    return arguments;
}

/** The arguments that bring the same game back, without the launcher. */
std::vector<std::string> GetNextArguments(bool toLauncher) {
    std::vector<std::string> next;
    bool hasGame = getenv("PCE_ROM") != nullptr;
    for (const std::string& argument : GetArguments()) {
        if (argument == "--launcher") {
            continue;
        }
        hasGame = hasGame || argument.compare(0, 6, "--game") == 0 || argument.compare(0, 5, "--rom") == 0;
        next.push_back(argument);
    }
    if (toLauncher) {
        next.push_back("--launcher");
    } else if (!hasGame) {
        // Started from the launcher: the copy played last, which is in the first line or, an image, in the second (host/src/known_games.h).
        const stdfs::path data = stdfs::u8path(files::GetSaveDirectory()).parent_path();
        for (const std::string& game : shared::ReadLines(data / "games.txt")) {
            if (!game.empty()) {
                next.push_back("--game=" + game);
                break;
            }
        }
    }
    return next;
}

/** Starts the program again and ends this one. It returns only when that failed, with the reason. */
std::string StartAgain(const std::vector<std::string>& arguments) {
    pce_StartIsDone();  // (this one didn't fail)
    portFlightQuit("restart");  // (now, as the new program reads it when it starts)
#if !CAN_RESTART
    (void)arguments;
    return "not on this system";
#elif defined(__ANDROID__)
    // Its activity starts a new process and ends this one (port/android, RelaunchActivity).
    std::string lines;
    for (const std::string& argument : arguments) {
        lines += argument + "\n";
    }
    fflush(nullptr);
    if (pce_StartAppAgain(lines)) {
        std::this_thread::sleep_for(std::chrono::seconds(10));
    }
    return "Android didn't start it";
#elif defined(_WIN32)
    std::vector<wchar_t> program(32768);
    if (GetModuleFileNameW(nullptr, program.data(), static_cast<DWORD>(program.size())) == 0) {
        return "this program's path is unknown";
    }
    // Quoted as CommandLineToArgvW takes it apart: backslashes count only before a quote.
    std::wstring line = L"\"" + std::wstring(program.data()) + L"\"";
    for (const std::string& argument : arguments) {
        line += L" \"";
        size_t slashes = 0;
        for (const wchar_t c : stdfs::u8path(argument).wstring()) {
            if (c == L'"') {
                line.append(slashes + 1, L'\\');
            }
            slashes = c == L'\\' ? slashes + 1 : 0;
            line += c;
        }
        line.append(slashes, L'\\');
        line += L'"';
    }
    STARTUPINFOW start = {};
    start.cb = sizeof(start);
    PROCESS_INFORMATION process = {};
    AllowSetForegroundWindow(ASFW_ANY);
    if (!CreateProcessW(program.data(), &line[0], nullptr, nullptr, FALSE, 0, nullptr, nullptr, &start, &process)) {
        return "error " + std::to_string(GetLastError());
    }
    CloseHandle(process.hThread);
    CloseHandle(process.hProcess);
    fflush(nullptr);
    _exit(0);
#else
    std::string program;
#if defined(__APPLE__)
    char path[4096];
    uint32_t size = sizeof(path);
    program = _NSGetExecutablePath(path, &size) == 0 ? path : "";
#else
    char path[4096];
    const ssize_t length = readlink("/proc/self/exe", path, sizeof(path) - 1);
    program = length > 0 ? std::string(path, static_cast<size_t>(length)) : "";
#endif
    if (program.empty()) {
        return "this program's path is unknown";
    }
    std::vector<std::string> all = {program};
    all.insert(all.end(), arguments.begin(), arguments.end());
    std::vector<char*> argv;
    for (std::string& one : all) {
        argv.push_back(&one[0]);
    }
    argv.push_back(nullptr);
    fflush(nullptr);
#if defined(__APPLE__)
    pid_t pid = 0;
    if (posix_spawn(&pid, program.c_str(), nullptr, nullptr, argv.data(), *_NSGetEnviron()) != 0) {
        return "it couldn't be started";
    }
    _exit(0);
#else
    // The new program takes the place of this one: an AppImage's files stay mounted, and a launcher that waits for the
    // game goes on waiting. Sockets and devices (the window, the graphics card) aren't handed on. Pipes and files are: an
    // AppImage's runtime watches a pipe to know when to take its files away.
    for (int file = 3; file < 4096; file++) {
        struct stat what;
        if (fstat(file, &what) == 0 && (S_ISSOCK(what.st_mode) || S_ISCHR(what.st_mode))) {
            fcntl(file, F_SETFD, fcntl(file, F_GETFD) | FD_CLOEXEC);
        }
    }
    // (what this thread doesn't hear would stay unheard in the new program: being asked to end)
    sigset_t none;
    sigemptyset(&none);
    pthread_sigmask(SIG_SETMASK, &none, nullptr);
    execv(program.c_str(), argv.data());
    return "it couldn't be started";
#endif
#endif
}

/** Quick resume, when it is on, goes on from here once the player has chosen the file on the title screen. */
void KeepPlace() {
    if (quick_resume::IsOn()) {
        quick_resume::KeepNow();
    }
}

/** Kept for the button, and shown: some restarts are asked for where there is no button. */
void Fail(const std::string& text) {
    s_Failed = text;
    shared::ShowNotice(features::ToWide(text));
}

void Update() {
    if (!s_IsAsked || shared::IsSaving()) {
        return;
    }
    if (s_Resume != 0 && s_Resume != PORT_RESTART_KEEP && !pce_KeepPlaceToLeave()) {
        return;
    }
    s_IsAsked = false;
    int (*const whenIdle)() = s_WhenIdle;
    s_WhenIdle = nullptr;
    if (whenIdle != nullptr && whenIdle() == 0) {
        Fail(portTr("Not restarted: the save couldn't be changed."));
        return;
    }
    if (s_Resume == 0) {
        // The saves were changed from outside: the place kept before that must not come back over them.
        for (int slot = 0; slot < 4; slot++) {
            const std::string name = "resume_" + std::to_string(slot);
            std::error_code error;
            stdfs::remove(shared::GetSaveFolder() / (name + ".mark"), error);
            stdfs::remove(shared::GetSaveFolder() / (name + ".json"), error);
        }
    }
    portSettingsSave();
    const std::string why = StartAgain(GetNextArguments(false));
    fprintf(stderr, "[restart] the program couldn't start again: %s\n", why.c_str());
    Fail(portTrf(whenIdle != nullptr
                     ? "The save is changed, but the game couldn't start again (%s). Quit and open the game again."
                     : "The game couldn't start again (%s). Quit and open it again yourself.",
                 why.c_str()));
}

features::EachFrame s_Frame(Update);

}  // namespace

/**
 * Keeps the place where Mario stands before the program ends; false: not yet, ask again in the next frame. The menus that it was
 * asked in are closed first, as a place counts only while Mario is free: without that he would come back up to 20 seconds earlier.
 */
bool pce_KeepPlaceToLeave() {
    const int FRAMES_MAX = 150;  // a scene may hold him for longer: then the place kept last counts
    static int s_Waited = 0;
    if (quick_resume::IsOn() && shared::IsInGame() && !features::IsModeOn() && !hud::IsInBattle() && !quick_resume::IsPlaceGood()) {
        if (s_Waited == 0) {
            game_ui::CloseAllLists();
            pce_ClosePaperCutSettings();
            if (portSettingsIsOpen()) {
                portSettingsToggle();
            }
        }
        if (++s_Waited < FRAMES_MAX) {
            return false;
        }
    }
    s_Waited = 0;
    KeepPlace();
    return true;
}

extern "C" {

int portRestartSupported(void) { return CAN_RESTART; }

void portRestartRequestWith(int resume, int (*whenIdle)(void)) {
    if (!CAN_RESTART) {
        return;
    }
    s_IsAsked = true;
    s_Resume = resume;
    s_WhenIdle = whenIdle;
    s_Failed.clear();
}

void portRestartRequest(int resume) { portRestartRequestWith(resume, nullptr); }

int portRestartWaiting(void) { return s_IsAsked ? 1 : 0; }

const char* portRestartFailed(void) { return s_Failed.c_str(); }

int portRestartToLauncher(void) {
    if (!CAN_RESTART || shared::IsSaving()) {
        return 0;
    }
    s_IsAsked = false;
    s_WhenIdle = nullptr;
    KeepPlace();
    portSettingsSave();
    const std::string why = StartAgain(GetNextArguments(true));  // (returns only when it couldn't)
    fprintf(stderr, "[restart] the launcher couldn't start: %s\n", why.c_str());
    return 0;
}

/** Now and not after the frame, as there is none any more (device_lost.cpp). Returns only when it couldn't. */
void portRestartAfterLoss(int toLauncher, int) {
    if (CAN_RESTART) {
        portSettingsSave();
        const std::string why = StartAgain(GetNextArguments(toLauncher != 0));
        fprintf(stderr, "[restart] the program couldn't start again: %s\n", why.c_str());
    }
}

// A new version is put in place before this program has noted that it starts (failed_start.cpp), so there is no note to take back.
void portModsStartedOk(void) {}

void portEndForStarted(struct SDL_Process*) {
    portFlightQuit("another program goes on");
    fflush(nullptr);
    _exit(0);  // no destructors: the game's threads are still there
}

}  // extern "C"
