// What Paper Cut's launcher (features/paper_cut/launcher.h) needs of the host: the system's dialogs, finding the game in a
// folder and getting it ready.
#include "launcher.h"

#include "known_games.h"
#include "pce/files.h"
#include "pce/testing.h"
#include "prepare.h"

#if defined(_WIN32) || defined(PCE_USE_SDL3)
#if defined(_WIN32)
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <shellapi.h>
#include <shlobj.h>
#include <shobjidl.h>
#else
#include <errno.h>
#include <spawn.h>
#include <stdlib.h>
#include <sys/wait.h>
#include <unistd.h>
#if defined(__APPLE__)
#include <mach-o/dyld.h>
#include <TargetConditionals.h>
#if !(defined(TARGET_OS_IPHONE) && TARGET_OS_IPHONE)
#include <crt_externs.h>
#endif
#else
extern char** environ;
#endif
#if !defined(__ANDROID__) && !(defined(__APPLE__) && defined(TARGET_OS_IPHONE) && TARGET_OS_IPHONE)
#include <SDL3/SDL_dialog.h>
#include <SDL3/SDL_events.h>
#include <chrono>
#include <condition_variable>
#elif defined(__ANDROID__)
#include <SDL3/SDL.h>
#include <SDL3/SDL_system.h>
#include <chrono>
#include <condition_variable>
#include <jni.h>
#elif defined(__APPLE__) && defined(TARGET_OS_IPHONE) && TARGET_OS_IPHONE
#include <SDL3/SDL.h>
extern "C" const char* pce_ios_bundle_dir();
extern "C" int pce_ios_pick_folder_begin();
extern "C" int pce_ios_pick_folder_poll(char* out, size_t size);
extern "C" int pce_ios_pick_file_begin();
extern "C" int portIosImportPicked(const char* path, char* out, size_t size);  // port/ios/paper_cut/ios_app.m
extern "C" int pce_ios_pick_file_poll(char* out, size_t size);
#endif
#endif

#include <atomic>
#include <filesystem>
#include <mutex>
#include <string>
#include <vector>

#include "encore/launcher.h"
#include "paper_cut/launcher.h"

void pce_TakeOlderFolder();  // features/switch_saves/older_folder.cpp

