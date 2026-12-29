// Writes a small dump of the process when the game crashes, for the debugger (tools/watch.sh opens it).
#include <stdio.h>

#include <new>
#include <stdlib.h>

#include "crash.h"

/** More to say about a crash, for who can: the story test names the game's scripts that run. */
void (*pce_DescribeCrash)() = nullptr;

#if defined(_WIN32)
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <dbghelp.h>
#include <signal.h>

#include <exception>

namespace {

typedef BOOL(WINAPI* WriteDump)(HANDLE, DWORD, HANDLE, MINIDUMP_TYPE, PMINIDUMP_EXCEPTION_INFORMATION,
                                PMINIDUMP_USER_STREAM_INFORMATION, PMINIDUMP_CALLBACK_INFORMATION);
WriteDump s_WriteDump;
wchar_t s_Path[1024] = L"crash.dmp";

/** The dump of the thread that `exception` tells of, for the first who asks. */
void WriteDumpOnce(EXCEPTION_POINTERS* exception) {
    static LONG s_IsWritten = 0;
    if (InterlockedExchange(&s_IsWritten, 1) != 0) {
        return;
    }
    if (pce_DescribeCrash != nullptr) {
        pce_DescribeCrash();
    }
    fflush(stderr);
    HANDLE file = CreateFileW(s_Path, GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, 0, nullptr);
    if (file != INVALID_HANDLE_VALUE && s_WriteDump != nullptr) {
        MINIDUMP_EXCEPTION_INFORMATION information = {GetCurrentThreadId(), exception, FALSE};
        const int type = MiniDumpWithIndirectlyReferencedMemory | MiniDumpWithThreadInfo | MiniDumpWithDataSegs;
        s_WriteDump(GetCurrentProcess(), GetCurrentProcessId(), file, static_cast<MINIDUMP_TYPE>(type), &information,
                    nullptr, nullptr);
        CloseHandle(file);
    }
}

/**
 * A program that ends itself (abort, an error that nobody catches, a wrong argument for the C library) raises no exception that a
 * handler could see: the system only gets the code c0000409. So it is told here, with the thread's place as in a crash.
 */
void OnEnd(const char* why) {
    fprintf(stderr, "Crash: the program ends itself: %s, from", why);
    void* from[24];
    const USHORT count = CaptureStackBackTrace(1, 24, from, nullptr);
    for (USHORT i = 0; i < count; i++) {
        fprintf(stderr, " %p", from[i]);
    }
    fprintf(stderr, "\n");
    CONTEXT context = {};
    RtlCaptureContext(&context);
    EXCEPTION_RECORD record = {};
    record.ExceptionCode = 0xc0000409;
    record.ExceptionAddress = count > 0 ? from[0] : nullptr;
    EXCEPTION_POINTERS pointers = {&record, &context};
    WriteDumpOnce(&pointers);
}

void OnAbort(int) {
    // (after an error that nobody caught it is still the current one)
    std::string why = "abort";
    try {
        if (const std::exception_ptr error = std::current_exception()) {
            std::rethrow_exception(error);
        }
    } catch (const std::exception& error) {
        why = std::string("uncaught error, ") + error.what();
    } catch (...) {
        why = "uncaught error of an unknown kind";
    }
    OnEnd(why.c_str());
}

void OnBadArgument(const wchar_t*, const wchar_t*, const wchar_t*, unsigned, uintptr_t) {
    OnEnd("a wrong argument for the C library");
    _exit(3);
}

/** No room is left for `new`: said in the log first, for the report; then as before, an error that ends the program unless somebody catches it. */
void OnNoMemory() {
    std::set_new_handler(nullptr);
    fprintf(stderr, "Out of memory\n");
}

LONG WINAPI OnCrash(EXCEPTION_POINTERS* exception) {
    // Seen before any other handler: a driver or a library may have put its own at the end of the line.
    const DWORD code = exception->ExceptionRecord->ExceptionCode;
    static LONG s_IsDone = 0;
    if ((code != EXCEPTION_ACCESS_VIOLATION && code != EXCEPTION_ILLEGAL_INSTRUCTION && code != EXCEPTION_STACK_OVERFLOW &&
         code != EXCEPTION_INT_DIVIDE_BY_ZERO) || InterlockedExchange(&s_IsDone, 1) != 0) {
        return EXCEPTION_CONTINUE_SEARCH;
    }
    fprintf(stderr, "Crash: exception %08lx at %p\n", exception->ExceptionRecord->ExceptionCode,
            exception->ExceptionRecord->ExceptionAddress);
    WriteDumpOnce(exception);
    return EXCEPTION_CONTINUE_SEARCH;
}

struct Handler {
    Handler() {
        if (HMODULE library = LoadLibraryW(L"dbghelp.dll")) {
            s_WriteDump = reinterpret_cast<WriteDump>(reinterpret_cast<void*>(GetProcAddress(library, "MiniDumpWriteDump")));
        }
        AddVectoredExceptionHandler(1, OnCrash);
        signal(SIGABRT, OnAbort);
        std::set_new_handler(OnNoMemory);
        _set_invalid_parameter_handler(OnBadArgument);
    }
} s_Handler;

}  // namespace

