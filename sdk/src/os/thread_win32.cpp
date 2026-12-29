#ifdef _WIN32

#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>

#include <process.h>
#include <stdlib.h>

#include "internal.h"
#include "platform.h"

namespace pce {
namespace platform {

struct ThreadHandle {
    HANDLE thread;
    ThreadEntry entry;
    void* argument;
};

namespace {

unsigned __stdcall Run(void* argument) {
    ThreadHandle* handle = static_cast<ThreadHandle*>(argument);
    handle->entry(handle->argument);
    return 0;
}

}  // namespace

ThreadHandle* StartThread(ThreadEntry entry, void* argument, size_t stackSize, int priority) {
    ThreadHandle* handle = static_cast<ThreadHandle*>(malloc(sizeof(ThreadHandle)));
    if (handle == nullptr) {
        os::Fatal("no memory for a thread");
    }
    handle->entry = entry;
    handle->argument = argument;
    uintptr_t thread = _beginthreadex(nullptr, static_cast<unsigned>(stackSize), Run, handle,
                                      STACK_SIZE_PARAM_IS_A_RESERVATION | CREATE_SUSPENDED, nullptr);
    if (thread == 0) {
        os::Fatal("cannot start a thread (errno %d)", errno);
    }
    handle->thread = reinterpret_cast<HANDLE>(thread);
    // Only a nudge: the PC has other programs to share with.
    if (priority < 16) {
        SetThreadPriority(handle->thread, THREAD_PRIORITY_ABOVE_NORMAL);
    } else if (priority >= 28) {
        SetThreadPriority(handle->thread, THREAD_PRIORITY_BELOW_NORMAL);
    }
    ResumeThread(handle->thread);
    return handle;
}

void JoinThread(ThreadHandle* handle) {
    WaitForSingleObject(handle->thread, INFINITE);
    CloseHandle(handle->thread);
    free(handle);
}

void SetCurrentThreadName(const char* name) {
    // Looked up at run time: older Windows 10 lacks it.
    typedef HRESULT(WINAPI * SetDescription)(HANDLE, PCWSTR);
    static SetDescription set = reinterpret_cast<SetDescription>(
        reinterpret_cast<void*>(GetProcAddress(GetModuleHandleW(L"kernel32.dll"), "SetThreadDescription")));
    if (set == nullptr) {
        return;
    }
    wchar_t wide[64] = {};
    MultiByteToWideChar(CP_UTF8, 0, name, -1, wide, 63);
    set(GetCurrentThread(), wide);
}

void YieldNow() { SwitchToThread(); }

void Sleep(int64_t nanoseconds) {
    // A plain ::Sleep is rounded to the 15.6 ms system tick, too coarse for frame pacing.
    static thread_local HANDLE timer =
        CreateWaitableTimerExW(nullptr, nullptr, 0x2 /* CREATE_WAITABLE_TIMER_HIGH_RESOLUTION */, TIMER_ALL_ACCESS);
    LARGE_INTEGER due;
    due.QuadPart = -((nanoseconds + 99) / 100);
    if (timer != nullptr && SetWaitableTimer(timer, &due, 0, nullptr, nullptr, FALSE)) {
        WaitForSingleObject(timer, INFINITE);
    } else {
        ::Sleep(static_cast<DWORD>((nanoseconds + 999999) / 1000000));
    }
}

}  // namespace platform
}  // namespace pce

#endif