namespace pce {
namespace host {
namespace {

namespace stdfs = std::filesystem;

#if defined(_WIN32)
std::wstring Wide(const std::string& text) {
    if (text.empty()) return L"";
    const int n = MultiByteToWideChar(CP_UTF8, 0, text.c_str(), -1, nullptr, 0);
    if (n <= 0) return L"";
    std::wstring wide(static_cast<size_t>(n), L'\0');
    MultiByteToWideChar(CP_UTF8, 0, text.c_str(), -1, &wide[0], n);
    wide.pop_back();
    return wide;
}
#else
stdfs::path GetExeDir() {
#if defined(__APPLE__)
    uint32_t size = 0;
    _NSGetExecutablePath(nullptr, &size);
    if (size == 0) {
        return {};
    }
    std::string buf(size, '\0');
    if (_NSGetExecutablePath(&buf[0], &size) == 0) {
        std::error_code ec;
        const stdfs::path canonical = stdfs::weakly_canonical(buf.c_str(), ec);
        return (ec ? stdfs::path(buf.c_str()) : canonical).parent_path();
    }
    return {};
#else
    std::error_code ec;
    return stdfs::read_symlink("/proc/self/exe", ec).parent_path();
#endif
}
#endif

std::string AskForFolder(const std::string& title) {
#if defined(_WIN32)
    std::string folder;
    if (testing::AnswerDialog(&folder)) {
        return folder;
    }
    const bool comReady = SUCCEEDED(CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED | COINIT_DISABLE_OLE1DDE));
    IFileOpenDialog* dialog = nullptr;
    if (SUCCEEDED(CoCreateInstance(__uuidof(FileOpenDialog), nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&dialog)))) {
        DWORD options = 0;
        dialog->GetOptions(&options);
        dialog->SetOptions(options | FOS_PICKFOLDERS | FOS_FORCEFILESYSTEM);
        dialog->SetTitle(Wide(title).c_str());
        IShellItem* item = nullptr;
        if (SUCCEEDED(dialog->Show(nullptr)) && SUCCEEDED(dialog->GetResult(&item))) {
            wchar_t* path = nullptr;
            if (SUCCEEDED(item->GetDisplayName(SIGDN_FILESYSPATH, &path))) {
                folder = stdfs::path(path).u8string();
                CoTaskMemFree(path);
            }
            item->Release();
        }
        dialog->Release();
    }
    if (comReady) CoUninitialize();
    return folder;
#elif !defined(__ANDROID__) && !(defined(__APPLE__) && defined(TARGET_OS_IPHONE) && TARGET_OS_IPHONE)
    (void)title;
    struct State {
        std::mutex mutex;
        std::condition_variable cv;
        bool done = false;
        std::string folder;
    } state;
    SDL_ShowOpenFolderDialog(
        [](void* userdata, const char* const* filelist, int) {
            auto* st = static_cast<State*>(userdata);
            std::lock_guard<std::mutex> lock(st->mutex);
            if (filelist != nullptr && filelist[0] != nullptr) {
                st->folder = filelist[0];
            }
            st->done = true;
            st->cv.notify_all();
        },
        &state, nullptr, nullptr, false);
    std::unique_lock<std::mutex> lock(state.mutex);
    // (Linux's portal gives its answer while the events are pumped, which has to be done here)
    while (!state.cv.wait_for(lock, std::chrono::milliseconds(10), [&] { return state.done; })) {
        lock.unlock();
        SDL_PumpEvents();
        lock.lock();
    }
    return state.folder;
#elif defined(__APPLE__) && defined(TARGET_OS_IPHONE) && TARGET_OS_IPHONE
    (void)title;
    if (!pce_ios_pick_folder_begin()) {
        return "";
    }
    char picked[1024] = {};
    int state = -1;
    while ((state = pce_ios_pick_folder_poll(picked, sizeof(picked))) < 0) {
        SDL_Event ev;
        while (SDL_PollEvent(&ev)) {
            if (ev.type == SDL_EVENT_QUIT) {
                return "";
            }
        }
        SDL_Delay(10);
    }
    return state == 1 ? std::string(picked) : std::string();
#elif defined(__ANDROID__)
    (void)title;
    auto clearException = [](JNIEnv* env) -> bool {
        if (env->ExceptionCheck()) {
            env->ExceptionClear();
            return true;
        }
        return false;
    };
    auto* env = static_cast<JNIEnv*>(SDL_GetAndroidJNIEnv());
    if (env == nullptr) {
        return "";
    }
    auto activity = static_cast<jobject>(SDL_GetAndroidActivity());
    if (activity == nullptr) {
        return "";
    }
    jclass cls = env->GetObjectClass(activity);
    if (cls == nullptr || clearException(env)) {
        env->DeleteLocalRef(activity);
        return "";
    }
    jmethodID beginMid = env->GetMethodID(cls, "pcePickFolderBegin", "()I");
    if (clearException(env) || beginMid == nullptr) {
        env->DeleteLocalRef(cls);
        env->DeleteLocalRef(activity);
        return "";
    }
    jmethodID pollMid = env->GetMethodID(cls, "pcePickFolderPoll", "()I");
    if (clearException(env) || pollMid == nullptr) {
        env->DeleteLocalRef(cls);
        env->DeleteLocalRef(activity);
        return "";
    }
    jmethodID pathMid = env->GetMethodID(cls, "pcePickFolderPath", "()Ljava/lang/String;");
    if (clearException(env) || pathMid == nullptr) {
        env->DeleteLocalRef(cls);
        env->DeleteLocalRef(activity);
        return "";
    }
    const jint started = env->CallIntMethod(activity, beginMid);
    if (clearException(env) || started == 0) {
        env->DeleteLocalRef(cls);
        env->DeleteLocalRef(activity);
        return "";
    }
    int state = -1;
    while (true) {
        state = static_cast<int>(env->CallIntMethod(activity, pollMid));
        if (clearException(env)) {
            state = 0;
            break;
        }
        if (state >= 0) {
            break;
        }
        SDL_Event ev;
        while (SDL_PollEvent(&ev)) {
            if (ev.type == SDL_EVENT_QUIT) {
                env->DeleteLocalRef(cls);
                env->DeleteLocalRef(activity);
                return "";
            }
        }
        SDL_Delay(20);
    }
    std::string result;
    if (state == 1) {
        auto jpath = static_cast<jstring>(env->CallObjectMethod(activity, pathMid));
        if (!clearException(env) && jpath != nullptr) {
            const char* utf = env->GetStringUTFChars(jpath, nullptr);
            if (!clearException(env) && utf != nullptr) {
                result = utf;
                env->ReleaseStringUTFChars(jpath, utf);
            }
            env->DeleteLocalRef(jpath);
        }
    }
    env->DeleteLocalRef(cls);
    env->DeleteLocalRef(activity);
    return result;
#else
    (void)title;
    return "";
#endif
}

std::string ToSdlPattern(const std::string& filter) {
    if (filter.empty()) return "*";
    std::string out;
    size_t pos = 0;
    while (pos <= filter.size()) {
        size_t semi = filter.find(';', pos);
        std::string tok = filter.substr(pos, semi == std::string::npos ? std::string::npos : semi - pos);
        if (tok.rfind("*.", 0) == 0) {
            tok.erase(0, 2);
        } else if (!tok.empty() && tok[0] == '.') {
            tok.erase(0, 1);
        }
        if (!tok.empty()) {
            if (!out.empty()) out.push_back(';');
            out += tok;
        }
        if (semi == std::string::npos) break;
        pos = semi + 1;
    }
    return out.empty() ? std::string("*") : out;
}

#if defined(__ANDROID__)
/** What the system's picker gives is an address that only Paper Cut's own readers open (port/android_pc.h). Where the app may
 * read the file by its path, that is given, which every reader can use. */
std::string GetPathOfDocument(const std::string& address) {
    std::string path;
    auto* env = static_cast<JNIEnv*>(SDL_GetAndroidJNIEnv());
    auto activity = env != nullptr ? static_cast<jobject>(SDL_GetAndroidActivity()) : nullptr;
    if (activity == nullptr || address.compare(0, 10, "content://") != 0) {
        return address;
    }
    jclass type = env->GetObjectClass(activity);
    const jmethodID method = env->GetMethodID(type, "pcePathOfDocument", "(Ljava/lang/String;)Ljava/lang/String;");
    if (method != nullptr && !env->ExceptionCheck()) {
        jstring asked = env->NewStringUTF(address.c_str());
        auto answer = static_cast<jstring>(env->CallObjectMethod(activity, method, asked));
        if (!env->ExceptionCheck() && answer != nullptr) {
            if (const char* text = env->GetStringUTFChars(answer, nullptr)) {
                path = text;
                env->ReleaseStringUTFChars(answer, text);
            }
            env->DeleteLocalRef(answer);
        }
        env->DeleteLocalRef(asked);
    }
    env->ExceptionClear();
    env->DeleteLocalRef(type);
    env->DeleteLocalRef(activity);
    return path.empty() ? address : path;
}
#endif

std::string AskForFile(const std::string& title, const std::string& filter) {
#if defined(_WIN32)
    std::string picked;
    if (testing::AnswerDialog(&picked)) {
        return picked;
    }
    const bool comReady = SUCCEEDED(CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED | COINIT_DISABLE_OLE1DDE));
    IFileOpenDialog* dialog = nullptr;
    if (SUCCEEDED(CoCreateInstance(__uuidof(FileOpenDialog), nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&dialog)))) {
        DWORD options = 0;
        dialog->GetOptions(&options);
        dialog->SetOptions(options | FOS_FILEMUSTEXIST | FOS_FORCEFILESYSTEM);
        dialog->SetTitle(Wide(title).c_str());
        if (!filter.empty()) {
            const std::wstring wpat = Wide(filter);
            const COMDLG_FILTERSPEC specs[] = {{L"Game files", wpat.c_str()}, {L"All files", L"*.*"}};
            dialog->SetFileTypes(2, specs);
        }
        IShellItem* item = nullptr;
        if (SUCCEEDED(dialog->Show(nullptr)) && SUCCEEDED(dialog->GetResult(&item))) {
            wchar_t* path = nullptr;
            if (SUCCEEDED(item->GetDisplayName(SIGDN_FILESYSPATH, &path))) {
                picked = stdfs::path(path).u8string();
                CoTaskMemFree(path);
            }
            item->Release();
        }
        dialog->Release();
    }
    if (comReady) CoUninitialize();
    return picked;
