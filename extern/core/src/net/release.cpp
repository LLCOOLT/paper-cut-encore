// The release list: which version is newer, and which of its files are for this system.
#include <stdlib.h>

#include <algorithm>

#include "get_file.h"
#include "pcc/json.h"
#include "pcc/lan_http.h"
#include "pcc/log.h"
#include "pcc/update.h"

namespace pcc {
namespace update {
namespace {

bool StartsWith(const std::string& text, const std::string& start) { return text.compare(0, start.size(), start) == 0; }

bool EndsWith(const std::string& text, const std::string& end) {
    return text.size() >= end.size() && text.compare(text.size() - end.size(), end.size(), end) == 0;
}

/** An address a file may come from: the program's own releases (GitHub sends them on to its storage, https only), or a
 *  test's on this computer. */
bool IsAllowed(const Program& program, const std::string& url) {
    return (!program.downloads.empty() && StartsWith(url, program.downloads)) ||
           (program.isTest && lan::IsThisComputer(url));
}

/** The version becomes part of file names: nothing but what a version has. */
bool IsPlainVersion(const std::string& version) {
    for (const char c : version) {
        const bool isPlain = (c >= '0' && c <= '9') || (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || c == '.' ||
                             c == '-' || c == '+' || c == '_';
        if (!isPlain) {
            return false;
        }
    }
    return !version.empty();
}

/** The package's name without ".zip": "NAME-1.2.3-windows-x64". */
std::string GetStem(const Program& program, const std::string& version) {
    const std::string name = GetPackageName(program, version);
    return EndsWith(name, ".zip") ? name.substr(0, name.size() - 4) : name;
}

}  // namespace

bool GetFile(const Program& program, const std::string& url, const http::Sink& sink, uint64_t maxBytes,
             http::Progress* progress, std::string* why) {
    if (program.isTest && lan::IsThisComputer(url)) {
        return lan::Get(url, sink, maxBytes, program.agent, progress, why);
    }
    http::Options options;
    options.agent = program.agent;
    return http::Get(url, sink, maxBytes, options, progress, why);
}

bool FetchText(const Program& program, const std::string& url, std::string* text, std::string* why) {
    text->clear();
    const http::Sink sink = [text](const uint8_t* data, size_t size) {
        text->append(reinterpret_cast<const char*>(data), size);
        return true;
    };
    return GetFile(program, url, sink, 1u << 20, nullptr, why);
}

bool ParseVersion(const std::string& text, int numbers[3]) {
    const char* at = text.c_str();
    if (*at == 'v' || *at == 'V') {
        at++;
    }
    std::fill(numbers, numbers + 3, 0);
    for (int i = 0; i < 3; i++) {
        if (*at < '0' || *at > '9') {
            return i > 0;
        }
        numbers[i] = atoi(at);
        while (*at >= '0' && *at <= '9') {
            at++;
        }
        if (*at != '.') {
            return *at == '\0' || *at == '-';
        }
        at++;
    }
    return true;
}

bool IsNewer(const std::string& latest, const std::string& current) {
    int a[3], b[3];
    return ParseVersion(latest, a) && ParseVersion(current, b) && std::lexicographical_compare(b, b + 3, a, a + 3);
}

std::string GetPackageName(const Program& program, const std::string& version) {
    const std::string stem = program.name + "-" + version + "-" + program.platform;
    if (StartsWith(program.platform, "android-")) {
        return stem + ".apk";
    }
    return stem + (program.platform == "ios" ? "-unsigned.ipa" : ".zip");
}

std::string GetManifestName(const Program& program, const std::string& version) {
    return GetStem(program, version) + ".manifest.json";
}

std::string GetDeltaName(const Program& program, const std::string& version, const std::string& from) {
    return GetStem(program, version) + "-from-" + from + ".zip";
}

std::string FindSum(const std::string& text, const std::string& name) {
    for (size_t at = 0; at < text.size();) {
        const size_t end = std::min(text.find('\n', at), text.size());
        std::string line = text.substr(at, end - at);
        at = end + 1;
        while (!line.empty() && (line.back() == '\r' || line.back() == ' ')) {
            line.pop_back();
        }
        if (line.size() < 66 || line.find_first_not_of("0123456789abcdefABCDEF") != 64) {
            continue;
        }
        const size_t start = line.find_first_not_of(" *", 64);
        if (start == std::string::npos || line.substr(start) != name) {
            continue;
        }
        std::string sum = line.substr(0, 64);
        for (char& c : sum) {
            c = char(c >= 'A' && c <= 'F' ? c + 32 : c);
        }
        return sum;
    }
    return std::string();
}

Found ReadRelease(const Program& program, const std::string& text, Release* release, std::string* why) {
    *release = Release();
    json::Json root;
    std::string error;
    if (!json::Parse(text, &root, &error) || root.type != json::Json::Object) {
        *why = "the release feed's answer isn't a release";
        return FOUND_ERROR;
    }
    const std::string tag = root.GetString("tag_name"), page = root.GetString("html_url");
    int numbers[3];
    const bool isNewer = program.isTest && !ParseVersion(program.version, numbers) ? ParseVersion(tag, numbers)
                                                                                   : IsNewer(tag, program.version);
    if (!isNewer || !StartsWith(page, "https://") || !IsPlainVersion(tag)) {
        *why = "the newest is " + tag + "; this is " + program.version;
        return FOUND_NONE;
    }
    release->version = tag[0] == 'v' || tag[0] == 'V' ? tag.substr(1) : tag;
    release->page = page;
    release->notes = root.GetString("body");
    const std::string package = GetPackageName(program, release->version);
    const std::string manifest = GetManifestName(program, release->version);
    const std::string delta = GetDeltaName(program, release->version, program.version);
    if (const json::Json* assets = root.Get("assets")) {
        for (const json::Json& asset : assets->items) {
            const std::string name = asset.GetString("name"), url = asset.GetString("browser_download_url");
            if (!IsAllowed(program, url)) {
                continue;
            }
            if (name == manifest) {
                release->manifestUrl = url;
            } else if (name == delta) {
                release->deltaUrl = url;
            } else if (name == package) {
                release->packageUrl = url;
            } else if (StartsWith(name, "SHA256SUMS") && EndsWith(name, ".txt")) {
                release->sumUrls.push_back(url);
            }
        }
    }
    return FOUND_NEWER;
}

Found Check(const Program& program, Release* release, std::string* why) {
    *release = Release();
    std::string text;
    if (program.isTest && !lan::IsThisComputer(program.feed)) {
        *why = "a test's release is on this computer, or nowhere";  // (never the real one by mistake)
        return FOUND_ERROR;
    }
    Found found = FOUND_ERROR;
    if (!FetchText(program, program.feed, &text, why)) {
        *why = "the release feed couldn't be reached (" + *why + ")";
    } else {
        found = ReadRelease(program, text, release, why);
    }
    if (found == FOUND_NEWER) {
        Log("[update] %s %s is out%s", program.title.c_str(), release->version.c_str(),
            release->packageUrl.empty() ? "" : (" (" + GetPackageName(program, release->version) + " there)").c_str());
    } else {
        Log("[update] %s%s", found == FOUND_NONE ? "no newer release: " : "", why->c_str());
    }
    return found;
}

}  // namespace update
}  // namespace pcc
