#include "codes.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <algorithm>

#include "pce/testing.h"
#include "tools.h"

#ifdef _WIN32
// The compiler's own names of these are macros here, which Windows' header doesn't expect.
#undef __crc32b
#undef __crc32h
#undef __crc32w
#undef __crc32d
#undef __crc32cb
#undef __crc32ch
#undef __crc32cw
#undef __crc32cd
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#elif defined(PCE_USE_SDL3)
#include <SDL3/SDL_clipboard.h>
#include <SDL3/SDL_stdinc.h>
#endif

namespace pce {
namespace tools {
namespace {

const char LETTERS[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789-_";

}  // namespace

std::string MakeCode(const char* prefix, const std::string& body) {
    std::string code = prefix;
    unsigned value = 0;
    int bits = 0;
    for (unsigned char c : body) {
        value = (value << 8) | c;
        for (bits += 8; bits >= 6; bits -= 6) {
            code += LETTERS[(value >> (bits - 6)) & 63];
        }
    }
    if (bits > 0) {
        code += LETTERS[(value << (6 - bits)) & 63];
    }
    return code;
}

bool ReadCode(const char* prefix, const std::string& text, std::string* body) {
    std::string code;
    std::copy_if(text.begin(), text.end(), std::back_inserter(code), [](char c) { return strchr(" \n\r\t", c) == nullptr; });
    const size_t start = code.find(prefix);
    if (start == std::string::npos) {
        return false;
    }
    body->clear();
    unsigned value = 0;
    int bits = 0;
    for (size_t i = start + strlen(prefix); i < code.size(); i++) {
        const char* letter = strchr(LETTERS, code[i]);
        if (letter == nullptr || *letter == '\0') {
            break;
        }
        value = (value << 6) | static_cast<unsigned>(letter - LETTERS);
        bits += 6;
        if (bits >= 8) {
            bits -= 8;
            *body += static_cast<char>((value >> bits) & 0xff);
        }
    }
    return !body->empty();
}

bool ReadValues(const std::string& text, CodeValues* values) {
    values->clear();
    for (size_t start = 0; start < text.size();) {
        const size_t end = std::min(text.find(';', start), text.size());
        const size_t equals = text.find('=', start);
        if (equals == std::string::npos || equals >= end) {
            return false;
        }
        values->push_back({text.substr(start, equals - start), text.substr(equals + 1, end - equals - 1)});
        start = end + 1;
    }
    return true;
}

std::string EscapeValue(const std::string& text) {
    std::string result;
    for (unsigned char c : text) {
        if (c == ';' || c == '=' || c == '%' || c < ' ') {
            char code[4];
            snprintf(code, sizeof(code), "%%%02X", c);
            result += code;
        } else {
            result += static_cast<char>(c);
        }
    }
    return result;
}

std::string UnescapeValue(const std::string& text) {
    std::string result;
    for (size_t i = 0; i < text.size(); i++) {
        char c = text[i];
        if (c == '%' && i + 2 < text.size()) {
            c = static_cast<char>(strtol(text.substr(i + 1, 2).c_str(), nullptr, 16));
            i += 2;
        }
        if (c != '<' && c != '>' && (static_cast<unsigned char>(c) >= ' ' || c == '\n')) {
            result += c;
        }
    }
    return result;
}

std::string PasteText() {
    if (const std::string* test = testing::GetClipboard()) {
        return *test;
    }
#ifdef _WIN32
    std::string text;
    if (!OpenClipboard(nullptr)) {
        return text;
    }
    if (HANDLE data = GetClipboardData(CF_UNICODETEXT)) {
        if (const void* wide = GlobalLock(data)) {
            text = ToUtf8(static_cast<const char16_t*>(wide));
            GlobalUnlock(data);
        }
    }
    CloseClipboard();
    return text;
#elif defined(PCE_USE_SDL3)
    char* raw = SDL_GetClipboardText();
    std::string text = raw != nullptr ? raw : "";
    if (raw != nullptr) {
        SDL_free(raw);
    }
    return text;
#else
    return "";
#endif
}

bool CopyText(const std::string& text) {
    if (std::string* test = testing::GetClipboard()) {
        *test = text;
        return true;
    }
#ifdef _WIN32
    // Codes are plain letters.
    const std::u16string wide(text.begin(), text.end());
    const size_t size = (wide.size() + 1) * sizeof(char16_t);
    HGLOBAL data = GlobalAlloc(GMEM_MOVEABLE, size);
    if (data == nullptr) {
        return false;
    }
    memcpy(GlobalLock(data), wide.c_str(), size);
    GlobalUnlock(data);
    bool isCopied = false;
    if (OpenClipboard(nullptr)) {
        EmptyClipboard();
        isCopied = SetClipboardData(CF_UNICODETEXT, data) != nullptr;
        CloseClipboard();
    }
    if (!isCopied) {
        GlobalFree(data);
    }
    return isCopied;
#elif defined(PCE_USE_SDL3)
    return SDL_SetClipboardText(text.c_str());
#else
    return false;
#endif
}

bool AskNumber(const char* label, int minimum, int maximum, int* number) {
    std::string typed;
    if (!AskText(GetText(label), 6, &typed)) {
        return false;
    }
    char* end = nullptr;
    const long value = strtol(typed.c_str(), &end, 10);
    if (end == typed.c_str()) {
        return false;
    }
    *number = static_cast<int>(std::min<long>(std::max<long>(value, minimum), maximum));
    return true;
}

}  // namespace tools
}  // namespace pce
