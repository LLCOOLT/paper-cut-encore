// Part of "Quick resume": it is written as the computer goes to sleep, or a phone puts the game in the background. Windows
// tells a program just before it sleeps, and waits about two seconds for it; in that time the main thread keeps where the
// player is. (A Steam Deck's sleep has a row of its own: Paper Cut's settings/features/sleep_save.cpp.)
#include <stdio.h>

#include "../framework/kit.h"
#include "../quick_resume/quick_resume.h"
#include "online/online.h"

#if defined(_WIN32)
#include "../shared/windows_headers.h"

namespace pce {
namespace sleep_save {
namespace {

const DWORD LONGEST_WAIT = 1500;  // milliseconds

HANDLE s_Asked, s_Done;

/** Called on a thread of the system. */
ULONG CALLBACK OnPower(void*, ULONG type, void*) {
    if (type == PBT_APMSUSPEND) {
        ResetEvent(s_Done);
        SetEvent(s_Asked);
        WaitForSingleObject(s_Done, LONGEST_WAIT);
    }
    return 0;
}

/** Since Windows 8. Looked up by name, because the program isn't linked with this library. */
bool Listen() {
    // As in powrprof.h, whose header is not among those every file here can take.
    struct Parameters {
        ULONG(CALLBACK* callback)(void*, ULONG, void*);
        void* context;
    };
    typedef DWORD(WINAPI * Register)(DWORD flags, HANDLE recipient, void** registration);
    const DWORD WITH_CALLBACK = 2;  // DEVICE_NOTIFY_CALLBACK
    static Parameters s_Parameters = {OnPower, nullptr};
    static void* s_Registration = nullptr;
    const HMODULE library = LoadLibraryExW(L"powrprof.dll", nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32);
    const auto ask = library != nullptr ? reinterpret_cast<Register>(reinterpret_cast<void*>(GetProcAddress(library, "PowerRegisterSuspendResumeNotification"))) : nullptr;
    s_Asked = CreateEventW(nullptr, FALSE, FALSE, nullptr);
    s_Done = CreateEventW(nullptr, TRUE, FALSE, nullptr);
    return ask != nullptr && s_Asked != nullptr && s_Done != nullptr && ask(WITH_CALLBACK, &s_Parameters, &s_Registration) == ERROR_SUCCESS;
}

void Update() {
    static bool s_IsTried = false, s_IsListening = false;
    if (!quick_resume::IsOn()) {
        if (s_IsListening && WaitForSingleObject(s_Asked, 0) == WAIT_OBJECT_0) {
            SetEvent(s_Done);
        }
        return;
    }
    if (!s_IsTried) {
        s_IsTried = true;
        s_IsListening = Listen();
        fprintf(stderr, "[sleep] %s\n", s_IsListening ? "waiting for the computer to go to sleep" : "the system doesn't tell when it goes to sleep");
    }
    if (s_IsListening && WaitForSingleObject(s_Asked, 0) == WAIT_OBJECT_0) {
        // Where Mario isn't free, the last state that quick resume has kept counts.
        const bool isKept = quick_resume::KeepNow();
        fprintf(stderr, "[sleep] the computer goes to sleep: %s\n", isKept ? "kept" : "nothing new kept");
        SetEvent(s_Done);
    }
}

features::EachFrame s_EachFrame(Update);

}  // namespace
}  // namespace sleep_save
}  // namespace pce
#elif defined(PCE_USE_SDL3)
#include <atomic>

#include "../../host/src/window.h"

namespace pce {
namespace sleep_save {
namespace {

std::atomic<bool> s_IsAsked{false};

void Update() {
    static bool s_IsListening = false;
    if (!s_IsListening) {
        s_IsListening = true;
        host::SetBackgroundSave([] { s_IsAsked = true; }, [] { return !s_IsAsked; });
    }
    host::SetKeepsRunning(online::GetRoom().isInRoom());
    if (s_IsAsked) {
        // Where Mario isn't free, the last state that quick resume has kept counts.
        const bool isKept = quick_resume::IsOn() && quick_resume::KeepNow();
        online::StepAway();
        fprintf(stderr, "[sleep] the app goes to the background: %s\n", isKept ? "kept" : "nothing new kept");
        s_IsAsked = false;
    }
}

features::EachFrame s_EachFrame(Update);

}  // namespace
}  // namespace sleep_save
}  // namespace pce
#endif
