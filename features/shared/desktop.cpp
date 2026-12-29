#include "desktop.h"

#if defined(_WIN32)
#include "windows_headers.h"

#include <shellapi.h>
#include <shlobj.h>
#include <shobjidl.h>

#include <string.h>

#include <atomic>
#include <filesystem>
#include <thread>

#include "pce/testing.h"

namespace pce {
namespace shared {
namespace {

enum State { STATE_NONE, STATE_ASKING, STATE_ANSWERED };
std::atomic<int> s_State(STATE_NONE);
std::string s_Folder;  // written by the asking thread before STATE_ANSWERED, read after it

std::wstring ToSystem(const std::string& text) {
    std::wstring wide(MultiByteToWideChar(CP_UTF8, 0, text.c_str(), -1, nullptr, 0), L'\0');
    MultiByteToWideChar(CP_UTF8, 0, text.c_str(), -1, &wide[0], static_cast<int>(wide.size()));
    wide.resize(wcslen(wide.c_str()));
    return wide;
}

std::string FromSystem(const wchar_t* text) {
    std::string narrow(WideCharToMultiByte(CP_UTF8, 0, text, -1, nullptr, 0, nullptr, nullptr), '\0');
    WideCharToMultiByte(CP_UTF8, 0, text, -1, &narrow[0], static_cast<int>(narrow.size()), nullptr, nullptr);
    narrow.resize(narrow.empty() ? 0 : narrow.size() - 1);
    return narrow;
}

/** What the window asks for; without patterns it is a folder. */
struct Request {
    std::wstring title, kind, patterns;
};

std::string Ask(const Request& request) {
    std::string folder;
    if (testing::AnswerDialog(&folder)) {
        return folder;
    }
    IFileOpenDialog* dialog = nullptr;
    if (FAILED(CoCreateInstance(__uuidof(FileOpenDialog), nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&dialog)))) {
        return folder;
    }
    DWORD options = 0;
    dialog->GetOptions(&options);
    const bool isFile = !request.patterns.empty();
    dialog->SetOptions(options | FOS_FORCEFILESYSTEM | (isFile ? FOS_FILEMUSTEXIST : FOS_PICKFOLDERS));
    dialog->SetTitle(request.title.c_str());
    if (isFile) {
        const COMDLG_FILTERSPEC kinds[] = {{request.kind.c_str(), request.patterns.c_str()}, {L"*.*", L"*.*"}};
        dialog->SetFileTypes(2, kinds);
    }
    IShellItem* item = nullptr;
    if (SUCCEEDED(dialog->Show(nullptr)) && SUCCEEDED(dialog->GetResult(&item))) {
        wchar_t* path = nullptr;
        if (SUCCEEDED(item->GetDisplayName(SIGDN_FILESYSPATH, &path))) {
            folder = FromSystem(path);
            CoTaskMemFree(path);
        }
        item->Release();
    }
    dialog->Release();
    return folder;
}

bool Start(const Request& request) {
    int none = STATE_NONE;
    if (!s_State.compare_exchange_strong(none, STATE_ASKING)) {
        return false;
    }
    std::thread([request] {
        const bool isReady = SUCCEEDED(CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED | COINIT_DISABLE_OLE1DDE));
        s_Folder = isReady ? Ask(request) : std::string();
        if (isReady) {
            CoUninitialize();
        }
        s_State = STATE_ANSWERED;
    }).detach();
    return true;
}

}  // namespace

bool CanChooseFolder() { return true; }

bool StartFolderChoice(const std::string& title) { return Start({ToSystem(title), L"", L""}); }

bool StartFileChoice(const std::string& title, const std::string& kind, const std::string& patterns) {
    return Start({ToSystem(title), ToSystem(kind), ToSystem(patterns)});
}

bool TakeFolderChoice(std::string* folder) {
    if (s_State != STATE_ANSWERED) {
        return false;
    }
    folder->swap(s_Folder);
    s_Folder.clear();
    s_State = STATE_NONE;
    return true;
}