#elif !(defined(__APPLE__) && defined(TARGET_OS_IPHONE) && TARGET_OS_IPHONE)
    (void)title;
#if defined(__ANDROID__)
    const std::string sdlPat = "*";  // (it knows kinds of files by their type, which a game's image has none of)
    (void)filter;
#else
    const std::string sdlPat = ToSdlPattern(filter);
#endif
    const SDL_DialogFileFilter filters[] = {
        {"Game files", sdlPat.c_str()},
        {"All files", "*"},
    };
    struct State {
        std::mutex mutex;
        std::condition_variable cv;
        bool done = false;
        std::string path;
    } state;
    SDL_ShowOpenFileDialog(
        [](void* userdata, const char* const* filelist, int) {
            auto* st = static_cast<State*>(userdata);
            std::lock_guard<std::mutex> lock(st->mutex);
            if (filelist != nullptr && filelist[0] != nullptr) {
                st->path = filelist[0];
            }
            st->done = true;
            st->cv.notify_all();
        },
#if defined(__ANDROID__)
        &state, nullptr, nullptr, 0, nullptr, false);
    (void)filters;
#else
        &state, nullptr, filters, sdlPat == "*" ? 1 : 2, nullptr, false);
#endif
    std::unique_lock<std::mutex> lock(state.mutex);
    // (Linux's portal gives its answer while the events are pumped, which has to be done here)
    while (!state.cv.wait_for(lock, std::chrono::milliseconds(10), [&] { return state.done; })) {
        lock.unlock();
        SDL_PumpEvents();
        lock.lock();
    }