namespace pce {
namespace host {
void SetDumpPath(const std::string& path) { MultiByteToWideChar(CP_UTF8, 0, path.c_str(), -1, s_Path, 1024); }
}  // namespace host
}  // namespace pce

#else

#include <signal.h>
#include <string.h>
#include <unistd.h>
#if !defined(__ANDROID__)
#include <execinfo.h>
#else
#include <dlfcn.h>
#include <stdint.h>
#include <ucontext.h>
#include <unwind.h>
#endif

namespace {

char s_DumpPath[1024] = "crash.log";
volatile sig_atomic_t s_InCrash = 0;

#if defined(__ANDROID__)
struct sigaction s_Before[NSIG];  // Android's own, which writes the system's report

/** One place of the code as its library and how far into it: what llvm-symbolizer takes with the library's symbols. */
void PrintPlace(uintptr_t pc) {
    Dl_info info = {};
    if (dladdr(reinterpret_cast<void*>(pc), &info) != 0 && info.dli_fname != nullptr) {
        const char* const name = strrchr(info.dli_fname, '/');
        fprintf(stderr, "  %s+0x%llx %s\n", name != nullptr ? name + 1 : info.dli_fname,
                static_cast<unsigned long long>(pc - reinterpret_cast<uintptr_t>(info.dli_fbase)), info.dli_sname != nullptr ? info.dli_sname : "");
    } else {
        fprintf(stderr, "  0x%llx\n", static_cast<unsigned long long>(pc));
    }
}

_Unwind_Reason_Code OnFrame(_Unwind_Context* context, void* count) {
    PrintPlace(_Unwind_GetIP(context));
    return ++*static_cast<int*>(count) < 48 ? _URC_NO_REASON : _URC_END_OF_STACK;
}
#endif

void OnSignal(int sig, siginfo_t* info, [[maybe_unused]] void* context) {
    if (s_InCrash) {
        _exit(128 + sig);
    }
    s_InCrash = 1;
    fprintf(stderr, "Crash: signal %d at %p\n", sig, info != nullptr ? info->si_addr : nullptr);
    if (pce_DescribeCrash != nullptr) {
        pce_DescribeCrash();
    }
#if !defined(__ANDROID__)
    void* frames[64];
    int count = backtrace(frames, 64);
    backtrace_symbols_fd(frames, count, STDERR_FILENO);
#else
#if defined(__aarch64__)
    const mcontext_t& machine = static_cast<ucontext_t*>(context)->uc_mcontext;
    PrintPlace(machine.pc);
    PrintPlace(machine.regs[30]);
#endif
    fflush(stderr);  // (looking for the callers may fail)
    int count = 0;
    _Unwind_Backtrace(OnFrame, &count);
#endif
    fflush(stderr);
#if defined(__ANDROID__)
    if (sig > 0 && sig < NSIG && s_Before[sig].sa_sigaction != nullptr) {
        sigaction(sig, &s_Before[sig], nullptr);
        raise(sig);
        return;
    }
#endif
    signal(sig, SIG_DFL);
    raise(sig);
}

struct PosixCrashHandler {
    PosixCrashHandler() {
        struct sigaction sa = {};
        sa.sa_sigaction = OnSignal;
        sa.sa_flags = SA_SIGINFO | SA_RESETHAND;
        sigemptyset(&sa.sa_mask);
        for (const int sig : {SIGSEGV, SIGILL, SIGBUS, SIGFPE, SIGABRT, SIGTRAP}) {
#if defined(__ANDROID__)
            sigaction(sig, &sa, &s_Before[sig]);
#else
            sigaction(sig, &sa, nullptr);
#endif
        }
    }
} s_PosixCrashHandler;

}  // namespace

namespace pce {
namespace host {
void SetDumpPath(const std::string& path) {
    strncpy(s_DumpPath, path.c_str(), sizeof(s_DumpPath) - 1);
    s_DumpPath[sizeof(s_DumpPath) - 1] = '\0';
}
}  // namespace host
}  // namespace pce

#endif
