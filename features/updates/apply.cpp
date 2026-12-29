// Puts a downloaded version in place, the first thing at a start, and starts it.
#include <stdio.h>

#include "updates.h"

#if defined(__APPLE__)
#include <TargetConditionals.h>
#endif

#if defined(_WIN32)
#include "../shared/windows_headers.h"

#include <string>
#include <vector>

/**
 * Called by main (host/src/main.cpp) before anything else. True: another version is in place and runs now, so this
 * program ends.
 */
bool pce_ApplyUpdate() {
    namespace update = pcc::update;
    std::string version;
    const update::Install install = pce::updates::GetInstall();
    if (update::ApplyStaged(install, &version) != update::APPLIED_DONE) {
        return false;
    }
    std::vector<wchar_t> program(MultiByteToWideChar(CP_UTF8, 0, install.program.c_str(), -1, nullptr, 0));
    MultiByteToWideChar(CP_UTF8, 0, install.program.c_str(), -1, program.data(), static_cast<int>(program.size()));
    // With the same arguments, among them where the player's game is.
    std::wstring line = GetCommandLineW();
    STARTUPINFOW start = {};
    start.cb = sizeof(start);
    PROCESS_INFORMATION process = {};
    if (!CreateProcessW(program.data(), &line[0], nullptr, nullptr, FALSE, 0, nullptr, nullptr, &start, &process)) {
        // The running program still is the old one, and its other files are the new ones: better to end and say so.
        fprintf(stderr, "[updates] version %s is in place, but it didn't start. Start the game again.\n", version.c_str());
        return true;
    }
    CloseHandle(process.hThread);
    CloseHandle(process.hProcess);
    return true;
}
#elif !defined(__ANDROID__) && !(defined(__APPLE__) && defined(TARGET_OS_IPHONE) && TARGET_OS_IPHONE)
#include <spawn.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <unistd.h>

#include <string>
#include <vector>

#if defined(__APPLE__)
#include <crt_externs.h>
#else
extern char** environ;
#endif

namespace {

std::vector<std::string> GetProcessArgs() {
    std::vector<std::string> args;
#if defined(__APPLE__)
    int* argc = _NSGetArgc();
    char*** argv = _NSGetArgv();
    if (argc != nullptr && argv != nullptr && *argv != nullptr) {
        for (int i = 0; i < *argc; i++) {
            if ((*argv)[i] != nullptr) {
                args.emplace_back((*argv)[i]);
            }
        }
    }
#elif defined(__linux__)
    FILE* file = fopen("/proc/self/cmdline", "rb");
    if (file != nullptr) {
        std::string data;
        char chunk[4096];
        size_t got = 0;
        while ((got = fread(chunk, 1, sizeof(chunk), file)) > 0) {
            data.append(chunk, got);
        }
        fclose(file);
        size_t start = 0;
        while (start < data.size()) {
            const size_t end = data.find('\0', start);
            const size_t stop = end == std::string::npos ? data.size() : end;
            args.push_back(data.substr(start, stop - start));
            if (end == std::string::npos) {
                break;
            }
            start = end + 1;
        }
    }
#endif
    return args;
}

}  // namespace

/**
 * Called by main (host/src/main.cpp) before anything else. True: another version is in place and runs now, so this
 * program ends.
 */
bool pce_ApplyUpdate() {
    namespace update = pcc::update;
    std::string version;
    const update::Install install = pce::updates::GetInstall();
    if (update::ApplyStaged(install, &version) != update::APPLIED_DONE) {
        return false;
    }
    chmod(install.program.c_str(), 0755);
    std::vector<std::string> args = GetProcessArgs();
    if (args.empty()) {
        args.push_back(install.program);
    } else {
        args[0] = install.program;
    }
    std::vector<char*> argv;
    argv.reserve(args.size() + 1);
    for (std::string& arg : args) {
        argv.push_back(&arg[0]);
    }
    argv.push_back(nullptr);
#if defined(__APPLE__)
    char** env = *_NSGetEnviron();
#else
    char** env = environ;
#endif
    pid_t pid = 0;
    if (posix_spawn(&pid, install.program.c_str(), nullptr, nullptr, argv.data(), env) != 0) {
        // The running program still is the old one, and its other files are the new ones: better to end and say so.
        fprintf(stderr, "[updates] version %s is in place, but it didn't start. Start the game again.\n", version.c_str());
        return true;
    }
    return true;
}
#else
bool pce_ApplyUpdate() { return false; }
#endif