bool ShowFile(const std::string& path) {
    std::wstring name = ToSystem(path);
    for (wchar_t& c : name) {
        c = c == L'/' ? L'\\' : c;
    }
    const std::wstring arguments = L"/select,\"" + name + L"\"";
    return reinterpret_cast<INT_PTR>(ShellExecuteW(nullptr, L"open", L"explorer.exe", arguments.c_str(), nullptr, SW_SHOWNORMAL)) > 32;
}

bool ShowFolder(const std::string& path) {
    const std::wstring name = std::filesystem::absolute(std::filesystem::u8path(path)).wstring();
    return reinterpret_cast<INT_PTR>(ShellExecuteW(nullptr, L"explore", name.c_str(), nullptr, nullptr, SW_SHOWNORMAL)) > 32;
}

bool OpenAddress(const std::string& address) {
    // Nothing else: the system would start a program as readily as open a page.
    return address.compare(0, 8, "https://") == 0 &&
           reinterpret_cast<INT_PTR>(ShellExecuteW(nullptr, L"open", ToSystem(address).c_str(), nullptr, nullptr, SW_SHOWNORMAL)) > 32;
}

std::string GetClipboard() {
    if (const std::string* test = testing::GetClipboard()) {
        return *test;
    }
    std::string text;
    if (OpenClipboard(nullptr)) {
        const HANDLE data = GetClipboardData(CF_UNICODETEXT);
        if (const wchar_t* wide = data != nullptr ? static_cast<const wchar_t*>(GlobalLock(data)) : nullptr) {
            text = FromSystem(wide);
            GlobalUnlock(data);
        }
        CloseClipboard();
    }
    return text;
}

bool SetClipboard(const std::string& text) {
    if (std::string* test = testing::GetClipboard()) {
        *test = text;
        return true;
    }
    const std::wstring wide = ToSystem(text);
    const size_t size = (wide.size() + 1) * sizeof(wchar_t);
    const HGLOBAL data = GlobalAlloc(GMEM_MOVEABLE, size);
    if (data == nullptr) {
        return false;
    }
    memcpy(GlobalLock(data), wide.c_str(), size);
    GlobalUnlock(data);
    bool isSet = false;
    if (OpenClipboard(nullptr)) {
        EmptyClipboard();
        isSet = SetClipboardData(CF_UNICODETEXT, data) != nullptr;
        CloseClipboard();
    }
    if (!isSet) {
        GlobalFree(data);  // else it is the system's now
    }
    return isSet;
}

std::string GetDownloadsFolder() {
    // {374DE290-123F-4565-9164-39C4925E467B}, FOLDERID_Downloads
    const GUID downloads = {0x374de290, 0x123f, 0x4565, {0x91, 0x64, 0x39, 0xc4, 0x92, 0x5e, 0x46, 0x7b}};
    std::string folder;
    wchar_t* path = nullptr;
    if (SUCCEEDED(SHGetKnownFolderPath(downloads, 0, nullptr, &path))) {
        folder = FromSystem(path);
    }
    CoTaskMemFree(path);
    return folder;
}

/**
 * Runs the archive program of Windows (tar.exe, there since 2018) and waits for its end. It reads archives of many kinds,
 * and leaves out paths that lead out of the folder. `output`, when wanted, becomes what the program wrote.
 */
