// What Paper Cut's launcher asks of the game it starts (launcher_game.h), for the Switch game: a copy of it is the folder
// that the player extracted from their own cartridge, or a RomFS image or .nup of it, and one program plays both versions. Its looks are Paper Cut's own but
// for the brand: the word Encore, the dark blue sky, the orange stars and the confetti.
#include "shared/windows_headers.h"  // before SDL, which brings the processor's own instructions

#include "launcher_game.h"

#ifdef __APPLE__
#include <TargetConditionals.h>
#endif

#include <SDL3/SDL.h>
#include <imgui.h>

#include <algorithm>
#include <iterator>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <map>
#include <memory>
#include <mutex>
#include <string>
#include <vector>

#include "encore/launcher.h"
#include "encore/version.h"
#include "enhancement_presets.h"
#include "hd/remake_tex.h"
#include "launcher.h"
#include "launcher_art.h"
#include "launcher_brand.h"
#include "launcher_look.h"
#include "launcher_look_own.h"
#include "launcher_onboard.h"
#include "launcher_popup.h"
#include "other_program.h"
#include "port/whats_new.h"
#include "port/offscreen.h"
#include "port/tr.h"

extern const unsigned char portPaperCutIcon512[];  // Paper Cut's own (cmake/paper_cut.cmake)
extern const unsigned int portPaperCutIcon512_size;

namespace {

using namespace pce;

namespace stdfs = std::filesystem;

struct Licence {
    std::string name;   // with the licence in a few words
    std::vector<std::string> lines;
};

/** All of features/paper_cut/licences.txt, which tools/licences.py makes: a list "- NAME: LICENCE", then the text of each below "=== NAME". */
const std::vector<Licence>& GetLicences() {
    static const std::vector<Licence> s_Licences = [] {
        std::vector<Licence> licences;
        std::map<std::string, size_t> places;
        std::ifstream file("features/paper_cut/licences.txt");
        Licence* open = nullptr;
        for (std::string line; std::getline(file, line);) {
            if (open == nullptr && line.compare(0, 2, "- ") == 0) {
                const std::string name = line.substr(2);
                places[name.substr(0, name.rfind(": "))] = licences.size();
                licences.push_back({name, {}});
            } else if (line.compare(0, 4, "=== ") == 0 && places.count(line.substr(4)) != 0) {
                open = &licences[places[line.substr(4)]];
            } else if (open != nullptr && (!line.empty() || !open->lines.empty())) {
                open->lines.push_back(line);
            }
        }
        return licences;
    }();
    return s_Licences;
}

// --- The picture of a copy: the title's logo, out of the player's own files ---

std::mutex s_LogoMutex;
std::map<std::string, hd::Image> s_Logos;  // by the copy's folder

/** The logo on one line in the launcher's language (portTrLanguage's numbers), where the game has one of its own. */
const char* GetLogoName() {
    switch (portTrLanguage()) {
    case 1: return "TitleLogo_Line_EUde";
    case 2: return "TitleLogo_Line_fr";
    case 3: return "TitleLogo_Line_es";
    case 10: return "TitleLogo_Line_CNzh";
    case 12: return "TitleLogo_Line_TWzh";
    default: return "TitleLogo_Line_Global";
    }
}

bool ReadLogo(files::RomFiles& game, hd::Image* logo) {
    std::vector<uint8_t> bytes;
    if (!paper_cut::ReadUnpacked(game, "ui/demo/Title_Logo.bfres.zst", &bytes)) {
        return false;
    }
    const char* const name = GetLogoName();
    for (const size_t at : rtex::findBntx(bytes.data(), bytes.size())) {
        rtex::Bntx set;
        std::string error;
        if (!rtex::parseBntx(bytes.data() + at, bytes.size() - at, set, error)) {
            continue;
        }
        for (const rtex::Texture& texture : set.textures) {
            if (texture.name == name) {
                return rtex::decodeTexture(set, texture, *logo, error);
            }
        }
    }
    return false;
}

/** The logo in the middle of a card of 3 to 1, in the blue of the launcher's sky and lighter behind the letters. */
void MakeCard(const hd::Image& logo, std::vector<unsigned char>* px, int* width, int* height) {
    const int w = std::max(logo.w + 40, (logo.h + 24) * 3), h = w / 3;
    *width = h * 3;
    *height = h;
    px->resize(static_cast<size_t>(*width) * h * 4);
    const int left = (*width - logo.w) / 2, top = (h - logo.h) / 2;
    for (int y = 0; y < h; y++) {
        for (int x = 0; x < *width; x++) {
            const float dx = (static_cast<float>(x) / *width - 0.5f) * 1.6f, dy = static_cast<float>(y) / h - 0.5f;
            const float light = std::max(0.0f, 1.0f - (dx * dx + dy * dy) * 1.5f);
            const float back[3] = {8.0f + 66.0f * light, 24.0f + 112.0f * light, 68.0f + 146.0f * light};
            unsigned char* const to = &(*px)[(static_cast<size_t>(y) * *width + x) * 4];
            const bool isLogo = x >= left && x < left + logo.w && y >= top && y < top + logo.h;
            const uint8_t* const from = isLogo ? &logo.px[(static_cast<size_t>(y - top) * logo.w + (x - left)) * 4] : nullptr;
            const float cover = from != nullptr ? from[3] / 255.0f : 0.0f;
            for (int i = 0; i < 3; i++) {
                to[i] = static_cast<unsigned char>(back[i] + ((from != nullptr ? from[i] : 0.0f) - back[i]) * cover + 0.5f);
            }
            to[3] = 255;
        }
    }
}

LauncherGame& GetGame();
const char* const ANY_VERSION = "Nintendo Switch, version 1.0.0 or 1.0.1";

std::map<std::string, bool> s_IsUpdated;  // by the copy's place

/** The line under the copy's name says which version it is, as long as all copies on the list are of the same one. */
void NoteVersion(const std::string& path, files::RomFiles& game) {
    const bool isUpdated = files::GetRomVersion(game) == files::ROM_101;
    std::lock_guard<std::mutex> lock(s_LogoMutex);
    s_IsUpdated[path] = isUpdated;
    bool isSame = true;
    for (const auto& copy : s_IsUpdated) {
        isSame = isSame && copy.second == s_IsUpdated.begin()->second;
    }
    GetGame().copyId = !isSame ? ANY_VERSION : s_IsUpdated.begin()->second ? "Nintendo Switch, 1.0.1" : "Nintendo Switch, 1.0.0";
}

}  // namespace

