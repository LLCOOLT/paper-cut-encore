#include "prepare.h"
#include "whole_copy.h"

// First: it does not go together with the console headers' names for processor instructions.
#if defined(_WIN32)
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#else
#include <errno.h>
#include <signal.h>
#include <sys/wait.h>
#include <unistd.h>
#if defined(__APPLE__)
#include <mach-o/dyld.h>
#include <TargetConditionals.h>
#endif
#endif
#if defined(__ANDROID__) || (defined(__APPLE__) && defined(TARGET_OS_IPHONE) && TARGET_OS_IPHONE)
#include <dlfcn.h>
#endif

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <algorithm>
#include <atomic>
#include <filesystem>
#include <functional>
#include <map>
#include <mutex>
#include <vector>

#include "launch.h"
#include "pce/gfx.h"
#include "zstd/zstd.h"

#if defined(__APPLE__)
extern "C" void portIosExcludeFromBackup(const char* path);  // port/ios/paper_cut/ios_app.m, on a phone only
#endif

namespace pce {
namespace host {
namespace {

namespace stdfs = std::filesystem;

// Raise the number when a change to tools/shaders changes the modules: every player's are made again then.
const char STAMP[] = "shaders 1\n";
const uint64_t SPACE_NEEDED = 1000ull << 20;

FILE* Open(const stdfs::path& path, bool writes) {
#if defined(_WIN32)
    return _wfopen(path.c_str(), writes ? L"wb" : L"rb");
#else
    return fopen(path.c_str(), writes ? "wb" : "rb");
#endif
}

bool Read(const stdfs::path& path, gfx::Bytes* bytes) {
    std::error_code error;
    const auto size = stdfs::file_size(path, error);
    FILE* file = error ? nullptr : Open(path, false);
    if (file == nullptr) {
        return false;
    }
    bytes->resize(size);
    const bool isRead = fread(bytes->data(), 1, bytes->size(), file) == bytes->size();
    fclose(file);
    return isRead;
}

bool Write(const stdfs::path& path, const void* data, size_t size) {
    FILE* file = Open(path, true);
    if (file == nullptr) {
        return false;
    }
    const bool isWritten = fwrite(data, 1, size, file) == size;
    return fclose(file) == 0 && isWritten;
}

std::function<void(double, const std::string&)> s_Listener;
std::atomic<bool> s_Cancelled{false};
std::mutex s_JobMutex;  // for the tool that runs now
#if defined(_WIN32)
HANDLE s_Job = nullptr;
#elif defined(__APPLE__) && defined(TARGET_OS_IPHONE) && TARGET_OS_IPHONE
void (*s_StopTool)(int) = nullptr;
#else
pid_t s_Tool = 0;
#endif

void TellProgress(double progress, const char* text) {
    printf("progress %.3f %s\n", progress, text);
    fflush(stdout);
    if (s_Listener) {
        s_Listener(progress, text);
    }
}

struct Archive {
    std::string path;  // among the game's files
    std::string name;  // without ".zst", as the shader tool prints it
    uint64_t size = 0;
};

/** The files that hold shaders: the shader archives and the effects. */
std::vector<Archive> FindArchives(files::RomFiles& game) {
    std::vector<Archive> archives;
    const std::pair<const char*, const char*> places[] = {{"shaders", ".bfsha.zst"}, {"effect/particle", ".ptcl.zst"}};
    for (const auto& place : places) {
        const std::string ending = place.second;
        std::vector<files::RomEntry> entries;
        game.List(place.first, &entries);
        for (const files::RomEntry& entry : entries) {
            const std::string& name = entry.name;
            if (!entry.isFolder && name.size() > ending.size() && name.compare(name.size() - ending.size(), ending.size(), ending) == 0) {
                Archive archive;
                archive.path = std::string(place.first) + "/" + name;
                archive.name = name.substr(0, name.size() - 4);
                archives.push_back(archive);
            }
        }
    }
    return archives;
}

/** Runs the shader tool and calls `onLine` with each line it prints. Returns its exit code; -1: it could not be started. */
int RunTool(const std::vector<std::string>& arguments, const std::function<void(const std::string&)>& onLine) {
#if defined(_WIN32)
    const wchar_t* chosen = _wgetenv(L"PCE_SHADER_TOOL");
    std::vector<wchar_t> own(32768);
    GetModuleFileNameW(nullptr, own.data(), static_cast<DWORD>(own.size()));
    const stdfs::path program = chosen != nullptr ? stdfs::path(chosen) : stdfs::path(own.data()).parent_path() / "shader-tool.exe";
    std::wstring line = L"\"" + program.wstring() + L"\"";
    for (const std::string& argument : arguments) {
        // Folders of the player's: no quotation mark can be in them, and none ends with a backslash.
        line += L" \"" + stdfs::u8path(argument).wstring() + L"\"";
    }
    SECURITY_ATTRIBUTES inherited = {sizeof(inherited), nullptr, TRUE};
    HANDLE reading, writing;
    if (!CreatePipe(&reading, &writing, &inherited, 0)) {
        return -1;
    }
    SetHandleInformation(reading, HANDLE_FLAG_INHERIT, 0);
    STARTUPINFOW startup = {sizeof(startup)};
    startup.dwFlags = STARTF_USESTDHANDLES;
    startup.hStdOutput = writing;
    startup.hStdError = GetStdHandle(STD_ERROR_HANDLE);
    PROCESS_INFORMATION process = {};
    // The tool ends with this program, whoever ends it.
    HANDLE job = CreateJobObjectW(nullptr, nullptr);
    JOBOBJECT_EXTENDED_LIMIT_INFORMATION limits = {};
    limits.BasicLimitInformation.LimitFlags = JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE;
    SetInformationJobObject(job, JobObjectExtendedLimitInformation, &limits, sizeof(limits));
    const bool isStarted = CreateProcessW(program.c_str(), &line[0], nullptr, nullptr, TRUE, CREATE_NO_WINDOW | CREATE_SUSPENDED,
                                          nullptr, nullptr, &startup, &process);
    CloseHandle(writing);
    DWORD code = static_cast<DWORD>(-1);
    if (isStarted) {
        AssignProcessToJobObject(job, process.hProcess);
        {
            std::lock_guard<std::mutex> lock(s_JobMutex);
            s_Job = job;
            if (s_Cancelled.load()) {
                TerminateJobObject(job, 1);
            }
        }
        ResumeThread(process.hThread);
        std::string text;
        char buffer[4096];
        for (DWORD size; ReadFile(reading, buffer, sizeof(buffer), &size, nullptr) && size != 0;) {
            text.append(buffer, size);
            for (size_t end; (end = text.find('\n')) != std::string::npos; text.erase(0, end + 1)) {
                onLine(text.substr(0, end));
            }
        }
        WaitForSingleObject(process.hProcess, INFINITE);
        GetExitCodeProcess(process.hProcess, &code);
        {
            std::lock_guard<std::mutex> lock(s_JobMutex);
            s_Job = nullptr;
        }
        CloseHandle(process.hThread);
        CloseHandle(process.hProcess);
    } else {
        fprintf(stderr, "Can't start %s: error %lu\n", program.u8string().c_str(), GetLastError());
    }
    CloseHandle(reading);
    CloseHandle(job);
    return static_cast<int>(code);
#else
#if defined(__APPLE__) && defined(TARGET_OS_IPHONE) && TARGET_OS_IPHONE
    // An app there can't start a program: the tool is a library in the app's own Frameworks folder (tools/shaders/link.sh).
    typedef int (*Tool)(int, const char* const*, void (*)(const char*, void*), void*);
    uint32_t length = 0;
    _NSGetExecutablePath(nullptr, &length);
    std::string own(length, '\0');
    _NSGetExecutablePath(&own[0], &length);
    const stdfs::path file = stdfs::path(own.c_str()).parent_path() / "Frameworks/ShaderTool.framework/ShaderTool";
    void* library = dlopen(file.c_str(), RTLD_NOW | RTLD_LOCAL);
    const auto run = library != nullptr ? reinterpret_cast<Tool>(dlsym(library, "pce_shader_tool")) : nullptr;
    const auto stop = library != nullptr ? reinterpret_cast<void (*)(int)>(dlsym(library, "pce_shader_tool_stop")) : nullptr;
    if (run == nullptr || stop == nullptr) {
        fprintf(stderr, "Can't load the shader tool: %s\n", dlerror());
        return -1;
    }
    std::vector<const char*> texts;
    for (const std::string& argument : arguments) {
        texts.push_back(argument.c_str());
    }
    {
        std::lock_guard<std::mutex> lock(s_JobMutex);
        stop(s_Cancelled.load() ? 1 : 0);
        s_StopTool = stop;
    }
    const int code = run(static_cast<int>(texts.size()), texts.data(), [](const char* line, void* user) {
        (*static_cast<const std::function<void(const std::string&)>*>(user))(line);
    }, const_cast<std::function<void(const std::string&)>*>(&onLine));
    std::lock_guard<std::mutex> lock(s_JobMutex);
    s_StopTool = nullptr;
    return code;
#else
    const char* chosen = getenv("PCE_SHADER_TOOL");
    stdfs::path exeDir;
#if defined(__ANDROID__)
    // Of an app's files the system starts only those that came with it as libraries, so the program has a library's name.
    Dl_info info = {};
    if (dladdr(reinterpret_cast<void*>(&RunTool), &info) != 0 && info.dli_fname != nullptr) {
        exeDir = stdfs::path(info.dli_fname).parent_path();
    }
    const char* const name = "libshader-tool.so";
#else
    const char* const name = "shader-tool";
#if defined(__APPLE__)
    uint32_t size = 0;
    _NSGetExecutablePath(nullptr, &size);
    std::string buf(size, '\0');
    if (_NSGetExecutablePath(&buf[0], &size) == 0) {
        std::error_code ec;
        exeDir = stdfs::weakly_canonical(buf.c_str(), ec).parent_path();
    }
#else
    std::error_code ec;
    exeDir = stdfs::read_symlink("/proc/self/exe", ec).parent_path();
#endif
#endif
    const stdfs::path program = chosen != nullptr ? stdfs::path(chosen) : exeDir / name;
    int pipeFd[2];
    if (pipe(pipeFd) != 0) {
        return -1;
    }
    pid_t pid = fork();
    if (pid < 0) {
        close(pipeFd[0]);
        close(pipeFd[1]);
        return -1;
    }
    if (pid == 0) {
        close(pipeFd[0]);
        dup2(pipeFd[1], STDOUT_FILENO);
        dup2(pipeFd[1], STDERR_FILENO);
        close(pipeFd[1]);
        std::string progStr = program.string();
        std::vector<char*> argv;
        argv.push_back(const_cast<char*>(progStr.c_str()));
        for (const std::string& arg : arguments) {
            argv.push_back(const_cast<char*>(arg.c_str()));
        }
        argv.push_back(nullptr);
        execv(progStr.c_str(), argv.data());
        _exit(127);
    }
    close(pipeFd[1]);
    {
        std::lock_guard<std::mutex> lock(s_JobMutex);
        s_Tool = pid;
        if (s_Cancelled.load()) {
            kill(pid, SIGKILL);
        }
    }
    std::string pending;
    char buffer[4096];
    for (;;) {
        const ssize_t got = read(pipeFd[0], buffer, sizeof(buffer));
        if (got <= 0) {
            break;
        }
        pending.append(buffer, static_cast<size_t>(got));
        size_t newline;
        while ((newline = pending.find('\n')) != std::string::npos) {
            std::string row = pending.substr(0, newline);
            if (!row.empty() && row.back() == '\r') {
                row.pop_back();
            }
            onLine(row);
            pending.erase(0, newline + 1);
        }
    }
    if (!pending.empty()) {
        onLine(pending);
    }
    close(pipeFd[0]);
    {
        std::lock_guard<std::mutex> lock(s_JobMutex);
        s_Tool = 0;  // (before its number can be given to another program)
    }
    int status = 0;
    while (waitpid(pid, &status, 0) < 0 && errno == EINTR) {
    }
    if (WIFEXITED(status)) {
        return WEXITSTATUS(status);
    }
    return -1;
#endif
#endif
}

}  // namespace

void SetProgressListener(std::function<void(double, const std::string&)> listener) { s_Listener = std::move(listener); }

void CancelPrepare() {
    s_Cancelled = true;
    std::lock_guard<std::mutex> lock(s_JobMutex);
#if defined(_WIN32)
    if (s_Job != nullptr) {
        TerminateJobObject(s_Job, 1);
    }
#elif defined(__APPLE__) && defined(TARGET_OS_IPHONE) && TARGET_OS_IPHONE
    if (s_StopTool != nullptr) {
        s_StopTool(1);
    }
#else
    if (s_Tool > 0) {
        kill(s_Tool, SIGKILL);
    }
#endif
}

bool IsPrepared(const std::string& data) {
    gfx::Bytes stamp;
    // (the big file may be gone, thrown away by a cleaner of phones or by hand: then they are made again)
    std::error_code error;
    const stdfs::path folder = stdfs::u8path(data) / "shaders";
    const auto size = stdfs::file_size(folder / "modules.bin", error);
    return !error && size > 0 && stdfs::exists(folder / "index.tsv", error) && Read(folder / "prepared.txt", &stamp) && stamp.size() == strlen(STAMP) &&
           memcmp(stamp.data(), STAMP, stamp.size()) == 0;
}

int Prepare(const files::RomSource& source, const std::string& data, std::string* reason) {
    s_Cancelled = false;
    if (IsPrepared(data)) {
        TellProgress(1.0, "Already built");
        return 0;
    }
    const std::string noRoom = "Paper Cut Encore needs 1 GB of free space in its data folder, and has to be able to write there.";
    const stdfs::path done = stdfs::u8path(data) / "shaders", work = stdfs::u8path(data) / "shaders.new", raw = work / "raw";
    std::error_code error;
    stdfs::remove_all(done, error);
    stdfs::remove_all(work, error);
    stdfs::create_directories(raw, error);
    const stdfs::space_info space = stdfs::space(raw, error);
    if (error || space.available < SPACE_NEEDED) {
        stdfs::remove_all(work, error);
        *reason = noRoom;
        return EXIT_CODE_DATA;
    }

    const std::shared_ptr<files::RomFiles> game = files::RomFiles::Open(source);
    if (game == nullptr) {
        stdfs::remove_all(work, error);
        *reason = "The folder with your game isn't there any more. Choose it again.";
        return EXIT_CODE_GAME;
    }
    const std::string cut = FindCutFile(*game, [](double part) { TellProgress(0.04 * part, "Looking whether the game's files are whole"); }, s_Cancelled);
    if (!cut.empty()) {
        stdfs::remove_all(work, error);
        *reason = "One of the game's files is damaged: " + cut + ". Extract the game again.";
        return EXIT_CODE_GAME;
    }
    std::vector<Archive> archives = FindArchives(*game);
    std::map<std::string, uint64_t> sizes;
    uint64_t total = 0;
    for (size_t i = 0; i < archives.size(); i++) {
        if (s_Cancelled.load()) {
            stdfs::remove_all(work, error);
            *reason = "Cancelled.";
            return EXIT_CODE_SHADERS;
        }
        TellProgress(0.04 + 0.01 * i / archives.size(), "Reading the game's shaders");
        std::vector<uint8_t> packed;
        gfx::Bytes unpacked;
        const bool isRead = game->Read(archives[i].path, &packed);
        const unsigned long long size = isRead ? ZSTD_getFrameContentSize(packed.data(), packed.size()) : 0;
        // The function answers with the two highest numbers when it can't tell.
        if (size == 0 || size > (1ull << 30)) {
            *reason = "One of the game's files can't be read: " + archives[i].name + ". Extract the game again.";
            return EXIT_CODE_GAME;
        }
        unpacked.resize(size);
        if (ZSTD_decompress(unpacked.data(), unpacked.size(), packed.data(), packed.size()) != size) {
            *reason = "One of the game's files is damaged: " + archives[i].name + ". Extract the game again.";
            return EXIT_CODE_GAME;
        }
        if (!Write(raw / stdfs::u8path(archives[i].name + ".bin"), unpacked.data(), unpacked.size())) {
            *reason = noRoom;
            return EXIT_CODE_DATA;
        }
        sizes[archives[i].name] = size;
        total += size;
    }

    // The tool prints a line "NAME: ..." after each archive. How long one takes goes roughly by its size.
    const char* const text = "Translating the game's shaders for your graphics card";
    TellProgress(0.05, text);
    uint64_t finished = 0;
    int code = archives.empty() ? -1 : RunTool({"run", raw.u8string(), work.u8string(), "threads=4", "seconds=86400", "validator=none"},
                                               [&](const std::string& line) {
        fprintf(stderr, "[prepare] %s\n", line.c_str());
        const auto archive = sizes.find(line.substr(0, line.find(':')));
        if (archive != sizes.end()) {
            finished += archive->second;
            TellProgress(0.05 + 0.9 * finished / total, text);
        }
    });
    if (code == 0) {
        TellProgress(0.96, "Putting them in order");
        // It returns 1 when a shader has no translation, too. What needs that one is not drawn; the rest is.
        code = RunTool({"index", raw.u8string(), work.u8string()}, [](const std::string& line) {
            fprintf(stderr, "[prepare] %s\n", line.c_str());
        });
        code = stdfs::file_size(work / "index.tsv", error) > 0 && !error ? 0 : code != 0 ? code : -1;
    }
    if (code != 0) {
        if (s_Cancelled.load()) {
            stdfs::remove_all(work, error);
            *reason = "Cancelled.";
            return EXIT_CODE_SHADERS;
        }
        fprintf(stderr, "The shader tool ended with %d\n", code);
        const bool isFull = stdfs::space(work, error).available < (50ull << 20);
        stdfs::remove_all(work, error);
        *reason = isFull ? noRoom : "The game's shaders could not be translated. Install Paper Cut Encore again and try once more.";
        return isFull ? EXIT_CODE_DATA : EXIT_CODE_SHADERS;
    }
    stdfs::remove_all(raw, error);
    stdfs::remove_all(work / "programs", error);
    if (Write(work / "prepared.txt", STAMP, strlen(STAMP))) {
        stdfs::rename(work, done, error);
    }
#if defined(__APPLE__) && defined(TARGET_OS_IPHONE) && TARGET_OS_IPHONE
    // They can be made again, and so much would leave no room in the phone's backup for the saves. The same for a copy of the game
    // inside the app.
    portIosExcludeFromBackup(done.c_str());
    const std::string own = stdfs::weakly_canonical(stdfs::u8path(data), error).string();
    for (const std::string& place : {source.game, source.update}) {
        if (!place.empty() && stdfs::weakly_canonical(stdfs::u8path(place), error).string().compare(0, own.size(), own) == 0) {
            portIosExcludeFromBackup(place.c_str());
        }
    }
#endif
    if (!IsPrepared(data)) {
        *reason = noRoom;
        return EXIT_CODE_DATA;
    }
    TellProgress(1.0, "Done");
    return 0;
}

}  // namespace host
}  // namespace pce
