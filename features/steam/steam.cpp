// Adds the program to the Steam library of everybody who has signed in to Steam on this computer. Steam reads its list
// when it starts and writes it when it ends, so nothing is done while it runs.
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>
#include <vector>

#include "../backups/backups.h"
#include "../framework/kit.h"
#include "../shared/shared.h"
#include "shortcuts.h"

#if defined(__APPLE__)
#include <TargetConditionals.h>
#endif

#if defined(_WIN32) || (!defined(__ANDROID__) && !(defined(__APPLE__) && defined(TARGET_OS_IPHONE) && TARGET_OS_IPHONE))
#define PCE_STEAM_SUPPORTED 1
#else
#define PCE_STEAM_SUPPORTED 0
#endif

#if defined(_WIN32)
#include "../shared/windows_headers.h"

#include <shellapi.h>
#include <tlhelp32.h>
#elif PCE_STEAM_SUPPORTED
#include <errno.h>
#include <limits.h>
#include <signal.h>
#include <unistd.h>
#if defined(__APPLE__)
#include <crt_externs.h>
#include <mach-o/dyld.h>
#include <string.h>
#if __has_include(<libproc.h>)
#include <libproc.h>
#define PCE_STEAM_HAS_LIBPROC 1
#endif
#endif
#endif

namespace pce {
namespace steam {
namespace {

#if PCE_STEAM_SUPPORTED
namespace stdfs = std::filesystem;

#if defined(_WIN32)
bool IsSteamRunning() {
    const HANDLE list = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
    PROCESSENTRY32W process = {};
    process.dwSize = sizeof(process);
    bool isRunning = false;
    for (BOOL more = Process32FirstW(list, &process); more && !isRunning; more = Process32NextW(list, &process)) {
        isRunning = _wcsicmp(process.szExeFile, L"steam.exe") == 0;
    }
    CloseHandle(list);
    return isRunning;
}

bool HasSteamOverride() { return _wgetenv(L"PCE_STEAM") != nullptr; }

/** PCE_STEAM names another folder, for tests: Steam may run then. */
stdfs::path GetSteamFolder() {
    if (const wchar_t* folder = _wgetenv(L"PCE_STEAM")) {
        return folder;
    }
    HKEY key;
    wchar_t path[1024] = L"";
    DWORD size = sizeof(path) - sizeof(wchar_t);
    if (RegOpenKeyExW(HKEY_CURRENT_USER, L"Software\\Valve\\Steam", 0, KEY_READ, &key) == ERROR_SUCCESS) {
        RegQueryValueExW(key, L"SteamPath", nullptr, nullptr, reinterpret_cast<BYTE*>(path), &size);
        RegCloseKey(key);
    }
    return path;
}

/** This program as it was started now: with the same arguments, among them where the player's game is. */
Game GetGame() {
    std::vector<wchar_t> program(32768);
    GetModuleFileNameW(nullptr, program.data(), static_cast<DWORD>(program.size()));
    Game game;
    game.name = "Paper Cut Encore";
    game.program = stdfs::path(program.data()).u8string();
    std::error_code error;
    game.folder = stdfs::current_path(error).u8string();
    int count = 0;
    wchar_t** arguments = CommandLineToArgvW(GetCommandLineW(), &count);
    for (int i = 1; arguments != nullptr && i < count; i++) {
        const std::string argument = stdfs::path(arguments[i]).u8string();
        game.arguments += (i > 1 ? " " : "") + (argument.find(' ') != std::string::npos ? "\"" + argument + "\"" : argument);
    }
    LocalFree(arguments);
    return game;
}
#else
bool IsSteamRunning(const stdfs::path& steam) {
    std::ifstream stream(steam / "steam.pid");
    std::string text;
    if (!std::getline(stream, text)) {
        return false;
    }
    char* end = nullptr;
    errno = 0;
    const long parsed = strtol(text.c_str(), &end, 10);
    if (errno != 0 || end == text.c_str() || parsed <= 0 || parsed > INT_MAX) {
        return false;
    }
    while (*end == ' ' || *end == '\t' || *end == '\r' || *end == '\n') {
        end++;
    }
    if (*end != '\0') {
        return false;
    }
    const pid_t pid = static_cast<pid_t>(parsed);
    if (kill(pid, 0) != 0 && errno != EPERM) {
        return false;
    }
#if defined(__APPLE__)
#if defined(PCE_STEAM_HAS_LIBPROC)
    char name[PROC_PIDPATHINFO_MAXSIZE] = {};
    if (proc_name(pid, name, sizeof(name)) <= 0) {
        return false;
    }
    std::string lower(name);
    std::transform(lower.begin(), lower.end(), lower.begin(),
                   [](unsigned char c) { return static_cast<char>(c >= 'A' && c <= 'Z' ? c + 32 : c); });
    return lower.compare(0, 5, "steam") == 0;
#else
    return true;
#endif
#else
    std::ifstream comm("/proc/" + std::to_string(pid) + "/comm");
    std::string name;
    if (!std::getline(comm, name)) {
        return false;
    }
    return name.compare(0, 5, "steam") == 0;
#endif
}

bool HasSteamOverride() { return getenv("PCE_STEAM") != nullptr; }

/** PCE_STEAM names another folder, for tests: Steam may run then. */
stdfs::path GetSteamFolder() {
    if (const char* folder = getenv("PCE_STEAM")) {
        return stdfs::u8path(folder);
    }
    const char* home = getenv("HOME");
    if (home == nullptr || home[0] == '\0') {
        return {};
    }
    const stdfs::path base = stdfs::u8path(home);
#if defined(__APPLE__)
    const std::vector<stdfs::path> candidates = {base / "Library/Application Support/Steam"};
#else
    const std::vector<stdfs::path> candidates = {
        base / ".steam/steam",
        base / ".local/share/Steam",
        base / ".var/app/com.valvesoftware.Steam/.local/share/Steam",
    };
#endif
    for (const stdfs::path& candidate : candidates) {
        std::error_code ignored;
        if (stdfs::is_directory(candidate / "userdata", ignored)) {
            return candidate;
        }
    }
    return {};
}

/** This program as it was started now: with the same arguments, among them where the player's game is. */
Game GetGame() {
    Game game;
    game.name = "Paper Cut Encore";
    std::error_code error;
    game.folder = stdfs::current_path(error).u8string();
    const auto appendArg = [&game](const std::string& argument) {
        game.arguments += (game.arguments.empty() ? "" : " ") +
                          (argument.find(' ') != std::string::npos ? "\"" + argument + "\"" : argument);
    };
#if defined(__APPLE__)
    uint32_t size = 0;
    _NSGetExecutablePath(nullptr, &size);
    if (size > 0) {
        std::string program(size, '\0');
        if (_NSGetExecutablePath(&program[0], &size) == 0) {
            program.resize(strlen(program.c_str()));
            std::error_code canonError;
            const stdfs::path resolved = stdfs::weakly_canonical(stdfs::u8path(program), canonError);
            game.program = canonError ? program : resolved.u8string();
        }
    }
    const int argc = *_NSGetArgc();
    char** const argv = *_NSGetArgv();
    for (int i = 1; argv != nullptr && i < argc; i++) {
        if (argv[i] == nullptr || argv[i][0] == '\0') {
            continue;
        }
        const std::string argument = argv[i];
        // Finder passes a legacy -psn_* process serial number when launching .app bundles.
        if (argument.compare(0, 5, "-psn_") == 0) {
            continue;
        }
        appendArg(argument);
    }
#else
    std::vector<char> program(4096);
    for (;;) {
        const ssize_t length = readlink("/proc/self/exe", program.data(), program.size());
        if (length < 0) {
            break;
        }
        if (static_cast<size_t>(length) < program.size()) {
            game.program.assign(program.data(), static_cast<size_t>(length));
            break;
        }
        if (program.size() >= 65536) {
            break;
        }
        program.resize(program.size() * 2);
    }
    std::ifstream cmdline("/proc/self/cmdline", std::ios::binary);
    const std::string raw((std::istreambuf_iterator<char>(cmdline)), std::istreambuf_iterator<char>());
    size_t index = 0;
    for (size_t at = 0; at < raw.size();) {
        size_t end = raw.find('\0', at);
        if (end == std::string::npos) {
            end = raw.size();
        }
        if (index > 0 && end > at) {
            appendArg(raw.substr(at, end - at));
        }
        index++;
        at = end + 1;
    }
#endif
    return game;
}
#endif

std::vector<uint8_t> ReadBytes(const stdfs::path& file, bool* isGood) {
    std::ifstream stream(file, std::ios::binary);
    std::vector<uint8_t> bytes((std::istreambuf_iterator<char>(stream)), std::istreambuf_iterator<char>());
    std::error_code error;
    *isGood = stream.is_open() || !stdfs::exists(file, error);
    return bytes;
}

/** The label of what there is to say. */
const char* AddTo(const stdfs::path& config, const Game& game) {
    const stdfs::path file = config / "shortcuts.vdf";
    bool isGood = false;
    std::vector<uint8_t> bytes = ReadBytes(file, &isGood);
    if (!isGood || !AddGame(&bytes, game)) {
        return "STEAM_UNREADABLE";
    }
    std::error_code error;
    if (stdfs::exists(file, error)) {
        stdfs::copy_file(file, config / stdfs::u8path("shortcuts.vdf.papercut " + backups::GetTimeName() + ".bak"), stdfs::copy_options::overwrite_existing, error);
    }
    if (error) {
        return "STEAM_FAILED";
    }
    stdfs::create_directories(config, error);
    const stdfs::path next = config / "shortcuts.vdf.papercut.new";
    {
        std::ofstream stream(next, std::ios::binary | std::ios::trunc);
        stream.write(reinterpret_cast<const char*>(bytes.data()), static_cast<std::streamsize>(bytes.size()));
        stream.flush();
        if (!stream) {
            return "STEAM_FAILED";
        }
    }
    stdfs::rename(next, file, error);
    return error ? "STEAM_FAILED" : "STEAM_ADDED";
}

const char* Add() {
    const bool isOverride = HasSteamOverride();
#if defined(_WIN32)
    if (!isOverride && IsSteamRunning()) {
        return "STEAM_RUNNING";
    }
#endif
    const stdfs::path steam = GetSteamFolder();
    const char* answer = "STEAM_NONE";
    if (steam.empty()) {
        return answer;
    }
#if !defined(_WIN32)
    if (!isOverride && IsSteamRunning(steam)) {
        return "STEAM_RUNNING";
    }
#endif
    const Game game = GetGame();
    if (game.program.empty()) {
        return "STEAM_FAILED";
    }
    std::error_code error;
    // Each account has a folder with its number; "0" is nobody's.
    for (stdfs::directory_iterator it(steam / "userdata", error); !error && it != stdfs::directory_iterator(); it.increment(error)) {
        const std::string account = it->path().filename().u8string();
        if (account != "0" && std::all_of(account.begin(), account.end(), [](char c) { return c >= '0' && c <= '9'; })) {
            answer = AddTo(it->path() / "config", game);
            fprintf(stderr, "[steam] account %s: %s\n", account.c_str(), answer);
            if (std::string(answer) != "STEAM_ADDED") {
                break;
            }
        }
    }
    return answer;
}
#else
const char* Add() { return "STEAM_NOT_HERE"; }
#endif

features::OnButton s_Add("steam.add", [] { shared::OpenMessage(shared::GetText(Add())); });

}  // namespace
}  // namespace steam
}  // namespace pce