const LauncherGame& launcherGame() { return GetGame(); }

void pce::paper_cut::NoteVersions() {
    std::vector<std::string> copies;
    {
        std::lock_guard<std::mutex> lock(s_LogoMutex);
        for (const auto& copy : s_IsUpdated) {
            copies.push_back(copy.first);
        }
    }
    for (const std::string& copy : copies) {
        files::RomSource source;
        std::string ignored;
        const std::shared_ptr<files::RomFiles> game = GetLauncherHost()->findGame(copy, &source, &ignored) ? files::RomFiles::Open(source) : nullptr;
        if (game != nullptr) {
            NoteVersion(copy, *game);
        }
    }
}

namespace {
LauncherGame& GetGame() {
    static LauncherGame s_Game = [] {
        LauncherGame game = {};
        game.copies = "Your game";
        game.noCopies = "None yet. Add the folder that you extracted from your own copy of the game, its RomFS image (romfs.bin) or its .nup file.";
        game.addCopy = "Add the folder of your copy of the game to play.";
        game.unknownCopy = "Not the game";
        game.notTheGame = "Not the game";
        game.missingCopy = "Missing folder";
        game.copyId = ANY_VERSION;
        game.dropHint = "Or drop the game's folder on this window.";
        game.reading = "Looking for your game's files.";
        game.readingPicked = "Reading your own files, on this device only.";
        game.about = "Paper Cut Encore plays Paper Mario: The Thousand-Year Door as a native program, with no emulator. You need "
                     "your own copy of the Nintendo Switch game, version 1.0.0 or 1.0.1: the folder that you extracted from it, its "
                     "RomFS image or its .nup file.";
        game.version = "Encore " PCE_VERSION;
        game.folders = true;
        game.isRemake = true;
        game.noLinks = nullptr;  // Paper Mario 64, Super Paper Mario and Sticker Star have their lines under Your games
        game.otherLink = "https://github.com/LLCOOLT/paper-cut/releases/latest";
        game.otherGet = "Get Paper Cut";
        game.otherGetNote = "Have the GameCube version, too? Paper Cut is the one for it. This opens its newest release in your browser.";
        game.otherOpen = "Open Paper Cut";
        game.otherOpenNote = "Paper Cut plays the GameCube version. It is on this device already.";
        game.otherIcon = portPaperCutIcon512;
        game.otherIconSize = portPaperCutIcon512_size;
        game.otherIsHere = paper_cut::HasPaperCut;
        game.otherStart = paper_cut::OpenPaperCut;
        return game;
    }();
    return s_Game;
}
}  // namespace

