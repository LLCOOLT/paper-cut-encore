// The options, texts and news for the window before the game (encore/launcher.h).
#include "encore/launcher.h"

#include <algorithm>
#include <cctype>
#include <filesystem>
#include <fstream>
#include <map>
#include <sstream>

#include "encore/features.h"
#include "encore/version.h"
#include "framework/package.h"
#include "framework/settings.h"
#include "framework/ready.h"
#include "nn/util/util_CharacterEncoding.h"
#include "other_soundtracks/mapper.h"
#include "paper_cut/linked_gamecube.h"
#include "pce/files.h"
#include "script/game.h"
#include "shared/desktop.h"

namespace pce {
namespace launcher {
namespace {

using features::Option;

std::string ToNarrow(const std::u16string& text) {
    std::string narrow(text.size() * 3 + 1, '\0');
    nn::util::ConvertStringUtf16NativeToUtf8(&narrow[0], static_cast<int>(narrow.size()), reinterpret_cast<const uint16_t*>(text.c_str()));
    narrow.resize(narrow.find('\0'));
    return narrow;
}

/** An explanation's line breaks are made for the game's message window. */
std::string JoinLines(std::string text) {
    for (char& c : text) {
        c = c == '\n' ? ' ' : c;
    }
    return text;
}

Setting MakeSetting(const Option& option) {
    Setting setting;
    setting.key = option.key;
    setting.name = GetText(option.label);
    setting.about = JoinLines(GetText(option.label + "_ABOUT"));
    for (int value = option.minimum; value <= option.maximum; value += option.step) {
        setting.values.push_back(option.kind == Option::KIND_SWITCH   ? GetText(value != 0 ? "FRAMEWORK_ON" : "FRAMEWORK_OFF")
                                 : option.kind == Option::KIND_CHOICE ? GetText(option.label + "_" + features::ToCapitals(option.choices[value]))
                                                                      : std::to_string(value));
    }
    setting.chosen = (features::GetSetting(option.key.c_str()) - option.minimum) / option.step;
    setting.defaultValue = (option.standard - option.minimum) / option.step;
    return setting;
}

}  // namespace

void Load() {
    // The game asks the console for its language when it starts, and loads the texts again then.
    sys::g_Language = nn::settings::Language_AmericanEnglish;
    features::LoadTexts();
}

std::string GetText(const std::string& label) {
    const std::u16string* text = features::FindText(label.c_str());
    return text != nullptr ? ToNarrow(*text) : label;
}

std::vector<Group> GetGroups() {
    std::vector<Group> groups;
    for (const char* id : features::GROUPS) {
        Group group;
        group.name = GetText("FRAMEWORK_GROUP_" + features::ToCapitals(id));
        for (const features::Package& package : features::GetPackages()) {
            for (const Option& option : package.options) {
                // A button does something in the game.
                if (package.group == id && option.kind != Option::KIND_BUTTON) {
                    group.settings.push_back(MakeSetting(option));
                }
            }
        }
        if (!group.settings.empty()) {
            groups.push_back(group);
        }
    }
    return groups;
}

bool Choose(const std::string& key, int value) {
    const Option* option = features::FindOption(key);
    return option != nullptr && features::SetSetting(key, option->minimum + value * option->step);
}

void ResetGroup(const std::string& groupName) {
    for (const char* id : features::GROUPS) {
        if (GetText("FRAMEWORK_GROUP_" + features::ToCapitals(id)) != groupName) {
            continue;
        }
        for (const features::Package& package : features::GetPackages()) {
            if (package.group != id) continue;
            for (const Option& option : package.options) {
                if (option.kind != Option::KIND_BUTTON) {
                    features::SetSetting(option.key, option.standard);
                }
            }
        }
    }
}

void ResetAll() {
    for (const features::Package& package : features::GetPackages()) {
        for (const Option& option : package.options) {
            if (option.kind != Option::KIND_BUTTON) {
                features::SetSetting(option.key, option.standard);
            }
        }
    }
}

namespace {

std::map<std::string, std::string>& LinkErrors() {
    static std::map<std::string, std::string> s_Errors;
    return s_Errors;
}

std::string LowerStr(std::string s) {
    for (char& c : s) c = static_cast<char>(tolower(static_cast<unsigned char>(c)));
    return s;
}

void PushUnique(std::vector<std::string>* list, const std::string& path) {
    if (path.empty() || list->size() >= 6) return;
    if (std::find(list->begin(), list->end(), path) == list->end()) {
        list->push_back(path);
    }
}

std::vector<std::filesystem::path> GetScanRoots(const std::string& dataFolder) {
    namespace stdfs = std::filesystem;
    std::vector<stdfs::path> roots;
    auto add = [&](const std::string& p) {
        if (p.empty()) return;
        std::error_code ec;
        stdfs::path path = stdfs::u8path(p);
        if (stdfs::is_directory(path, ec)) {
            roots.push_back(std::move(path));
        }
    };
    add(dataFolder);
    add(pce::files::GetSaveDirectory());
    add(pce::files::GetSaveDirectory() + "/pm64");
    add(pce::shared::GetDownloadsFolder());
    return roots;
}

std::vector<std::string> ScanCandidates(const std::vector<std::filesystem::path>& roots,
                                        const std::vector<std::string>& exts,
                                        const std::vector<std::string>& folderHints) {
    namespace stdfs = std::filesystem;
    std::vector<std::string> found;
    std::error_code ec;
    for (const stdfs::path& root : roots) {
        for (stdfs::directory_iterator it(root, stdfs::directory_options::skip_permission_denied, ec), end;
             !ec && it != end && found.size() < 6; it.increment(ec)) {
            const std::string nameLower = LowerStr(it->path().filename().u8string());
            if (nameLower.empty() || nameLower[0] == '.') continue;
            if (!exts.empty() && it->is_regular_file(ec)) {
                const std::string extLower = LowerStr(it->path().extension().u8string());
                if (std::find(exts.begin(), exts.end(), extLower) != exts.end()) {
                    PushUnique(&found, it->path().u8string());
                }
            }
            if (!folderHints.empty() && it->is_directory(ec)) {
                for (const std::string& hint : folderHints) {
                    if (nameLower.find(hint) != std::string::npos) {
                        PushUnique(&found, it->path().u8string());
                        break;
                    }
                }
            }
        }
        ec.clear();
    }
    return found;
}

}  // namespace

std::vector<LinkedGameInfo> GetLinkedGames(const std::string& dataFolder) {
    // (Paper Mario 64, Super Paper Mario and Sticker Star are Paper Cut's own links: paper_cut/launcher_links.cpp)
    namespace stdfs = std::filesystem;
    std::vector<LinkedGameInfo> out;
    const auto roots = GetScanRoots(dataFolder);
    auto& errs = LinkErrors();
    std::error_code ec;

    // 1. The GameCube game, for its music, its sounds, its words and its look
    {
        const std::string source = linked::GetGameCubeSource();
        const int count = linked::GetGameCubeTracks();
        LinkedGameInfo lg;
        lg.id = "gc_ttyd";
        lg.title = "The GameCube game";
        lg.path = source;
        lg.linked = count > 0;
        lg.missing = !source.empty() && !stdfs::exists(stdfs::u8path(source), ec);
        ec.clear();
        lg.status = lg.linked ? ("Linked: " + std::to_string(count) + " tracks")
                              : (lg.missing ? "File or folder not found — choose it again or unlink." : "Not linked");
        lg.about = "Pick your own disc image of the GameCube game (.iso or .gcm), or the folder with its files, to hear its music and its sounds, to read its texts, and to have its look over this game's, each with a switch of its own in the settings.";
        lg.acceptsFile = true;
        lg.fileFilter = "*.iso;*.gcm";
        lg.acceptsFolder = true;
        lg.error = errs[lg.id];
        out.push_back(std::move(lg));
    }

    // The folders of other games' soundtracks, once their feature plays them.
    if (!features::IsReady("other_soundtracks")) {
        return out;
    }

    // 2. Color Splash Soundtrack
    {
        const std::string folder = other_soundtracks::GetSoundtrackFolder(other_soundtracks::SOURCE_COLOR_SPLASH);
        const int count = other_soundtracks::CountSoundtrackTracks(other_soundtracks::SOURCE_COLOR_SPLASH);
        const bool exists = !folder.empty() && stdfs::is_directory(stdfs::u8path(folder), ec);
        ec.clear();
        LinkedGameInfo lg;
        lg.id = "ost_cs";
        lg.title = "Color Splash Soundtrack";
        lg.path = folder;
        lg.linked = exists && count > 0;
        lg.missing = !folder.empty() && !exists;
        lg.status = lg.linked ? ("Linked: " + std::to_string(count) + " tracks")
                              : (lg.missing ? "Folder not found — choose it again or unlink." : "Not linked");
        lg.about = "Pick a folder of audio files extracted from your own copy of Paper Mario: Color Splash.";
        lg.acceptsFolder = true;
        lg.error = errs[lg.id];
        if (!lg.linked) {
            for (const std::string& cand : ScanCandidates(roots, {}, {"color_splash", "colorsplash"})) {
                PushUnique(&lg.candidates, cand);
            }
        }
        out.push_back(std::move(lg));
    }

    // 3. The Origami King Soundtrack
    {
        const std::string folder = other_soundtracks::GetSoundtrackFolder(other_soundtracks::SOURCE_ORIGAMI_KING);
        const int count = other_soundtracks::CountSoundtrackTracks(other_soundtracks::SOURCE_ORIGAMI_KING);
        const bool exists = !folder.empty() && stdfs::is_directory(stdfs::u8path(folder), ec);
        ec.clear();
        LinkedGameInfo lg;
        lg.id = "ost_tok";
        lg.title = "The Origami King Soundtrack";
        lg.path = folder;
        lg.linked = exists && count > 0;
        lg.missing = !folder.empty() && !exists;
        lg.status = lg.linked ? ("Linked: " + std::to_string(count) + " tracks")
                              : (lg.missing ? "Folder not found — choose it again or unlink." : "Not linked");
        lg.about = "Pick a folder of audio files extracted from your own copy of Paper Mario: The Origami King.";
        lg.acceptsFolder = true;
        lg.error = errs[lg.id];
        if (!lg.linked) {
            for (const std::string& cand : ScanCandidates(roots, {}, {"origami_king", "origamiking"})) {
                PushUnique(&lg.candidates, cand);
            }
        }
        out.push_back(std::move(lg));
    }

    return out;
}

bool LinkGame(const std::string& id, const std::string& path, std::string* outError) {
    std::string err;
    bool ok = false;
    if (id == "gc_ttyd") {
        ok = linked::LinkGameCube(path, &err);
    } else if (id == "ost_cs") {
        other_soundtracks::SetSoundtrackFolder(other_soundtracks::SOURCE_COLOR_SPLASH, path);
        const int count = other_soundtracks::CountSoundtrackTracks(other_soundtracks::SOURCE_COLOR_SPLASH);
        ok = count > 0;
        if (!ok) {
            other_soundtracks::SetSoundtrackFolder(other_soundtracks::SOURCE_COLOR_SPLASH, "");
            err = "No supported audio files (.mp3, .flac, .wav, .m4a, .ogg, .opus, .bfstm, .bcstm, .brstm, .dsp, .stm) found in that folder.";
        }
    } else if (id == "ost_tok") {
        other_soundtracks::SetSoundtrackFolder(other_soundtracks::SOURCE_ORIGAMI_KING, path);
        const int count = other_soundtracks::CountSoundtrackTracks(other_soundtracks::SOURCE_ORIGAMI_KING);
        ok = count > 0;
        if (!ok) {
            other_soundtracks::SetSoundtrackFolder(other_soundtracks::SOURCE_ORIGAMI_KING, "");
            err = "No supported audio files (.mp3, .flac, .wav, .m4a, .ogg, .opus, .bfstm, .bcstm, .brstm, .dsp, .stm) found in that folder.";
        }
    } else {
        err = "Unknown game id.";
    }
    if (ok) {
        LinkErrors().erase(id);
    } else {
        LinkErrors()[id] = err;
        if (outError != nullptr) *outError = err;
    }
    return ok;
}

bool UnlinkGame(const std::string& id) {
    LinkErrors().erase(id);
    if (id == "gc_ttyd") {
        linked::UnlinkGameCube();
        return true;
    }
    if (id == "ost_cs") {
        other_soundtracks::SetSoundtrackFolder(other_soundtracks::SOURCE_COLOR_SPLASH, "");
        return true;
    }
    if (id == "ost_tok") {
        other_soundtracks::SetSoundtrackFolder(other_soundtracks::SOURCE_ORIGAMI_KING, "");
        return true;
    }
    return false;
}

std::string GetNews() {
    // The list of the page "What's new" in the game: "VERSION = LABEL", and LABEL_ABOUT says more.
    std::ifstream file("features/whats_new/notes.txt");
    std::string news;
    for (std::string line; std::getline(file, line);) {
        std::stringstream words(line);
        std::string version, equals, label;
        if (words >> version >> equals >> label && equals == "=" && version == PCE_VERSION) {
            news += GetText(label) + "\n" + JoinLines(GetText(label + "_ABOUT")) + "\n\n";
        }
    }
    return news;
}

}  // namespace launcher
}  // namespace pce
