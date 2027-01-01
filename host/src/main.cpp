// The program's entry point: finds the player's files, then hands over to the game.
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <chrono>
#include <string>
#include <thread>

#include "crash.h"
#include "graphics_problem.h"
#include "input.h"
#include "known_games.h"
#include "launch.h"
#include "launcher.h"
#include "launcher_here.h"
#include "linux_start.h"
#include "net_guard.h"
#include "pce/files.h"
#include "pce/launcher.h"
#include "pce/audio.h"
#include "pce/music.h"
#include "pce/gfx.h"
#include "pce/input.h"
#include "pce/system.h"
#include "prepare.h"
#include "window.h"

#include <fstream>
#include <sstream>
#if defined(_WIN32)
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#elif defined(__APPLE__)
#include <TargetConditionals.h>
#if !(defined(TARGET_OS_IPHONE) && TARGET_OS_IPHONE)
#include <crt_externs.h>
#include <spawn.h>
#include <unistd.h>
#endif
#elif !defined(__ANDROID__)
#include <spawn.h>
#include <unistd.h>
extern char** environ;
#endif

bool pce_HasStartFailed(const std::string& save);  // features/paper_cut/failed_start.cpp
/** features/paper_cut/launcher_links.cpp: links the player's copy of another game, "pm64", "spm" or "ss". */
void pce_LinkGame(const std::string& game, const std::string& path);
void pce_StartBegins();
void pce_TellStartStage(int stage, bool isQuiet);  // features/paper_cut/slow_start.cpp
void pce_EndStart();
extern "C" int portCrashReportPending(void);  // features/paper_cut/platform.cpp
extern "C" int portSettingsPeek(const char* userPath, const char* key, int def);  // features/paper_cut/settings_store.cpp
void pce_TakeOlderFolder();  // features/switch_saves/older_folder.cpp

static bool ShouldSkipLauncher(const pce::host::Launch& launch) {
    if (launch.data.empty() || launch.save.empty()) return false;
    if (pce_HasStartFailed(launch.save)) return false;  // it offers help
    if (std::remove((launch.save + "/to_launcher.txt").c_str()) == 0) return false;  // asked for in the game (restart.cpp)
    pce::files::SetSaveDirectory(launch.save);          // (the report is looked for beside the saves)
    if (portCrashReportPending() != 0) return false;    // it shows the report first
    std::ifstream file(launch.save + "/settings.txt");
    bool skip = false;
    for (std::string line; std::getline(file, line);) {
        const size_t eq = line.find('=');
        if (eq == std::string::npos) continue;
        std::string key, val;
        if ((std::stringstream(line.substr(0, eq)) >> key) && key == "launcher_prefs.skip" &&
            (std::stringstream(line.substr(eq + 1)) >> val)) {
            skip = (val == "on");
            break;
        }
    }
    if (!skip) return false;
    return !pce::host::GetLastGame(launch.data).empty() && pce::host::IsPrepared(launch.data);
}

static void RelaunchToLauncher(const char* argv0) {
#if defined(_WIN32)
    wchar_t exe[32768] = {};
    if (GetModuleFileNameW(nullptr, exe, 32768) > 0) {
        std::wstring cmd = L"\"";
        cmd += exe;
        cmd += L"\" --launcher";
        STARTUPINFOW si = {sizeof(si)};
        PROCESS_INFORMATION pi = {};
        if (CreateProcessW(exe, &cmd[0], nullptr, nullptr, FALSE, 0, nullptr, nullptr, &si, &pi)) {
            CloseHandle(pi.hThread);
            CloseHandle(pi.hProcess);
        }
    }
#elif !defined(__ANDROID__) && !(defined(__APPLE__) && defined(TARGET_OS_IPHONE) && TARGET_OS_IPHONE)
    if (argv0 != nullptr && argv0[0] != '\0') {
        pid_t pid = 0;
        char* const args[] = {const_cast<char*>(argv0), const_cast<char*>("--launcher"), nullptr};
#if defined(__APPLE__)
        posix_spawnp(&pid, argv0, nullptr, nullptr, args, *_NSGetEnviron());
#else
        posix_spawnp(&pid, argv0, nullptr, nullptr, args, environ);
#endif
    }
#else
    (void)argv0;
#endif
}

#if !defined(_WIN32) && defined(PCE_USE_SDL3)
#include <SDL3/SDL_init.h>
#if defined(__ANDROID__) || (defined(__APPLE__) && defined(TARGET_OS_IPHONE) && TARGET_OS_IPHONE)
#include <SDL3/SDL_main.h>
#endif
#if defined(__APPLE__) && defined(TARGET_OS_IPHONE) && TARGET_OS_IPHONE
extern "C" void pce_ios_flush_runloop();
#endif
#endif

void StartGame();
void MainLoop();
void pce_ChooseLanguage(const std::string& game);  // features/paper_cut/comfort_language.cpp
extern "C" void portUpdateApplyStaged(int argc, char** argv);  // extern/paper_cut/settings/features/update_install.cpp

