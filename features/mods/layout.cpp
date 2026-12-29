#include "layout.h"

#include <string.h>

#include <algorithm>
#include <map>

namespace pce {
namespace mods {
namespace {

std::string ToSmall(std::string text) {
    for (char& c : text) {
        c = c >= 'A' && c <= 'Z' ? static_cast<char>(c - 'A' + 'a') : c;
    }
    return text;
}

bool EndsWith(const std::string& text, const char* end) {
    const size_t size = strlen(end);
    return text.size() >= size && text.compare(text.size() - size, size, end) == 0;
}

bool HasEnding(const std::string& name, std::initializer_list<const char*> endings) {
    return std::any_of(endings.begin(), endings.end(), [&name](const char* ending) { return EndsWith(name, ending); });
}

/** A folder of a mod and the files that make it one. Without endings any file does. */
struct Part {
    const char* folder;
    std::vector<const char*> endings;
};
const std::vector<Part>& GetParts() {
    static const std::vector<Part> s_Parts = {
        {"/texts/", {".txt"}},
        {"/maps/", {".txt", ".json"}},
        {"/scripts/", {".as"}},
        {"/patches/", {".txt"}},
        {"/sounds/", {".wav", ".ogg", ".mp3", ".flac", ".opus"}},
        {"/music/", {".wav", ".ogg", ".mp3", ".flac", ".opus"}},
        {"/fonts/", {".ttf", ".otf"}},
        {"/creations/", {".pclevel", ".txt"}},
        {"/lib/", {".dll", ".so", ".dylib"}},
    };
    return s_Parts;
}

bool IsPictureName(const std::string& name) { return HasEnding(name, {".png", ".dds"}); }

/** What systems put into archives of their own accord. */
bool IsLitter(const std::string& name) {
    return name.compare(0, 10, "/__macosx/") == 0 || HasEnding(name, {"/.ds_store", "/thumbs.db", "/desktop.ini"});
}

}  // namespace

std::vector<Found> FindMods(const std::vector<std::string>& paths) {
    std::map<std::string, FoundKind> roots;
    bool hasPictures = false, isPicturesOnly = true;
    for (const std::string& path : paths) {
        const std::string name = "/" + ToSmall(path);  // (a place in it is one more than in the path)
        if (IsLitter(name)) {
            continue;
        }
        size_t at = std::string::npos;
        FoundKind kind = FOUND_MOD;
        for (const auto& [file, found] : {std::pair<const char*, FoundKind>{"/mod.json", FOUND_MOD}, {"/lua/main.lua", FOUND_MOD},
                                          {"/lang/pack.txt", FOUND_LANGUAGE}, {"/character.txt", FOUND_CHARACTER}}) {
            if (EndsWith(name, file)) {
                at = name.size() - strlen(file);
                kind = found;
            }
        }
        if (const size_t romfs = name.find("/romfs/"); romfs != std::string::npos && (at == std::string::npos || romfs < at)) {
            at = romfs;
            kind = FOUND_MOD;
        }
        for (const Part& part : GetParts()) {
            const size_t place = name.find(part.folder);
            if (place != std::string::npos && (at == std::string::npos || place < at) &&
                std::any_of(part.endings.begin(), part.endings.end(), [&name](const char* ending) { return EndsWith(name, ending); })) {
                at = place;
                kind = FOUND_MOD;
            }
        }
        if (const size_t textures = name.find("/textures/"); textures != std::string::npos && at == std::string::npos && IsPictureName(name)) {
            at = textures;
            kind = FOUND_PICTURES;
        }
        hasPictures = hasPictures || IsPictureName(name);
        isPicturesOnly = isPicturesOnly && HasEnding(name, {".png", ".dds", ".txt", ".md", ".jpg", ".url", ".ini"});
        if (at == std::string::npos) {
            continue;
        }
        const std::string root = at == 0 ? "" : path.substr(0, at - 1) + "/";
        const auto place = roots.emplace(root, kind);
        if (!place.second && kind < place.first->second) {
            place.first->second = kind;  // a mod that has a language or pictures, too
        }
    }
    std::vector<Found> found;
    for (const auto& [root, kind] : roots) {  // (sorted: a folder comes before those in it)
        const bool isInside = std::any_of(found.begin(), found.end(), [&root = root](const Found& outer) { return root.compare(0, outer.root.size(), outer.root) == 0; });
        if (!isInside) {
            found.push_back({root, kind});
        }
    }
    if (found.empty() && hasPictures && isPicturesOnly) {
        found.push_back({"", FOUND_LOOSE_PICTURES});
    }
    return found;
}

bool HasProgramCode(const std::vector<std::string>& paths) {
    return std::any_of(paths.begin(), paths.end(), [](const std::string& path) {
        const std::string name = "/" + ToSmall(path);
        return HasEnding(name, {".ips", ".pchtxt"}) || name.find("/exefs/") != std::string::npos || name.find("/exefs_patches/") != std::string::npos;
    });
}

bool IsForGameCube(const std::vector<std::string>& paths) {
    return std::any_of(paths.begin(), paths.end(), [](const std::string& path) {
        const std::string name = "/" + ToSmall(path);
        return HasEnding(name, {".xdelta", ".vcdiff", ".bps", ".ppf", ".gci", ".gct", ".iso", ".gcm", ".rvz", ".ciso", ".rel", "/main.dol"}) ||
               name.find("/overlay/") != std::string::npos || name.find("/evt/") != std::string::npos ||
               name.compare(name.rfind('/') + 1, 5, "tex1_") == 0;
    });
}

}  // namespace mods
}  // namespace pce
