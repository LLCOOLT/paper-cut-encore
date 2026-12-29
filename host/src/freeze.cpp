// Where every thread of the program stands, for the record of a game that no longer moves (features/paper_cut/flight.cpp). The
// places are those inside the program's file, which the build's own copy with its names turns into functions and lines.
#include <stdio.h>

#include <string>
#include <vector>

#if defined(_WIN32) && defined(__x86_64__)
#include <windows.h>

#include <tlhelp32.h>

namespace {

const int DEPTH = 24;

/** Follows the calls of a thread that is held. Nothing in here may ask for memory: the held thread may be the one that has the lock. */
int Follow(CONTEXT context, DWORD64* places) {
    int count = 0;
    while (count < DEPTH && context.Rip != 0) {
        places[count++] = context.Rip;
        DWORD64 base = 0;
        RUNTIME_FUNCTION* const function = RtlLookupFunctionEntry(context.Rip, &base, nullptr);
        if (function == nullptr) {
            SIZE_T read = 0;  // (a function without a frame: the place to go back to is on top)
            if (!ReadProcessMemory(GetCurrentProcess(), reinterpret_cast<void*>(context.Rsp), &context.Rip, sizeof(context.Rip), &read)) {
                break;
            }
            context.Rsp += 8;
            continue;
        }
        void* handler = nullptr;
        DWORD64 frame = 0;
        RtlVirtualUnwind(UNW_FLAG_NHANDLER, base, context.Rip, function, &context, &handler, &frame, nullptr);
    }
    return count;
}

std::string GetPlaceName(DWORD64 place) {
    HMODULE module = nullptr;
    char path[MAX_PATH] = "?", text[MAX_PATH + 32];
    if (GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT, reinterpret_cast<LPCSTR>(place), &module)) {
        GetModuleFileNameA(module, path, sizeof(path));
    }
    const std::string whole = path;
    snprintf(text, sizeof(text), " %s+%llx", whole.substr(whole.find_last_of("\\/") + 1).c_str(),
             static_cast<unsigned long long>(place - reinterpret_cast<DWORD64>(module)));
    return text;
}

}  // namespace

std::string pce_TellThreads() {
    std::vector<DWORD> threads;
    const HANDLE all = CreateToolhelp32Snapshot(TH32CS_SNAPTHREAD, 0);
    THREADENTRY32 entry = {};
    entry.dwSize = sizeof(entry);
    for (BOOL isThere = Thread32First(all, &entry); isThere; isThere = Thread32Next(all, &entry)) {
        if (entry.th32OwnerProcessID == GetCurrentProcessId() && entry.th32ThreadID != GetCurrentThreadId()) {
            threads.push_back(entry.th32ThreadID);
        }
    }
    CloseHandle(all);
    std::string text;
    for (const DWORD id : threads) {
        const HANDLE thread = OpenThread(THREAD_SUSPEND_RESUME | THREAD_GET_CONTEXT | THREAD_QUERY_LIMITED_INFORMATION, FALSE, id);
        if (thread == nullptr) {
            continue;
        }
        DWORD64 places[DEPTH];
        int count = 0;
        alignas(16) CONTEXT context = {};
        context.ContextFlags = CONTEXT_FULL;
        if (SuspendThread(thread) != static_cast<DWORD>(-1)) {
            if (GetThreadContext(thread, &context)) {
                count = Follow(context, places);
            }
            ResumeThread(thread);
        }
        CloseHandle(thread);
        text += "thread " + std::to_string(id) + ":";
        for (int i = 0; i < count; i++) {
            text += GetPlaceName(places[i]);
        }
        text += "\n";
    }
    return text;
}

#else

// The other systems give no thread's place to another one without a debugger.
std::string pce_TellThreads() { return "(not known on this system)\n"; }

#endif