/** For testing without looking: a screenshot every two seconds, or every PCE_SCREENSHOT_MS, into the folder PCE_SCREENSHOTS names. */
static void SaveScreenshots(std::string folder) {
    const char* text = getenv("PCE_SCREENSHOT_MS");
    const int interval = text != nullptr && atoi(text) > 0 ? atoi(text) : 2000;
    const int step = interval == 2000 ? 2 : 1;  // the names are seconds, or numbers with another interval
    for (int i = 0;; i++) {
        std::this_thread::sleep_for(std::chrono::milliseconds(interval));
        char name[32];
        snprintf(name, sizeof(name), "/%04d.png", (i + 1) * step);
        pce::gfx::SaveScreenshot(folder + name);
        const pce::gfx::Statistics s = pce::gfx::GetStatistics();
        fprintf(stderr, "[gfx] %d s: %llu pictures, %u draws, %u dispatches, %llu skipped, %llu errors\n", (i + 1) * step,
                static_cast<unsigned long long>(s.frames), s.draws, s.dispatches,
                static_cast<unsigned long long>(s.skippedDraws), static_cast<unsigned long long>(s.validationErrors));
    }
}

/** Translates the shaders if that has not been done. Returns 0 or what the program ends with; the reason has been told. */
static int PrepareShaders(const pce::host::Launch& launch) {
    std::string reason;
    const int code = pce::host::Prepare({launch.game, launch.update}, launch.data, &reason);
    if (code == pce::host::EXIT_CODE_GAME && launch.isPreparing) {
        printf("wrong-input game %s\n", reason.c_str());
        fflush(stdout);
    }
    if (code != 0) {
        pce::host::TellProblem(reason);
    }
    return code;
}

