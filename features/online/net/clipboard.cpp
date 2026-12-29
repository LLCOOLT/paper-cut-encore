// The system's clipboard as text, for codes, invite links and diagnostics.
#include "../online.h"
#include "pce/testing.h"
#include "windows_headers.h"
#if !defined(_WIN32) && defined(PCE_USE_SDL3)
#include <SDL3/SDL_clipboard.h>
#include <SDL3/SDL_stdinc.h>
#endif

namespace pce {
namespace online {

bool CopyText(const std::string& text) {
    if (std::string* test = testing::GetClipboard()) {
        *test = text;
        return true;
    }
#ifdef _WIN32
    const int size = MultiByteToWideChar(CP_UTF8, 0, text.c_str(), -1, nullptr, 0);
    if (size <= 0 || !OpenClipboard(nullptr)) {
        return false;
    }
    EmptyClipboard();
    HGLOBAL memory = GlobalAlloc(GMEM_MOVEABLE, size * sizeof(wchar_t));
    bool isDone = false;
    if (memory != nullptr) {
        MultiByteToWideChar(CP_UTF8, 0, text.c_str(), -1, static_cast<wchar_t*>(GlobalLock(memory)), size);
        GlobalUnlock(memory);
        isDone = SetClipboardData(CF_UNICODETEXT, memory) != nullptr;  // the memory is the system's then
        if (!isDone) {
            GlobalFree(memory);
        }
    }
    CloseClipboard();
    return isDone;
#elif defined(PCE_USE_SDL3)
    return SDL_SetClipboardText(text.c_str());
#else
    return false;
#endif
}

bool PasteText(std::string* text) {
    if (const std::string* test = testing::GetClipboard()) {
        *text = *test;
        return true;
    }
#ifdef _WIN32
    if (!OpenClipboard(nullptr)) {
        return false;
    }
    HANDLE memory = GetClipboardData(CF_UNICODETEXT);
    const wchar_t* wide = memory != nullptr ? static_cast<const wchar_t*>(GlobalLock(memory)) : nullptr;
    if (wide != nullptr) {
        const int size = WideCharToMultiByte(CP_UTF8, 0, wide, -1, nullptr, 0, nullptr, nullptr);
        text->assign(size > 0 ? size : 1, '\0');
        WideCharToMultiByte(CP_UTF8, 0, wide, -1, &(*text)[0], size, nullptr, nullptr);
        text->resize(strlen(text->c_str()));
        GlobalUnlock(memory);
    }
    CloseClipboard();
    return wide != nullptr;
#elif defined(PCE_USE_SDL3)
    char* raw = SDL_GetClipboardText();
    if (raw == nullptr) {
        return false;
    }
    *text = raw;
    SDL_free(raw);
    return true;
#else
    return false;
#endif
}

}  // namespace online
}  // namespace pce
