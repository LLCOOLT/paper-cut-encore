#include "pcc/scrub.h"

#include <ctype.h>
#include <stdlib.h>

#include <filesystem>

namespace pcc {
namespace {

std::string GetVariable(const char* name) {
#if defined(_WIN32)
    const wchar_t* value = _wgetenv(std::filesystem::path(name).c_str());
    return value != nullptr ? std::filesystem::path(value).u8string() : "";
#else
    const char* value = getenv(name);
    return value != nullptr ? value : "";
#endif
}

bool IsWord(char c) { return isalnum(static_cast<unsigned char>(c)) != 0 || c == '_' || (c & 0x80) != 0; }

bool Matches(const std::string& text, size_t at, const std::string& name, size_t* end) {
    for (const char c : name) {
        if (at >= text.size()) {
            return false;
        }
        if (c == '/' || c == '\\') {
            if (text[at] != '/' && text[at] != '\\') {
                return false;
            }
            at += at + 1 < text.size() && text[at] == '\\' && text[at + 1] == '\\' ? 2 : 1;
        } else if (tolower(static_cast<unsigned char>(text[at])) == tolower(static_cast<unsigned char>(c))) {
            at++;
        } else {
            return false;
        }
    }
    *end = at;
    return true;
}

void Replace(std::string* text, const std::string& name, const std::string& with) {
    if (name.size() < 2) {
        return;
    }
    std::string result;
    for (size_t at = 0; at < text->size();) {
        size_t end;
        if ((at == 0 || !IsWord((*text)[at - 1])) && Matches(*text, at, name, &end) && (end == text->size() || !IsWord((*text)[end]))) {
            result += with;
            at = end;
        } else {
            result += (*text)[at++];
        }
    }
    text->swap(result);
}

void ReplaceAddresses(std::string* text) {
    std::string result;
    for (size_t at = 0; at < text->size();) {
        size_t end = at;
        int parts = 0;
        if (at == 0 || (!IsWord((*text)[at - 1]) && (*text)[at - 1] != '.')) {
            while (parts < 4) {
                int value = 0, digits = 0;
                while (end < text->size() && isdigit(static_cast<unsigned char>((*text)[end])) && digits < 4) {
                    value = value * 10 + ((*text)[end++] - '0');
                    digits++;
                }
                if (digits == 0 || digits > 3 || value > 255) {
                    break;
                }
                if (++parts < 4 && (end >= text->size() || (*text)[end++] != '.')) {
                    break;
                }
            }
        }
        if (parts == 4 && (end == text->size() || !IsWord((*text)[end]))) {
            result += "(address)";
            at = end;
        } else {
            result += (*text)[at++];
        }
    }
    text->swap(result);
}

}  // namespace

std::string ScrubReportText(std::string text) {
    for (const char* name : {"USERPROFILE", "HOME"}) {
        Replace(&text, GetVariable(name), "(home)");
    }
    for (const char* name : {"USERNAME", "USER"}) {
        Replace(&text, GetVariable(name), "(name)");
    }
    Replace(&text, GetVariable("COMPUTERNAME"), "(computer)");
    ReplaceAddresses(&text);
    return text;
}

}  // namespace pcc