int main(int argc, char** argv) {
#if defined(__APPLE__)
    if (getenv("MVK_CONFIG_LOG_LEVEL") == nullptr) {
        setenv("MVK_CONFIG_LOG_LEVEL", "1", 0);
    }
#endif
    portUpdateApplyStaged(argc, argv);  // (a new version that waits: it is put in place and started, and this one ends)
    pce::host::Launch launch;
    int exitCode = 0;
    if (!pce::host::ReadLaunch(argc, argv, &launch, &exitCode)) {
        return exitCode;
    }
    if (!launch.save.empty()) {
        pce_LinuxStartBegin(launch.save);
    }
    bool forceLauncher = false;
    for (int i = 1; i < argc; i++) {
        if (strcmp(argv[i], "--launcher") == 0) {
            forceLauncher = true;
            launch.isChoosing = true;
        }
    }
    if (launch.isPreparing) {
        return PrepareShaders(launch);
    }
#if defined(__ANDROID__) || (defined(__APPLE__) && defined(TARGET_OS_IPHONE) && TARGET_OS_IPHONE)
    if (launch.isChoosing && !launch.data.empty()) {
        // Nobody sees an app's messages there. The game's own log starts with the game. (Android: LastStart.java reads it)
        pce::host::OpenLog(launch.data + "/logs/launcher.txt");
        setvbuf(stderr, nullptr, _IONBF, 0);
        fprintf(stderr, "The launcher starts\n");
    }
#endif
    bool isSkipping = launch.isChoosing && !forceLauncher && ShouldSkipLauncher(launch);
    if (isSkipping) {
        // The copy played last. If it is gone by now, the launcher comes and says so.
        pce::files::RomSource last;
        std::string reason;
        isSkipping = pce::host::FindGame(pce::host::GetLastGame(launch.data), launch.data, &last, &reason);
        if (isSkipping) {
            launch.game = last.game;
            launch.update = last.update;
        } else {
            fprintf(stderr, "The launcher isn't skipped: %s\n", reason.c_str());
        }
    }
    if (launch.isChoosing && !isSkipping && !pce::host::RunLauncher(&launch)) {
        fprintf(stderr, "The launcher was left without a game\n");
        return 0;
    }
#if defined(__APPLE__) && defined(TARGET_OS_IPHONE) && TARGET_OS_IPHONE
    pce_ios_flush_runloop();
#endif
    if (!launch.data.empty() && !pce::host::IsPrepared(launch.data) && launch.shaders == launch.data + "/shaders") {
        fprintf(stderr, "The first start: the game's shaders are translated for your graphics card. It takes a few minutes.\n");
        if (const int code = PrepareShaders(launch)) {
            return code;
        }
    }
    if (!launch.log.empty()) {
        pce::host::OpenLog(launch.log);
    }
    setvbuf(stderr, nullptr, _IONBF, 0);
    if (pce::host::IsKeptHere()) {
        fprintf(stderr, "[net] a test run: only this computer can be reached\n");
    }
    if (!launch.dump.empty()) {
        pce::host::SetDumpPath(launch.dump);
    }
    enum { SETTINGS, GRAPHICS, CONTROLLERS, WINDOW, GAMES };  // the start's stages
    static bool s_IsTest = false;
    s_IsTest = pce::host::IsKeptHere() || getenv("PCE_HEADLESS") != nullptr || getenv("PCE_FAST") != nullptr;
    pce::host::KeepLaunch(launch);
    pce::files::SetRomDirectory(launch.game, launch.update);
    pce::files::SetSaveDirectory(launch.save);
    pce_TellStartStage(SETTINGS, s_IsTest);
    pce_TakeOlderFolder();
    pce_ChooseLanguage(launch.game);
    pce_StartBegins();
    pce_LinuxStartSay("game: " + launch.game + (launch.update.empty() ? "" : ", update: " + launch.update));
    for (const auto& link : launch.links) {
        pce_LinkGame(link.first, link.second);
    }
    pce_TellStartStage(GRAPHICS, s_IsTest);
    pce::gfx::Options options;
    options.validation = getenv("PCE_VALIDATION") != nullptr;
    if (!launch.data.empty()) {
        options.pipelineCacheFile = launch.data + "/pipeline.cache";
    }
    // For tests. PCE_FAST: no window and no waiting for real time. PCE_HEADLESS: nothing is drawn either.
    const bool isHeadless = getenv("PCE_HEADLESS") != nullptr;
    const bool isFast = isHeadless || getenv("PCE_FAST") != nullptr;
    options.draws = !isHeadless;
    options.onNoCard = pce::host::StopWithoutGraphics;
    options.pacesFrames = !isFast || getenv("TTYD_PRESENT_TIMES") != nullptr;  // (a test that measures the pacing)
    if (isFast) {
        pce::UseStepClock();
    }
    pce::gfx::SetOptions(options);
    if (!launch.shaders.empty() && !pce::gfx::UseShaderFolder(launch.shaders)) {
        pce::host::TellProblem("There are no translated shaders in " + launch.shaders);
        return pce::host::EXIT_CODE_SHADERS;
    }
    if (!isHeadless && !pce::host::HasVulkan()) {
        pce::host::StopWithoutGraphics({});
    }
    pce_TellStartStage(WINDOW, s_IsTest);
    if (launch.isFullScreen) {
        pce::host::StartFullScreen();
    }
    pce::host::StartOnScreen(portSettingsPeek(nullptr, "window_display", 0));
    pce::host::KeepWindowPlace(launch.save + "/window.txt");
#if !defined(_WIN32) && defined(PCE_USE_SDL3)
    SDL_Init(SDL_INIT_VIDEO | SDL_INIT_GAMEPAD | SDL_INIT_AUDIO);
    pce::host::KeepWindowPlace(launch.save + "/window.txt");
    if (!isFast) {
        pce::input::SetTextEntryCallback([](const pce::input::TextRequest& request, std::string* text) {
            return pce::host::AskText(request.header, request.maxLength, text);
        });
        pce::input::SetTextConfirmCallback(pce::host::Confirm);
    }
    if (const char* folder = getenv("PCE_SCREENSHOTS")) {
        std::thread(SaveScreenshots, std::string(folder)).detach();
    }
    static bool s_IsFast = false;
    s_IsFast = isFast;
    pce::host::RunWindowHostLoop("Paper Cut Encore", 1280, 720, isFast, [] {
        pce_TellStartStage(CONTROLLERS, s_IsTest);
        pce::host::StartInput();
        pce_TellStartStage(GAMES, s_IsTest);
        fprintf(stderr, "Starting the game\n");
        pce_LinuxStartSay(std::string("the window is open, by ") + (SDL_GetCurrentVideoDriver() != nullptr ? SDL_GetCurrentVideoDriver() : "?"));
        if (!s_IsFast) {
            pce::audio::SetOutput(pce::audio::OpenDeviceOutput());
        }
        pce::audio::SetMusicOpener(pce::audio::OpenHostMusicFile);
        StartGame();
        pce_EndStart();
        fprintf(stderr, "Entering the main loop\n");
        MainLoop();
    });
    if (pce::TakeBackToLauncherRequest()) {
        RelaunchToLauncher(argc > 0 ? argv[0] : nullptr);
    }
    return 0;
#else
    if (!isFast && !pce::gfx::OpenWindow("Paper Cut Encore", 1280, 720)) {
        fprintf(stderr, "No window; going on without one\n");
    }
    if (!isFast) {
        pce::input::SetTextEntryCallback([](const pce::input::TextRequest& request, std::string* text) {
            return pce::host::AskText(request.header, request.maxLength, text);
        });
        pce::input::SetTextConfirmCallback(pce::host::Confirm);
    }
    if (const char* folder = getenv("PCE_SCREENSHOTS")) {
        std::thread(SaveScreenshots, std::string(folder)).detach();
    }
    pce_TellStartStage(CONTROLLERS, s_IsTest);
    pce::host::StartInput();
    pce_TellStartStage(GAMES, s_IsTest);
    fprintf(stderr, "Starting the game\n");
    if (!isFast) {
        pce::audio::SetOutput(pce::audio::OpenDeviceOutput());
    }
    pce::audio::SetMusicOpener(pce::audio::OpenHostMusicFile);
    StartGame();
    pce_EndStart();
    fprintf(stderr, "Entering the main loop\n");
    MainLoop();
    if (pce::TakeBackToLauncherRequest()) {
        RelaunchToLauncher(argc > 0 ? argv[0] : nullptr);
    }
#endif
}
