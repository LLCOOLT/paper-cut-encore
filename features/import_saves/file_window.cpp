#include "file_window.h"

#if defined(_WIN32)
// Every file here gets names for the console processor's instructions. These are functions in the headers of Windows, too.
#undef __crc32b
#undef __crc32h
#undef __crc32w
#undef __crc32d
#undef __crc32cb
#undef __crc32ch
#undef __crc32cw
#undef __crc32cd
#ifndef NOMINMAX
#define NOMINMAX
#endif
#define WIN32_LEAN_AND_MEAN
#include <windows.h>

#include <shobjidl.h>

#include <atomic>
#include <filesystem>
#include <thread>

#include "pce/testing.h"

namespace pce {
namespace import_saves {
namespace {

enum State { STATE_NONE, STATE_OPEN, STATE_CLOSED };
std::atomic<int> s_State(STATE_NONE);
std::string s_Path;  // written by the window's thread before STATE_CLOSED, read after it

std::string Ask(const std::wstring& title) {
    std::string chosen;
    if (testing::AnswerDialog(&chosen)) {
        return chosen;
    }
    IFileOpenDialog* dialog = nullptr;
    if (FAILED(CoCreateInstance(__uuidof(FileOpenDialog), nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&dialog)))) {
        return chosen;
    }
    const COMDLG_FILTERSPEC filters[] = {{L"*.gci, *.gcs, *.sav, *.raw, *.mcp, *.bin", L"*.gci;*.gcs;*.sav;*.raw;*.mcp;*.bin"},
                                         {L"*.*", L"*.*"}};
    DWORD options = 0;
    dialog->GetOptions(&options);
    dialog->SetOptions(options | FOS_FORCEFILESYSTEM | FOS_FILEMUSTEXIST);
    dialog->SetFileTypes(2, filters);
    dialog->SetTitle(title.c_str());
    IShellItem* item = nullptr;
    if (SUCCEEDED(dialog->Show(nullptr)) && SUCCEEDED(dialog->GetResult(&item))) {
        wchar_t* path = nullptr;
        if (SUCCEEDED(item->GetDisplayName(SIGDN_FILESYSPATH, &path))) {
            chosen = std::filesystem::path(path).u8string();
            CoTaskMemFree(path);
        }
        item->Release();
    }
    dialog->Release();
    return chosen;
}

}  // namespace

bool CanChooseFile() { return true; }

bool StartFileChoice(const std::string& title) {
    int none = STATE_NONE;
    if (!s_State.compare_exchange_strong(none, STATE_OPEN)) {
        return false;
    }
    std::thread([title = std::filesystem::u8path(title).wstring()] {
        const bool isReady = SUCCEEDED(CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED | COINIT_DISABLE_OLE1DDE));
        s_Path = isReady ? Ask(title) : std::string();
        if (isReady) {
            CoUninitialize();
        }
        s_State = STATE_CLOSED;
    }).detach();
    return true;
}

bool TakeFileChoice(std::string* path) {
    if (s_State != STATE_CLOSED) {
        return false;
    }
    path->swap(s_Path);
    s_Path.clear();
    s_State = STATE_NONE;
    return true;
}

}  // namespace import_saves
}  // namespace pce

#elif defined(PCE_USE_SDL3)

#if defined(__APPLE__)
#include <TargetConditionals.h>
#endif

#include <SDL3/SDL_dialog.h>

#include <atomic>
#include <memory>
#include <mutex>

#if defined(__APPLE__) && defined(TARGET_OS_IPHONE) && TARGET_OS_IPHONE
#define PCE_FILE_WINDOW_IOS 1
extern "C" int pce_ios_pick_file_begin();
extern "C" int pce_ios_pick_file_poll(char* out, size_t size);
#else
#define PCE_FILE_WINDOW_IOS 0
#endif

namespace pce {
namespace import_saves {
namespace {

#if PCE_FILE_WINDOW_IOS
enum State { STATE_NONE, STATE_OPEN };
std::atomic<int> s_State(STATE_NONE);
#else
enum State { STATE_NONE, STATE_OPEN, STATE_CLOSED };
std::atomic<int> s_State(STATE_NONE);
std::mutex s_Mutex;
std::string s_Path;

struct DialogContext {
    SDL_DialogFileFilter filters[2];
};

void SDLCALL OnDialogDone(void* userdata, const char* const* filelist, int /*filter*/) {
    std::unique_ptr<DialogContext> context(static_cast<DialogContext*>(userdata));
    std::string chosen;
    if (filelist != nullptr && filelist[0] != nullptr) {
        chosen = filelist[0];
    }
    {
        std::lock_guard<std::mutex> lock(s_Mutex);
        s_Path = std::move(chosen);
    }
    s_State.store(STATE_CLOSED, std::memory_order_release);
}
#endif

}  // namespace

bool CanChooseFile() { return true; }

bool StartFileChoice(const std::string& /*title*/) {
    int none = STATE_NONE;
    if (!s_State.compare_exchange_strong(none, STATE_OPEN)) {
        return false;
    }
#if PCE_FILE_WINDOW_IOS
    if (!pce_ios_pick_file_begin()) {
        s_State.store(STATE_NONE, std::memory_order_release);
        return false;
    }
    return true;
#else
    std::unique_ptr<DialogContext> context(new DialogContext{
        {{"gci, gcs, sav, raw, mcp, bin", "gci;gcs;sav;raw;mcp;bin"}, {"All files", "*"}},
    });
    DialogContext* raw = context.release();
    SDL_ShowOpenFileDialog(OnDialogDone, raw, nullptr, raw->filters, 2, nullptr, false);
    return true;
#endif
}

bool TakeFileChoice(std::string* path) {
#if PCE_FILE_WINDOW_IOS
    if (s_State.load(std::memory_order_acquire) != STATE_OPEN) {
        return false;
    }
    char picked[4096] = {};
    const int state = pce_ios_pick_file_poll(picked, sizeof(picked));
    if (state < 0) {
        return false;
    }
    if (path != nullptr) {
        *path = state == 1 ? std::string(picked) : std::string();
    }
    s_State.store(STATE_NONE, std::memory_order_release);
    return true;
#else
    if (s_State.load(std::memory_order_acquire) != STATE_CLOSED) {
        return false;
    }
    std::string chosen;
    {
        std::lock_guard<std::mutex> lock(s_Mutex);
        chosen.swap(s_Path);
        s_Path.clear();
    }
    if (path != nullptr) {
        *path = std::move(chosen);
    }
    s_State.store(STATE_NONE, std::memory_order_release);
    return true;
#endif
}

}  // namespace import_saves
}  // namespace pce

#else

namespace pce {
namespace import_saves {

bool CanChooseFile() { return false; }
bool StartFileChoice(const std::string&) { return false; }
bool TakeFileChoice(std::string*) { return false; }

}  // namespace import_saves
}  // namespace pce

#endif
