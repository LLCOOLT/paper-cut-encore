#include "clipboard.h"

#include <string.h>

#include "pce/testing.h"

#ifdef _WIN32
// The few functions needed, declared here: the names of windows.h clash with the game's.
extern "C" {
__declspec(dllimport) int __stdcall OpenClipboard(void* window);
__declspec(dllimport) int __stdcall CloseClipboard();
__declspec(dllimport) int __stdcall EmptyClipboard();
__declspec(dllimport) void* __stdcall GetClipboardData(unsigned format);
__declspec(dllimport) void* __stdcall SetClipboardData(unsigned format, void* data);
__declspec(dllimport) void* __stdcall GlobalAlloc(unsigned flags, size_t size);
__declspec(dllimport) void* __stdcall GlobalFree(void* data);
__declspec(dllimport) void* __stdcall GlobalLock(void* data);
__declspec(dllimport) int __stdcall GlobalUnlock(void* data);
__declspec(dllimport) size_t __stdcall GlobalSize(void* data);
}
#elif defined(PCE_USE_SDL3)
#include <SDL3/SDL_clipboard.h>
#include <SDL3/SDL_stdinc.h>
#endif

namespace pce {
namespace randomizer {

#ifdef _WIN32

// Plain text: everything that is copied here is ASCII.
const unsigned FORMAT_TEXT = 1;
const unsigned MOVEABLE = 2;

bool ReadClipboard(std::string* text) {
    if (const std::string* test = testing::GetClipboard()) {
        *text = *test;
        return true;
    }
    if (!OpenClipboard(nullptr)) {
        return false;
    }
    void* data = GetClipboardData(FORMAT_TEXT);
    const char* chars = data != nullptr ? static_cast<const char*>(GlobalLock(data)) : nullptr;
    if (chars != nullptr) {
        // Another program wrote it, so its end may be missing.
        text->assign(chars, strnlen(chars, GlobalSize(data)));
        GlobalUnlock(data);
    }
    CloseClipboard();
    return chars != nullptr;
}

bool WriteClipboard(const std::string& text) {
    if (std::string* test = testing::GetClipboard()) {
        *test = text;
        return true;
    }
    void* data = GlobalAlloc(MOVEABLE, text.size() + 1);
    if (data == nullptr) {
        return false;
    }
    void* chars = GlobalLock(data);
    if (chars == nullptr) {
        GlobalFree(data);
        return false;
    }
    memcpy(chars, text.c_str(), text.size() + 1);
    GlobalUnlock(data);
    bool isGood = false;
    if (OpenClipboard(nullptr)) {
        EmptyClipboard();
        isGood = SetClipboardData(FORMAT_TEXT, data) != nullptr;
        CloseClipboard();
    }
    if (!isGood) {
        GlobalFree(data);  // otherwise it is the clipboard's
    }
    return isGood;
}

#elif defined(PCE_USE_SDL3)

bool ReadClipboard(std::string* text) {
    if (const std::string* test = testing::GetClipboard()) {
        *text = *test;
        return true;
    }
    char* raw = SDL_GetClipboardText();
    if (raw == nullptr) {
        return false;
    }
    *text = raw;
    SDL_free(raw);
    return true;
}

bool WriteClipboard(const std::string& text) {
    if (std::string* test = testing::GetClipboard()) {
        *test = text;
        return true;
    }
    return SDL_SetClipboardText(text.c_str());
}

#else

bool ReadClipboard(std::string*) { return false; }
bool WriteClipboard(const std::string&) { return false; }

#endif

}  // namespace randomizer
}  // namespace pce
