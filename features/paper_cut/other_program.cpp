// How Paper Cut is found: by the program that its invite links open on Windows, by its app's name on a Mac and on Android, by
// who takes its links on Linux and on an iPhone. Nothing is searched for on the disk.
#include "shared/windows_headers.h"  // before SDL, which brings the processor's own instructions

#include "other_program.h"

#ifdef __APPLE__
#include <TargetConditionals.h>
#endif

#include <SDL3/SDL.h>
#include <stdio.h>

#if defined(_WIN32)
#include <shellapi.h>

#include <filesystem>
#include <string>
#elif defined(__ANDROID__)
extern "C" int pceAndroidHasPaperCut(void);  // (android.cpp)
extern "C" int pceAndroidOpenPaperCut(void);
#elif defined(__APPLE__) && TARGET_OS_IPHONE
extern "C" int pceIosCanOpen(const char* address);  // (port/ios/paper_cut/ios_app.m)
#elif defined(__APPLE__)
#include <CoreServices/CoreServices.h>
#else
#include <atomic>
#include <string>
#include <thread>
#endif

namespace pce {
namespace paper_cut {
namespace {

#if defined(_WIN32)

const wchar_t LINKS[] = L"Software\\Classes\\papercut";

/** The program that opens papercut:// links; empty when there is none. */
std::filesystem::path GetLinkProgram() {
    wchar_t command[2048];
    DWORD size = sizeof(command);
    const std::wstring key = std::wstring(LINKS) + L"\\shell\\open\\command";
    if (RegGetValueW(HKEY_CURRENT_USER, key.c_str(), nullptr, RRF_RT_REG_SZ, nullptr, command, &size) != ERROR_SUCCESS || command[0] != L'"') {
        return {};
    }
    const std::wstring text = command + 1;  // "C:\...\ttyd-us.exe" "%1"
    const size_t end = text.find(L'"');
    return end == std::wstring::npos ? std::filesystem::path() : std::filesystem::path(text.substr(0, end));
}

std::filesystem::path GetThisProgram() {
    wchar_t program[2048];
    const DWORD length = GetModuleFileNameW(nullptr, program, 2048);
    return length > 0 && length < 2048 ? std::filesystem::path(program) : std::filesystem::path();
}

/** What the player starts; empty when it isn't here (any more). */
std::filesystem::path FindProgram() {
    const std::filesystem::path linked = GetLinkProgram();
    std::error_code error;
    if (linked.empty() || linked == GetThisProgram() || !std::filesystem::is_regular_file(linked, error)) {
        return {};
    }
    // (another copy of Encore 0.1.0 may have the links)
    if (linked.filename().wstring().find(L"Encore") != std::wstring::npos || linked.filename().wstring().find(L"encore") != std::wstring::npos) {
        return {};
    }
    // The links open the game's own program; what the player starts lies beside it.
    const std::filesystem::path start = linked.parent_path() / L"Paper Cut.exe";
    return std::filesystem::is_regular_file(start, error) ? start : linked;
}

bool Find() { return !FindProgram().empty(); }

bool Open() {
    const std::filesystem::path program = FindProgram();
    if (program.empty()) {
        return false;
    }
    // What this program has set for itself, such as its relay, isn't Paper Cut's.
    std::wstring variables;
    wchar_t* const all = GetEnvironmentStringsW();
    for (const wchar_t* one = all; one != nullptr && *one != 0; one += wcslen(one) + 1) {
        if (wcsncmp(one, L"TTYD_", 5) != 0 && wcsncmp(one, L"PCE_", 4) != 0) {
            variables.append(one, wcslen(one) + 1);
        }
    }
    FreeEnvironmentStringsW(all);
    variables.push_back(0);
    std::wstring line = L"\"" + program.wstring() + L"\"";
    STARTUPINFOW start = {};
    start.cb = sizeof(start);
    PROCESS_INFORMATION process = {};
    if (!CreateProcessW(program.c_str(), &line[0], nullptr, nullptr, FALSE, CREATE_UNICODE_ENVIRONMENT | CREATE_NO_WINDOW, &variables[0],
                        program.parent_path().c_str(), &start, &process)) {
        return false;
    }
    CloseHandle(process.hThread);
    CloseHandle(process.hProcess);
    return true;
}

#elif defined(__ANDROID__)

bool Find() { return pceAndroidHasPaperCut() != 0; }
bool Open() { return pceAndroidOpenPaperCut() != 0; }

#elif defined(__APPLE__) && TARGET_OS_IPHONE

bool Find() { return pceIosCanOpen("papercut://") != 0; }
bool Open() { return SDL_OpenURL("papercut://"); }

#elif defined(__APPLE__)

/** The app's place, to be released; nullptr when it isn't here. */
CFURLRef FindApp() {
    CFArrayRef const apps = LSCopyApplicationURLsForBundleIdentifier(CFSTR("org.ttyd-port.ttyd-us"), nullptr);
    CFURLRef app = nullptr;
    if (apps != nullptr) {
        if (CFArrayGetCount(apps) > 0) {
            app = static_cast<CFURLRef>(CFRetain(CFArrayGetValueAtIndex(apps, 0)));
        }
        CFRelease(apps);
    }
    return app;
}

bool Find() {
    CFURLRef const app = FindApp();
    if (app == nullptr) {
        return false;
    }
    CFRelease(app);
    return true;
}

bool Open() {
    CFURLRef const app = FindApp();
    if (app == nullptr) {
        return false;
    }
    const bool isOpen = LSOpenCFURLRef(app, nullptr) == noErr;
    CFRelease(app);
    return isOpen;
}

#else

/** Asked of the desktop once, on a thread: it starts a program for the answer. An unpacked folder is known to nobody. */
bool Find() {
    static std::atomic<bool> s_IsHere{false};
    static const bool s_IsAsked = [] {
        std::thread([] {
            std::string answer;
            if (FILE* const query = popen("xdg-mime query default x-scheme-handler/papercut 2>/dev/null", "r")) {
                char part[256];
                while (fgets(part, sizeof(part), query) != nullptr) {
                    answer += part;
                }
                pclose(query);
            }
            // (Encore 0.1.0 may have the links)
            s_IsHere = answer.find(".desktop") != std::string::npos && answer.find("ncore") == std::string::npos;
        }).detach();
        return true;
    }();
    return s_IsAsked && s_IsHere;
}
bool Open() { return SDL_OpenURL("papercut://"); }

#endif

}  // namespace

bool HasPaperCut() {
    static bool s_IsHere = false;
    static Uint64 s_NextAt = 0;
    const Uint64 now = SDL_GetTicks();
    if (now >= s_NextAt) {
        s_IsHere = Find();
        s_NextAt = now + 3000;
    }
    return s_IsHere;
}

bool OpenPaperCut() {
    const bool isOpen = Open();
    fprintf(stderr, "[launcher] Paper Cut: %s\n", isOpen ? "started" : "it couldn't be started");
    return isOpen;
}

void ReturnPaperCutLinks() {
#if defined(_WIN32)
    const std::filesystem::path linked = GetLinkProgram();
    if (!linked.empty() && linked == GetThisProgram()) {
        RegDeleteTreeW(HKEY_CURRENT_USER, LINKS);
    }
#endif
}

}  // namespace paper_cut
}  // namespace pce
