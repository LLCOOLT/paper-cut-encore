// Two games in a room must have the same mods, or an enemy has 5 HP here and 10 there (Paper Cut refuses such a join, too). Texts,
// sounds, pictures and Lua mods may differ: they change nothing that the room shares, or are told what the room does.
#include "mod_check.h"

#include <stdio.h>

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <set>
#include <system_error>
#include <vector>

#include "mods/mods.h"
#include "online.h"
#include "pm64_guests/pm64_guests.h"

namespace pce {
namespace online {
namespace {

const char* const OWN_MATTERS[] = {"message/", "msg/", "sound/", "movie/", "font/", "texture/", "textures/"};

bool IsOwnMatter(const std::string& file) {
    return std::any_of(std::begin(OWN_MATTERS), std::end(OWN_MATTERS), [&](const char* start) { return file.rfind(start, 0) == 0; });
}

/** Adds a file's name and size to `sum`: enough to tell two versions of a mod apart without reading all of it. */
void Add(uint32_t* sum, const std::string& name, const std::filesystem::path& file) {
    std::error_code error;
    const uintmax_t size = std::filesystem::file_size(file, error);
    const std::string text = name + ":" + std::to_string(error ? 0 : size);
    for (const char c : text) {
        *sum = (*sum ^ static_cast<uint8_t>(c)) * 0x01000193u;
    }
}

std::vector<std::string> Split(const std::string& text) {
    std::vector<std::string> lines;
    for (size_t at = 0; at < text.size();) {
        const size_t end = std::min(text.find('\n', at), text.size());
        lines.push_back(text.substr(at, end - at));
        at = end + 1;
    }
    return lines;
}

/** The names of the lines that are in `lines` and not in `others`; the names go into a message, so none may be long. */
std::string NamesMissing(const std::vector<std::string>& lines, const std::vector<std::string>& others) {
    std::string names;
    int count = 0;
    for (const std::string& line : lines) {
        if (std::find(others.begin(), others.end(), line) != others.end()) {
            continue;
        }
        if (++count <= 3) {
            names += (names.empty() ? "" : ", ") + line.substr(0, std::min<size_t>(line.find('\t'), 40));
        }
    }
    return count > 3 ? names + "..." : names;
}

}  // namespace

static std::string GetOwnMods() {
    static std::string s_List;
    static int s_Number = -1;
    if (s_Number == mods::GetListNumber()) {
        return s_List;
    }
    s_Number = mods::GetListNumber();  // (the list can change while the game runs)
    s_List = [] {
        std::string list;
        if (!mods::AreModsUsed()) {
            return list;
        }
        for (const mods::Mod& mod : mods::GetMods()) {
            uint32_t sum = 0x811C9DC5u;
            bool isShared = false;
            for (const auto& [name, file] : mod.files) {
                if (mod.isOn && !IsOwnMatter(name)) {
                    isShared = true;
                    Add(&sum, name, file);
                }
            }
            // What it puts into rooms, and its own program.
            std::error_code error;
            if (mod.isOn && std::filesystem::is_directory(mod.folder / "lib", error)) {
                // (a library is another file on each system: its mod.json, with the version in it, stands for it)
                isShared = true;
                std::ifstream stream(mod.folder / "mod.json", std::ios::binary);
                for (std::istreambuf_iterator<char> it(stream), end; it != end; ++it) {
                    sum = (sum ^ static_cast<uint8_t>(*it)) * 0x01000193u;
                }
            }
            error.clear();
            std::set<std::filesystem::path> rest;
            for (const char* folder : {"maps", ""}) {
                for (std::filesystem::directory_iterator it(folder[0] != '\0' ? mod.folder / folder : mod.folder, error), end; !error && it != end;
                     it.increment(error)) {
                    const std::string kind = it->path().extension().string();
                    if (folder[0] != '\0' || kind == ".dll" || kind == ".so" || kind == ".dylib") {
                        rest.insert(it->path());
                    }
                }
                error.clear();
            }
            for (const std::filesystem::path& file : rest) {
                if (mod.isOn) {
                    isShared = true;
                    // (a program is another file on each system: only that there is one counts)
                    const std::string kind = file.extension().string();
                    const bool isProgram = kind == ".dll" || kind == ".so" || kind == ".dylib";
                    Add(&sum, isProgram ? "program" : file.filename().string(), isProgram ? std::filesystem::path() : file);
                }
            }
            if (isShared) {
                char line[32];
                snprintf(line, sizeof(line), "\t%08x\n", static_cast<unsigned>(sum));
                list += mod.name + line;
            }
        }
        return list;
    }();
    return s_List;
}

/**
 * As in Paper Cut the partners of the other game count as a mod: every player has them or none, since a game without that ROM can't
 * show them. What was said when the room began holds for as long as others are in it.
 */
std::string GetModList() {
    static bool s_HasPartners = false;
    if (!IsTogether()) {
        s_HasPartners = pm64_guests::ArePartnersActive();
    }
    return GetOwnMods() + (s_HasPartners ? "Paper Mario 64 partners\t1\n" : "");
}

std::string CompareMods(const std::string& own, const std::string& theirs) {
    if (own == theirs) {
        return "";
    }
    const std::vector<std::string> mine = Split(own), others = Split(theirs);
    const std::string here = NamesMissing(mine, others), there = NamesMissing(others, mine);
    std::string why = "The two games have different mods on.";
    if (!here.empty()) {
        why += " Only here: " + here + ".";
    }
    if (!there.empty()) {
        why += " Only there: " + there + ".";
    }
    return here.empty() && there.empty() ? why + " They are in another order." : why;
}

}  // namespace online
}  // namespace pce