bool RunArchiver(const std::wstring& arguments, std::string* output) {
    wchar_t system[MAX_PATH];
    if (GetSystemDirectoryW(system, MAX_PATH) == 0) {
        return false;
    }
    const std::wstring program = std::wstring(system) + L"\\tar.exe";
    std::wstring line = L"\"" + program + L"\" " + arguments;
    SECURITY_ATTRIBUTES inherited = {sizeof(inherited), nullptr, TRUE};
    HANDLE read = nullptr, write = nullptr;
    if (output != nullptr && (!CreatePipe(&read, &write, &inherited, 0) || !SetHandleInformation(read, HANDLE_FLAG_INHERIT, 0))) {
        return false;
    }
    STARTUPINFOW start = {};
    start.cb = sizeof(start);
    if (output != nullptr) {
        start.dwFlags = STARTF_USESTDHANDLES;
        start.hStdOutput = write;
    }
    PROCESS_INFORMATION process = {};
    const bool isStarted = CreateProcessW(program.c_str(), &line[0], nullptr, nullptr, output != nullptr, CREATE_NO_WINDOW,
                                          nullptr, nullptr, &start, &process);
    if (write != nullptr) {
        CloseHandle(write);  // so that reading ends when the program does
    }
    if (isStarted && output != nullptr) {
        char part[4096];
        for (DWORD size = 0; ReadFile(read, part, sizeof(part), &size, nullptr) && size > 0;) {
            output->append(part, size);
        }
    }
    if (read != nullptr) {
        CloseHandle(read);
    }
    if (!isStarted) {
        return false;
    }
    WaitForSingleObject(process.hProcess, INFINITE);
    DWORD code = 1;
    GetExitCodeProcess(process.hProcess, &code);
    CloseHandle(process.hThread);
    CloseHandle(process.hProcess);
    return code == 0;
}

std::wstring Quote(const std::string& path) {
    return L"\"" + std::filesystem::absolute(std::filesystem::u8path(path)).wstring() + L"\"";
}

bool Unpack(const std::string& archive, const std::string& folder) {
    return RunArchiver(L"-xf " + Quote(archive) + L" -C " + Quote(folder), nullptr);
}

bool Pack(const std::string& folder, const std::string& archive) {
    return RunArchiver(L"-a -cf " + Quote(archive) + L" -C " + Quote(folder) + L" .", nullptr);
}

std::vector<std::string> ListArchive(const std::string& archive) {
    std::string output;
    std::vector<std::string> paths;
    if (!RunArchiver(L"-tf " + Quote(archive), &output)) {
        return paths;
    }
    for (size_t at = 0; at < output.size();) {
        size_t end = output.find('\n', at);
        end = end == std::string::npos ? output.size() : end;
        std::string path = output.substr(at, end - at);
        at = end + 1;
        while (!path.empty() && path.back() == '\r') {
            path.pop_back();
        }
        for (char& c : path) {
            c = c == '\\' ? '/' : c;
        }
        if (!path.empty()) {
            paths.push_back(path);
        }
    }
    return paths;
}

}  // namespace shared
}  // namespace pce

#elif defined(PCE_USE_SDL3)

#if defined(__APPLE__)
#include <TargetConditionals.h>
#endif

#if defined(__APPLE__) && defined(TARGET_OS_IPHONE) && TARGET_OS_IPHONE
#define PCE_DESKTOP_IOS 1
#else
#define PCE_DESKTOP_IOS 0
#endif
#if defined(__APPLE__) && !PCE_DESKTOP_IOS
#define PCE_DESKTOP_MACOS 1
#else
#define PCE_DESKTOP_MACOS 0
#endif
#if defined(__ANDROID__)
#define PCE_DESKTOP_ANDROID 1
#else
#define PCE_DESKTOP_ANDROID 0
#endif
#if !defined(__APPLE__) && !defined(__ANDROID__)
#define PCE_DESKTOP_LINUX 1
#else
#define PCE_DESKTOP_LINUX 0
#endif

#include <SDL3/SDL_clipboard.h>
#include <SDL3/SDL_dialog.h>
#include <SDL3/SDL_filesystem.h>
#include <SDL3/SDL_misc.h>
#include <SDL3/SDL_stdinc.h>
#include <SDL3/SDL_system.h>
#include "pce/window.h"

#include <errno.h>
#include <stdlib.h>
#include <string.h>

#if PCE_DESKTOP_MACOS || PCE_DESKTOP_LINUX
#include <fcntl.h>
#include <spawn.h>
#include <sys/wait.h>
#include <unistd.h>

extern char** environ;
#endif

#include <atomic>
#include <filesystem>
#include <memory>
#include <mutex>
#include <thread>

