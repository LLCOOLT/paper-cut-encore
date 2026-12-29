#include "pcc/settings_codec.h"

#include <ctype.h>
#include <string.h>

namespace pcc {
namespace settings {
namespace {

constexpr char B64[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789-_";

std::string Trim(const std::string& s) {
    size_t a = 0;
    while (a < s.size() && isspace(static_cast<unsigned char>(s[a]))) {
        a++;
    }
    size_t b = s.size();
    while (b > a && isspace(static_cast<unsigned char>(s[b - 1]))) {
        b--;
    }
    return s.substr(a, b - a);
}

}  // namespace

std::string Base64UrlEncode(const std::string& input) {
    std::string out;
    out.reserve((input.size() * 4 + 2) / 3);
    unsigned v = 0;
    int bits = 0;
    for (unsigned char c : input) {
        v = (v << 8) | c;
        bits += 8;
        while (bits >= 6) {
            out += B64[(v >> (bits - 6)) & 63];
            bits -= 6;
        }
    }
    if (bits > 0) {
        out += B64[(v << (6 - bits)) & 63];
    }
    return out;
}

bool Base64UrlDecode(const std::string& input, std::string& output) {
    output.clear();
    unsigned v = 0;
    int bits = 0;
    for (char c : input) {
        if (c == '=') {
            break;
        }
        const char* at = strchr(B64, c);
        if (at == nullptr || c == '\0') {
            return false;
        }
        v = (v << 6) | unsigned(at - B64);
        bits += 6;
        if (bits >= 8) {
            bits -= 8;
            output += static_cast<char>((v >> bits) & 0xFF);
        }
    }
    return true;
}

std::string EncodeSetupCode(const std::map<std::string, std::string>& values, const char* prefix, const char* suffix) {
    std::string payload;
    bool first = true;
    for (const auto& pair : values) {
        if (!first) {
            payload += ';';
        }
        first = false;
        payload += pair.first + '=' + pair.second;
    }
    return std::string(prefix != nullptr ? prefix : PRESET_PREFIX) + Base64UrlEncode(payload) + (suffix != nullptr ? suffix : "");
}

bool DecodeSetupCode(const std::string& code, std::map<std::string, std::string>& outValues, const char* prefix) {
    outValues.clear();
    std::string compact;
    compact.reserve(code.size());
    for (char c : code) {
        if (strchr(" \t\r\n", c) == nullptr) {
            compact += c;
        }
    }
    const char* pfx = prefix != nullptr ? prefix : PRESET_PREFIX;
    const size_t prefixLen = strlen(pfx);
    const size_t begin = compact.find(pfx);
    if (begin == std::string::npos) {
        return false;
    }
    // Decode up to the first non-base64url character (e.g. trailing '.').
    std::string encoded;
    for (size_t i = begin + prefixLen; i < compact.size() && strchr(B64, compact[i]) != nullptr; i++) {
        encoded += compact[i];
    }
    std::string payload;
    if (!Base64UrlDecode(encoded, payload)) {
        return false;
    }
    size_t at = 0;
    while (at <= payload.size()) {
        size_t end = payload.find(';', at);
        if (end == std::string::npos) {
            end = payload.size();
        }
        if (end > at) {
            const std::string entry = payload.substr(at, end - at);
            const size_t eq = entry.find('=');
            if (eq == std::string::npos || eq == 0) {
                return false;
            }
            outValues[entry.substr(0, eq)] = entry.substr(eq + 1);
        }
        if (end == payload.size()) {
            break;
        }
        at = end + 1;
    }
    return true;
}

std::string FormatSettingsText(const std::map<std::string, std::string>& values) {
    std::string out;
    for (const auto& pair : values) {
        out += pair.first + "=" + pair.second + "\n";
    }
    return out;
}

std::map<std::string, std::string> ParseSettingsText(const std::string& text) {
    std::map<std::string, std::string> out;
    size_t at = 0;
    while (at < text.size()) {
        size_t end = text.find('\n', at);
        if (end == std::string::npos) {
            end = text.size();
        }
        std::string line = Trim(text.substr(at, end - at));
        at = end + 1;
        if (line.empty() || line[0] == '#') {
            continue;
        }
        const size_t eq = line.find('=');
        if (eq != std::string::npos && eq > 0) {
            out[Trim(line.substr(0, eq))] = Trim(line.substr(eq + 1));
        }
    }
    return out;
}

std::vector<std::string> DiffFromDefaults(const std::map<std::string, std::string>& current,
                                          const std::map<std::string, std::string>& defaults) {
    std::vector<std::string> changed;
    for (const auto& pair : current) {
        const auto it = defaults.find(pair.first);
        if (it == defaults.end() || it->second != pair.second) {
            changed.push_back(pair.first);
        }
    }
    return changed;
}

}  // namespace settings
}  // namespace pcc