const LauncherBrandLook& launcherBrandLook() { return GetEncoreLook(); }

// --- A copy of the game ---

void launcherCopyProbe(const std::string& userDir, LauncherCopy& copy) {
    const stdfs::path folder = stdfs::u8path(copy.path);
    std::error_code error;
    copy.name = (folder.has_filename() ? folder.filename() : folder.parent_path().filename()).u8string();
    copy.exists = stdfs::exists(folder, error);
    copy.version = nullptr;
    copy.fault.clear();
    copy.pictureTried = false;
    const paper_cut::LauncherHost* const host = paper_cut::GetLauncherHost();
    files::RomSource source;
    const std::shared_ptr<files::RomFiles> game =
        host != nullptr && host->findGame(copy.path, &source, &copy.fault) ? files::RomFiles::Open(source) : nullptr;
    if (game != nullptr) {
        copy.version = portVersionSelf();
        NoteVersion(copy.path, *game);
        // (here, as every way to a copy comes by, before the launcher looks for the pictures)
        if (!userDir.empty() && paper_cut::MakeLauncherPictures(userDir, *game)) {
            launcherPopupCastMade(userDir.c_str(), copy.version->id);
        }
        hd::Image logo;
        const bool hasLogo = ReadLogo(*game, &logo);
        std::lock_guard<std::mutex> lock(s_LogoMutex);
        s_Logos.erase(copy.path);
        if (hasLogo) {
            s_Logos[copy.path] = std::move(logo);
        }
    }
}

// The program brings no picture of the game: this one is made from the player's own files, which launcherCopyProbe has read.
bool launcherCopyPicture(const std::string&, LauncherCopy& copy, std::vector<unsigned char>& px, int& w, int& h) {
    std::lock_guard<std::mutex> lock(s_LogoMutex);
    const auto logo = s_Logos.find(copy.path);
    if (logo == s_Logos.end()) {
        printf("[launcher] no title logo in the game's files\n");
        return false;
    }
    MakeCard(logo->second, &px, &w, &h);
    s_Logos.erase(logo);
    printf("[launcher] the title's logo: %dx%d\n", w, h);
    fflush(stdout);
    return true;
}
void launcherCopyArt(const std::string&, const LauncherCopy&) {}

// Changes to the game's program mean nothing here (it isn't run), so a copy with some has nothing to be told about it.
void launcherCopyCheck(const std::string&, LauncherCopy& copy) { copy.codeDiffer = 0; }
bool launcherCopyAnswered(const std::string&, const LauncherCopy&) { return true; }
void launcherCopyAnswer(const std::string&, const LauncherCopy&) {}

const char* launcherCopyRegion(const PortVersionInfo*) { return "NX"; }

std::string launcherCopyProblem(const LauncherCopy& copy) {
    return copy.version != nullptr ? "" : copy.fault.empty() ? portTr("Not the game") : portTr(copy.fault.c_str());
}

