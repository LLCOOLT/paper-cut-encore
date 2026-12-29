#include "pcc/path.h"

#include <string.h>

namespace pcc {
namespace {

/** A name Windows opens a device by, whatever follows its first dot: CON, PRN, AUX, NUL, CONIN$, CONOUT$, COM0-9 and
 *  LPT0-9 (and with a raised 1, 2 or 3). */
bool IsDevice(const std::string& part) {
    std::string stem = part.substr(0, part.find_first_of(".:"));
    while (!stem.empty() && stem.back() == ' ') {
        stem.pop_back();
    }
    for (char& c : stem) {
        if (c >= 'A' && c <= 'Z') {
            c = char(c + 32);
        }
    }
    for (const char* name : {"con", "prn", "aux", "nul", "conin$", "conout$"}) {
        if (stem == name) {
            return true;
        }
    }
    if (stem.compare(0, 3, "com") != 0 && stem.compare(0, 3, "lpt") != 0) {
        return false;
    }
    const std::string number = stem.substr(3);
    return (number.size() == 1 && number[0] >= '0' && number[0] <= '9') || number == "\xC2\xB9" || number == "\xC2\xB2" ||
           number == "\xC2\xB3";
}

/** The part of the path that starts at `at`. */
std::string GetPart(const std::string& path, size_t at, const char* separators) {
    const size_t end = path.find_first_of(separators, at);
    return path.substr(at, end == std::string::npos ? end : end - at);
}

// path without its trailing separators (a root, "/" or "C:/", keeps its own)
std::string TrimTrailing(std::string path) {
    while (path.size() > 1 && IsSeparator(path.back()) && path[path.size() - 2] != ':') {
        path.pop_back();
    }
    return path;
}

}  // namespace

bool IsPathInside(const std::string& path) {
    if (path.empty() || IsSeparator(path[0])) {
        return false;
    }
    for (size_t at = 0; at <= path.size();) {
        const std::string part = GetPart(path, at, "/\\");
        size_t dots = 0, other = 0;
        for (const char c : part) {
            if ((unsigned char)c < 0x20 || c == ':') {
                return false;
            }
            dots += c == '.';
            other += c != '.' && c != ' ';
        }
        if ((other == 0 && dots > 1) || IsDevice(part)) {
            return false;
        }
        at += part.size() + 1;
    }
    return true;
}

bool IsPathPlain(const std::string& path) {
    if (!IsPathInside(path)) {
        return false;
    }
    for (size_t at = 0; at <= path.size();) {
        const std::string part = GetPart(path, at, "/");
        if (part.empty() || part.back() == '.' || part.back() == ' ' ||
            part.find_first_of("\\*?\"<>|") != std::string::npos) {
            return false;
        }
        at += part.size() + 1;
    }
    return true;
}

bool IsSeparator(char c) { return c == '/' || c == '\\'; }

std::string JoinPath(const std::string& folder, const std::string& name) {
    size_t from = 0;
    while (from < name.size() && IsSeparator(name[from])) {
        from++;
    }
    if (folder.empty()) {
        return name.substr(from);
    }
    std::string out = TrimTrailing(folder);
    if (!IsSeparator(out.back())) {
        out += '/';
    }
    return out + name.substr(from);
}

}  // namespace pcc