#if defined(__ANDROID__)
    return GetPathOfDocument(state.path);
#else
    return state.path;
#endif
#elif defined(__APPLE__) && defined(TARGET_OS_IPHONE) && TARGET_OS_IPHONE
    (void)title;
    (void)filter;
    if (!pce_ios_pick_file_begin()) {
        return "";
    }
    char picked[4096] = {};
    int state = -1;
    while ((state = pce_ios_pick_file_poll(picked, sizeof(picked))) < 0) {
        SDL_Event ev;
        while (SDL_PollEvent(&ev)) {
            if (ev.type == SDL_EVENT_QUIT) {
                return "";
            }
        }
        SDL_Delay(10);
    }
    if (state != 1) {
        return "";
    }
    // The system hands over a copy that it throws away again. A copy of the game goes into the app's own folder (moved, not copied
    // once more), where the launcher finds it from then on.
    char kept[4096] = {};
    if (files::IsRomContainer(picked) && portIosImportPicked(picked, kept, sizeof(kept)) != 0) {
        return kept;
    }
    return picked;
#else
    (void)title;
    (void)filter;
    return "";
#endif
}

}  // namespace

bool RunLauncher(Launch* launch, bool isInGame) {
#if defined(_WIN32)
    if (IsStartedByHand()) {
        FreeConsole();
    }
#endif
    files::SetSaveDirectory(launch->save);
    if (!isInGame) {
        pce_TakeOlderFolder();
    }
#if defined(__APPLE__) && defined(TARGET_OS_IPHONE) && TARGET_OS_IPHONE
    // Point CWD at the app bundle so features::LoadTexts() and features/whats_new/notes.txt resolve.
    const char* bundleDir = pce_ios_bundle_dir();
    if (bundleDir != nullptr && bundleDir[0] != '\0') {
        chdir(bundleDir);
    }
#elif defined(__APPLE__)
    std::error_code ec;
    if (!stdfs::is_directory("features", ec)) {
        const stdfs::path exeDir = GetExeDir();
        const stdfs::path resourcesDir = exeDir / ".." / "Resources";
        if (!exeDir.empty() && stdfs::is_directory(resourcesDir / "features", ec)) {
            chdir(resourcesDir.c_str());
        }
    }
#elif defined(__ANDROID__)
    // PaperCutEncoreActivity extracts bundled assets/ and features/ under getFilesDir().
    if (const char* internal = SDL_GetAndroidInternalStoragePath()) {
        if (internal[0] != '\0') {
            chdir(internal);
        }
    }
#endif
    if (!isInGame) {
        launcher::Load();  // (the game has its texts, in its own language)
    }

    paper_cut::LauncherHost shown;
    shown.data = launch->data;
    shown.chosen = launch->game;
    shown.isInGame = isInGame;
    shown.places = {launch->data, launch->data + "/game", launch->data + "/romfs"};
#if defined(__ANDROID__)
    if (const char* external = SDL_GetAndroidExternalStoragePath()) {
        shown.places.push_back(external);
    }
    shown.places.push_back("/storage/emulated/0/PaperCutEncore");
    shown.places.push_back("/storage/emulated/0/Download");
#endif
    shown.findGame = [launch](const std::string& chosen, files::RomSource* game, std::string* reason) {
        return FindGame(ResolveRememberedPath(chosen), launch->data, game, reason);
    };
    shown.findUpdate = [](const std::string& chosen, std::string* update) { return FindUpdate(ResolveRememberedPath(chosen), update); };
    shown.findUpdateBeside = [](const std::string& game) { return FindUpdateBeside(game); };
    shown.getUpdateOf = [launch](const std::string& game) { return GetUpdateOf(launch->data, game); };
    shown.setUpdateOf = [launch](const std::string& game, const std::string& update) { SetUpdateOf(launch->data, game, update); };
    shown.isPrepared = [launch] { return IsPrepared(launch->data); };
    shown.prepare = [launch](const files::RomSource& game, const std::function<void(double)>& progress, std::string* reason) {
        SetProgressListener([&progress](double part, const std::string&) { progress(part); });
        const int code = Prepare(game, launch->data, reason);
        SetProgressListener(nullptr);
        return code == 0;
    };
    shown.cancelPrepare = [] { CancelPrepare(); };
    shown.askForFolder = [] { return AskForFolder(launcher::GetText("LAUNCHER_CHOOSE")); };
    shown.askForFile = [](const std::string& filter) { return AskForFile(launcher::GetText("LAUNCHER_CHOOSE_FILE"), filter); };
    shown.askForFilesIn = [launch](const std::string& chosen) {
        return AskForFilesIn(ResolveRememberedPath(!chosen.empty() ? chosen : GetLastGame(launch->data)));
    };
    shown.tellProblem = [](const std::string& text) { TellProblem(text); };
    files::RomSource game;
    if (!paper_cut::RunLauncher(shown, &game)) {
        return false;
    }
    launch->game = game.game;
    launch->update = game.update;
    // main.cpp starts with this one when the player skips the launcher.
    SetLastGame(launch->data, launch->game);
    if (!launch->update.empty()) {
        SetUpdateOf(launch->data, launch->game, launch->update);  // (it may have been found in the folder that was added)
    }
    return true;
}

}  // namespace host
}  // namespace pce

#else

namespace pce {
namespace host {
bool RunLauncher(Launch*, bool) {
    TellProblem("Start Paper Cut Encore with the folder you extracted from your own copy of the game:\n\n--game=FOLDER");
    return false;
}
}  // namespace host
}  // namespace pce

#endif