std::vector<std::string> launcherCopiesFound(const std::string& userDir) {
    std::vector<std::string> found;
    const paper_cut::LauncherHost* const host = paper_cut::GetLauncherHost();
    if (host == nullptr) {
        return found;
    }
    const auto add = [&found](const std::string& folder) {
        if (std::find(found.begin(), found.end(), folder) == found.end()) {
            found.push_back(folder);
        }
    };
    // The list of the launcher that Encore had before this one, taken over once.
    std::error_code error;
    if (!stdfs::exists(stdfs::u8path(userDir) / "library.txt", error)) {
        size_t size = 0;
        char* const text = static_cast<char*>(SDL_LoadFile((host->data + "/games.txt").c_str(), &size));
        const std::string lines = text != nullptr ? std::string(text, size) : "";
        SDL_free(text);
        for (size_t at = 0; at < lines.size();) {
            const size_t end = std::min(lines.find('\n', at), lines.size());
            std::string line = lines.substr(at, end - at);
            if (!line.empty() && line.back() == '\r') {
                line.pop_back();
            }
            if (!line.empty()) {
                add(line);
            }
            at = end + 1;
        }
    }
    for (const std::string& place : host->places) {
        files::RomSource game;
        std::string ignored;
        if (!place.empty() && host->findGame(place, &game, &ignored)) {
            add(game.game);
        }
    }
    return found;
}

bool launcherPickFolder(std::string* path) {
#if PORT_OWN_PICKER
    // A computer: the launcher asks the system itself, without waiting, and has Paper Cut's own file browser for a system
    // without a dialog and for a player with a controller.
    (void)path;
    return false;
#else
    const paper_cut::LauncherHost* const host = paper_cut::GetLauncherHost();
    *path = host != nullptr ? host->askForFolder() : "";
    return true;
#endif
}

// There is one program for all copies.
bool launcherCopyStartsOther(const LauncherCopy&) { return false; }
bool launcherCopyStartOther(const LauncherCopy&, std::string*) { return false; }

// (launcherSavesRead: launcher_saves.cpp)

// Paper Cut's own setup page.
const char* launcherSetupTab() { return nullptr; }

void launcherLicences() {
    ImGui::TextWrapped("%s", portTr("Paper Cut Encore is under the MIT licence. It has parts of other people's work in it:"));
    for (const Licence& licence : GetLicences()) {
        if (!ImGui::TreeNodeEx(licence.name.c_str(), ImGuiTreeNodeFlags_SpanAvailWidth)) {
            continue;
        }
        // (line by line: what is off the page costs nothing, and some of them have a thousand)
        for (const std::string& line : licence.lines) {
            if (line.empty()) {
                ImGui::Spacing();
            } else {
                ImGui::TextWrapped("%s", line.c_str());
            }
        }
        ImGui::TreePop();
    }
#if !defined(__ANDROID__) && !(defined(__APPLE__) && TARGET_OS_IPHONE)
    ImGui::TextWrapped("%s", portTr("Their full texts are in THIRD_PARTY.txt beside the program."));
#endif
}

// The same things as in whats_new.cpp, each with a button to where it is. A release changes both (docs/RELEASING.md).
const LauncherNewsLine* launcherNews(int* count) {
    enum { TAB_SETTINGS = 1, TAB_MODS = 2 };  // (extern/paper_cut/settings/launcher_ui.cpp)
    static const LauncherNewsLine LINES[] = {
        {"Paper Cut's settings, modes and extras in the remake itself. As long as you change none, the game is as it always was.", "Settings##news_settings",
         TAB_SETTINGS, "General", nullptr, false},
        {"Any shape of picture, larger pictures and up to 240 of them a second.", "Show##news_display", TAB_SETTINGS, "Display", nullptr, false},
        {"Keyboard, mouse, touch and controllers, with every key and button yours to choose.", "Show##news_controls", TAB_SETTINGS, "Controls", nullptr, false},
        {"Co-op and versus, at home and online.", "How it works##news_help", TAB_SETTINGS, nullptr, nullptr, true},
        {"Mods made for the Switch game work: put them into the folder \"mods\".", "Mods##news_mods", TAB_MODS, nullptr, nullptr, false},
        {"Bring saves from a Switch or an emulator, and take them back.", "Show##news_saves", TAB_SETTINGS, "Saves", nullptr, false},
    };
    *count = static_cast<int>(std::size(LINES));
    return LINES;
}

// (portWhatsNewVersion and portWhatsNewBuild: features/paper_cut/whats_new.cpp)