#include "pce/testing.h"

#if PCE_DESKTOP_IOS
extern "C" int pce_ios_pick_folder_begin();
extern "C" int pce_ios_pick_folder_poll(char* out, size_t size);
extern "C" int pce_ios_pick_file_begin();
extern "C" int pce_ios_pick_file_poll(char* out, size_t size);
extern "C" const char* pce_ios_documents_dir();
#endif

namespace pce {
namespace shared {
namespace {

namespace fs = std::filesystem;

std::string AbsPath(const std::string& path) {
    std::error_code error;
    const fs::path resolved = fs::absolute(fs::u8path(path), error);
    return error ? path : resolved.u8string();
}

std::string TrimTrailingSlash(std::string path) {
    while (path.size() > 1 && path.back() == '/') {
        path.pop_back();
    }
    return path;
}

#if PCE_DESKTOP_IOS || PCE_DESKTOP_ANDROID
std::string MakeFileUrl(const std::string& path) {
    const std::string absPath = AbsPath(path);
    std::string url = "file://";
    if (absPath.empty() || absPath[0] != '/') {
        url += '/';
    }
    static const char HEX[] = "0123456789ABCDEF";
    for (unsigned char c : absPath) {
        if ((c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '-' || c == '_' || c == '.' ||
            c == '~' || c == '/') {
            url += static_cast<char>(c);
        } else {
            url += '%';
            url += HEX[c >> 4];
            url += HEX[c & 15];
        }
    }
    return url;
}
#endif

#if PCE_DESKTOP_IOS
enum IosPickerKind { IOS_PICKER_NONE, IOS_PICKER_FOLDER, IOS_PICKER_FILE };
std::atomic<int> s_IosPickerKind(IOS_PICKER_NONE);
#else
enum State { STATE_NONE, STATE_ASKING, STATE_ANSWERED };
std::atomic<int> s_State(STATE_NONE);
std::mutex s_Mutex;
std::string s_Folder;

struct DialogContext {
    std::string kind;
    std::string pattern;
    SDL_DialogFileFilter filters[2];
    int filterCount = 0;
};

std::string ToSdlPattern(const std::string& patterns) {
    std::string out;
    for (size_t at = 0; at <= patterns.size();) {
        size_t end = patterns.find(';', at);
        if (end == std::string::npos) {
            end = patterns.size();
        }
        size_t start = at;
        size_t stop = end;
        while (start < stop && (patterns[start] == ' ' || patterns[start] == '\t' || patterns[start] == '\r' || patterns[start] == '\n')) {
            ++start;
        }
        while (stop > start &&
               (patterns[stop - 1] == ' ' || patterns[stop - 1] == '\t' || patterns[stop - 1] == '\r' || patterns[stop - 1] == '\n')) {
            --stop;
        }
        std::string token = patterns.substr(start, stop - start);
        if (token.size() >= 2 && token[0] == '*' && token[1] == '.') {
            token.erase(0, 2);
        }
        if (!token.empty()) {
            if (token == "*") {
                return "*";
            }
            for (unsigned char c : token) {
                const bool isAllowed = (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '-' ||
                                       c == '_' || c == '.';
                if (!isAllowed) {
                    return "*";
                }
            }
            if (!out.empty()) {
                out += ';';
            }
            out += token;
        }
        if (end == patterns.size()) {
            break;
        }
        at = end + 1;
    }
    return out.empty() ? "*" : out;
}

void SDLCALL OnDialogDone(void* userdata, const char* const* filelist, int /*filter*/) {
    std::unique_ptr<DialogContext> context(static_cast<DialogContext*>(userdata));
    std::string chosen;
    if (filelist != nullptr && filelist[0] != nullptr) {
        chosen = filelist[0];
    }
    {
        std::lock_guard<std::mutex> lock(s_Mutex);
        s_Folder = std::move(chosen);
    }
    s_State.store(STATE_ANSWERED, std::memory_order_release);
}
#endif

#if PCE_DESKTOP_MACOS || PCE_DESKTOP_LINUX
bool SpawnDetached(std::vector<std::string> args) {
    if (args.empty()) {
        return false;
    }
    std::vector<char*> argv;
    argv.reserve(args.size() + 1);
    for (std::string& arg : args) {
        argv.push_back(&arg[0]);
    }
    argv.push_back(nullptr);
    pid_t pid = 0;
    if (posix_spawnp(&pid, argv[0], nullptr, nullptr, argv.data(), environ) != 0) {
        return false;
    }
    std::thread([pid] {
        int status = 0;
        while (waitpid(pid, &status, 0) < 0 && errno == EINTR) {
        }
    }).detach();
    return true;
}

bool RunArchiver(std::vector<std::string> args, std::string* output) {
    int fds[2] = {-1, -1};
    posix_spawn_file_actions_t actions;
    bool hasActions = false;
    if (output != nullptr) {
        if (pipe(fds) != 0) {
            return false;
        }
        fcntl(fds[0], F_SETFD, FD_CLOEXEC);
        if (posix_spawn_file_actions_init(&actions) != 0) {
            close(fds[0]);
            close(fds[1]);
            return false;
        }
        hasActions = true;
        if (posix_spawn_file_actions_adddup2(&actions, fds[1], STDOUT_FILENO) != 0 ||
            posix_spawn_file_actions_addclose(&actions, fds[0]) != 0 ||
            posix_spawn_file_actions_addclose(&actions, fds[1]) != 0) {
            posix_spawn_file_actions_destroy(&actions);
            close(fds[0]);
            close(fds[1]);
            return false;
        }
    }
    std::vector<char*> argv;
    argv.reserve(args.size() + 1);
    for (std::string& arg : args) {
        argv.push_back(&arg[0]);
    }
    argv.push_back(nullptr);
    pid_t pid = 0;
    const int spawnResult = posix_spawnp(&pid, argv[0], hasActions ? &actions : nullptr, nullptr, argv.data(), environ);
    if (hasActions) {
        posix_spawn_file_actions_destroy(&actions);
    }
    if (fds[1] >= 0) {
        close(fds[1]);  // so that reading ends when the program does
    }
    if (spawnResult != 0) {
        if (fds[0] >= 0) {
            close(fds[0]);
        }
        return false;
    }
    if (output != nullptr) {
        char part[4096];
        for (;;) {
            const ssize_t size = read(fds[0], part, sizeof(part));
            if (size > 0) {
                output->append(part, static_cast<size_t>(size));
            } else if (size == 0) {
                break;
            } else if (errno != EINTR) {
                break;
            }
        }
        close(fds[0]);
    }
    int status = 0;
    while (waitpid(pid, &status, 0) < 0) {
        if (errno != EINTR) {
            return false;
        }
    }
    return WIFEXITED(status) && WEXITSTATUS(status) == 0;
}
#endif

}  // namespace

bool CanChooseFolder() {
#if PCE_DESKTOP_ANDROID
    return false;
#else
    return true;
#endif
}

bool StartFolderChoice(const std::string& /*title*/) {
#if PCE_DESKTOP_IOS
    int none = IOS_PICKER_NONE;
    if (!s_IosPickerKind.compare_exchange_strong(none, IOS_PICKER_FOLDER)) {
        return false;
    }
    if (!pce_ios_pick_folder_begin()) {
        s_IosPickerKind.store(IOS_PICKER_NONE, std::memory_order_release);
        return false;
    }
    return true;
#elif PCE_DESKTOP_ANDROID
    return false;
#else
    int none = STATE_NONE;
    if (!s_State.compare_exchange_strong(none, STATE_ASKING)) {
        return false;
    }
    pce::gfx::RunOnMainThread([&] { SDL_ShowOpenFolderDialog(OnDialogDone, nullptr, nullptr, nullptr, false); });
    return true;
#endif
}

bool StartFileChoice(const std::string& /*title*/, const std::string& kind, const std::string& patterns) {
#if PCE_DESKTOP_IOS
    (void)kind;
    (void)patterns;
    int none = IOS_PICKER_NONE;
    if (!s_IosPickerKind.compare_exchange_strong(none, IOS_PICKER_FILE)) {
        return false;
    }
    if (!pce_ios_pick_file_begin()) {
        s_IosPickerKind.store(IOS_PICKER_NONE, std::memory_order_release);
        return false;
    }
    return true;
#else
    int none = STATE_NONE;
    if (!s_State.compare_exchange_strong(none, STATE_ASKING)) {
        return false;
    }
    std::unique_ptr<DialogContext> context(new DialogContext());
    context->pattern = ToSdlPattern(patterns);
    context->kind = kind.empty() ? (context->pattern == "*" ? "All files" : context->pattern) : kind;
    context->filters[0] = {context->kind.c_str(), context->pattern.c_str()};
    if (context->pattern == "*") {
        context->filterCount = 1;
    } else {
        context->filters[1] = {"All files", "*"};
        context->filterCount = 2;
    }
    DialogContext* raw = context.release();
    pce::gfx::RunOnMainThread(
        [&] { SDL_ShowOpenFileDialog(OnDialogDone, raw, nullptr, raw->filters, raw->filterCount, nullptr, false); });
    return true;
#endif
}

bool TakeFolderChoice(std::string* folder) {
#if PCE_DESKTOP_IOS
    const int kind = s_IosPickerKind.load(std::memory_order_acquire);
    if (kind == IOS_PICKER_NONE) {
        return false;
    }
    char picked[4096] = {};
    const int state = kind == IOS_PICKER_FILE ? pce_ios_pick_file_poll(picked, sizeof(picked))
                                              : pce_ios_pick_folder_poll(picked, sizeof(picked));
    if (state < 0) {
        return false;
    }
    if (folder != nullptr) {
        *folder = state == 1 ? std::string(picked) : std::string();
    }
    s_IosPickerKind.store(IOS_PICKER_NONE, std::memory_order_release);
    return true;
#else
    if (s_State.load(std::memory_order_acquire) != STATE_ANSWERED) {
        return false;
    }
    std::string chosen;
    {
        std::lock_guard<std::mutex> lock(s_Mutex);
        chosen.swap(s_Folder);
        s_Folder.clear();
    }
    if (folder != nullptr) {
        *folder = std::move(chosen);
    }
    s_State.store(STATE_NONE, std::memory_order_release);
    return true;
#endif
}

bool ShowFile(const std::string& path) {
    if (path.empty()) {
        return false;
    }
#if PCE_DESKTOP_MACOS
    return SpawnDetached({"open", "-R", AbsPath(path)});
#elif PCE_DESKTOP_LINUX
    const std::string parent = fs::path(AbsPath(path)).parent_path().u8string();
    return SpawnDetached({"xdg-open", parent.empty() ? std::string(".") : parent});
#else
    bool ok = false;
    const std::string url = MakeFileUrl(path);
    pce::gfx::RunOnMainThread([&] { ok = SDL_OpenURL(url.c_str()); });
    return ok;
#endif
}

bool ShowFolder(const std::string& path) {
    if (path.empty()) {
        return false;
    }
#if PCE_DESKTOP_MACOS
    return SpawnDetached({"open", AbsPath(path)});
#elif PCE_DESKTOP_LINUX
    return SpawnDetached({"xdg-open", AbsPath(path)});
#else
    bool ok = false;
    const std::string url = MakeFileUrl(path);
    pce::gfx::RunOnMainThread([&] { ok = SDL_OpenURL(url.c_str()); });
    return ok;
#endif
}

bool OpenAddress(const std::string& address) {
    // Nothing else: the system would start a program as readily as open a page.
    if (address.compare(0, 8, "https://") != 0) {
        return false;
    }
    bool ok = false;
    pce::gfx::RunOnMainThread([&] { ok = SDL_OpenURL(address.c_str()); });
    return ok;
}

std::string GetClipboard() {
    if (const std::string* test = testing::GetClipboard()) {
        return *test;
    }
    std::string text;
    pce::gfx::RunOnMainThread([&] {
        char* raw = SDL_GetClipboardText();
        if (raw != nullptr) {
            text.assign(raw);
            SDL_free(raw);
        }
    });
    return text;
}

bool SetClipboard(const std::string& text) {
    if (std::string* test = testing::GetClipboard()) {
        *test = text;
        return true;
    }
    bool ok = false;
    pce::gfx::RunOnMainThread([&] { ok = SDL_SetClipboardText(text.c_str()); });
    return ok;
}

std::string GetDownloadsFolder() {
    if (const char* folder = SDL_GetUserFolder(SDL_FOLDER_DOWNLOADS); folder != nullptr && folder[0] != '\0') {
        return TrimTrailingSlash(folder);
    }
#if PCE_DESKTOP_IOS
    if (const char* docs = pce_ios_documents_dir(); docs != nullptr && docs[0] != '\0') {
        return TrimTrailingSlash(docs);
    }
    if (const char* home = getenv("HOME"); home != nullptr && home[0] != '\0') {
        return TrimTrailingSlash(std::string(home) + "/Documents");
    }
#elif PCE_DESKTOP_ANDROID
    if (const char* internal = SDL_GetAndroidInternalStoragePath(); internal != nullptr && internal[0] != '\0') {
        return TrimTrailingSlash(internal);
    }
#else
    if (const char* home = getenv("HOME"); home != nullptr && home[0] != '\0') {
        return TrimTrailingSlash(std::string(home) + "/Downloads");
    }
#endif
    return "";
}

bool Unpack(const std::string& archive, const std::string& folder) {
#if PCE_DESKTOP_MACOS || PCE_DESKTOP_LINUX
    return RunArchiver({"tar", "-xf", AbsPath(archive), "-C", AbsPath(folder)}, nullptr);
#else
    (void)archive;
    (void)folder;
    return false;
#endif
}

bool Pack(const std::string& folder, const std::string& archive) {
#if PCE_DESKTOP_MACOS || PCE_DESKTOP_LINUX
    return RunArchiver({"tar", "-a", "-cf", AbsPath(archive), "-C", AbsPath(folder), "."}, nullptr);
#else
    (void)folder;
    (void)archive;
    return false;
#endif
}

std::vector<std::string> ListArchive(const std::string& archive) {
#if PCE_DESKTOP_MACOS || PCE_DESKTOP_LINUX
    std::string output;
    std::vector<std::string> paths;
    if (!RunArchiver({"tar", "-tf", AbsPath(archive)}, &output)) {
        return paths;
    }
    for (size_t at = 0; at < output.size();) {
        size_t end = output.find('\n', at);
        end = end == std::string::npos ? output.size() : end;
        std::string path = output.substr(at, end - at);
        at = end + 1;
        while (!path.empty() && path.back() == '\r') {
            path.pop_back();
        }
        for (char& c : path) {
            c = c == '\\' ? '/' : c;
        }
        if (!path.empty()) {
            paths.push_back(path);
        }
    }
    return paths;
#else
    (void)archive;
    return {};
#endif
}

}  // namespace shared
}  // namespace pce

#else

namespace pce {
namespace shared {
bool CanChooseFolder() { return false; }
bool StartFolderChoice(const std::string&) { return false; }
bool StartFileChoice(const std::string&, const std::string&, const std::string&) { return false; }
bool TakeFolderChoice(std::string*) { return false; }
bool ShowFile(const std::string&) { return false; }
bool ShowFolder(const std::string&) { return false; }
bool OpenAddress(const std::string&) { return false; }
std::string GetClipboard() { return ""; }
bool SetClipboard(const std::string&) { return false; }
std::string GetDownloadsFolder() { return ""; }
bool Unpack(const std::string&, const std::string&) { return false; }
bool Pack(const std::string&, const std::string&) { return false; }
std::vector<std::string> ListArchive(const std::string&) { return {}; }
}  // namespace shared
}  // namespace pce

#endif
