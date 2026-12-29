// Settings > Controls > Bindings, Profiles: all keys and buttons kept under a name (Paper Cut: port/src/aurora/pause_bindings_aurora.c
// and bindings.cpp). Each is a small text file in the save folder, paper_cut/bindings. What is changed after one was loaded goes
// into it too, and one can be loaded by itself when a controller of a kind connects.
#include "comfort_binding_profiles.h"

#include <imgui.h>

#include <string.h>

#include <algorithm>
#include <filesystem>
#include <map>
#include <memory>
#include <string>
#include <vector>

#include "framework/kit.h"
#include "framework/package.h"
#include "pce/controls.h"
#include "pce/input.h"
#include "pce/pads.h"
#include "port/tr.h"
#include "settings_ui.h"
#include "shared/shared.h"

namespace pce {
namespace paper_cut {
namespace {

namespace stdfs = std::filesystem;
using features::ToWide;

const char ENDING[] = ".txt";
const int NAME_LENGTH = 40;
const int FRAMES_BETWEEN_LOOKS = 90;

stdfs::path GetFolder() { return shared::GetSaveFolder() / "paper_cut" / "bindings"; }
stdfs::path GetFile(const std::string& name) { return GetFolder() / stdfs::u8path(name + ENDING); }
/** "active = NAME" and "KIND = NAME": the one that changes go into, and the ones of controllers. Beside the folder, so that no name can be its. */
stdfs::path GetStateFile() { return shared::GetSaveFolder() / "paper_cut" / "binding_profiles.txt"; }

std::map<std::string, std::string>& GetState() {
    static std::map<std::string, std::string> s_State;
    static bool s_IsRead = false;
    if (!s_IsRead) {
        s_IsRead = true;
        for (const std::string& line : shared::ReadLines(GetStateFile())) {
            const size_t equals = line.find(" = ");
            if (equals != std::string::npos) {
                s_State[line.substr(0, equals)] = line.substr(equals + 3);
            }
        }
    }
    return s_State;
}

bool SetState(const std::string& key, const std::string& name) {
    std::map<std::string, std::string>& state = GetState();
    if (name.empty()) {
        state.erase(key);
    } else {
        state[key] = name;
    }
    std::vector<std::string> lines;
    for (const auto& entry : state) {
        lines.push_back(entry.first + " = " + entry.second);
    }
    return shared::WriteLines(GetStateFile(), lines);
}

std::string GetActive() {
    const auto found = GetState().find("active");
    return found != GetState().end() ? found->second : std::string();
}

/** The kind of the controller in use, or empty: none is connected. */
std::string GetKind() {
    if (!input::GetMainPadState().connected) {
        return "";
    }
    return input::GetControls().controller == input::Controller_PlayStation ? "playstation" : "controller";
}

std::vector<std::string> GetNames() {
    std::vector<std::string> names;
    std::error_code error;
    for (stdfs::directory_iterator it(GetFolder(), error), end; !error && it != end; it.increment(error)) {
        if (it->path().extension() == ENDING) {
            names.push_back(it->path().stem().u8string());
        }
    }
    std::sort(names.begin(), names.end());
    return names;
}

/** A name that every system takes as one of a file. */
bool IsName(const std::string& name) {
    return !name.empty() && name.size() <= NAME_LENGTH * 4 && name.front() != ' ' && name.front() != '.' && name.back() != ' ' && name.back() != '.' &&
           name.find_first_of("<>:\"/\\|?*") == std::string::npos &&
           std::none_of(name.begin(), name.end(), [](unsigned char letter) { return letter < 32; });
}

std::vector<std::string> s_Written;  // what the active one's file has

const char* Save(const std::string& name) {
    std::error_code error;
    if (!IsName(name) || stdfs::exists(GetFile(name), error)) {
        return "That name can't be used.";
    }
    stdfs::create_directories(GetFolder(), error);
    s_Written = GetBindingLines();
    if (!shared::WriteLines(GetFile(name), s_Written)) {
        return "That name can't be used.";
    }
    SetState("active", name);
    return "Saved: changes now go into this profile.";
}

const char* Load(const std::string& name) {
    const std::vector<std::string> lines = shared::ReadLines(GetFile(name));
    if (lines.empty()) {
        return "That profile couldn't be read.";
    }
    SetBindingLines(lines);
    s_Written = GetBindingLines();
    SetState("active", name);
    return "Loaded.";
}

const char* Rename(const std::string& from, const std::string& to) {
    std::error_code error;
    if (!IsName(to) || stdfs::exists(GetFile(to), error)) {
        return "That name can't be used.";
    }
    stdfs::rename(GetFile(from), GetFile(to), error);
    if (error) {
        return "That name can't be used.";
    }
    const std::map<std::string, std::string> state = GetState();
    for (const auto& entry : state) {
        if (entry.second == from) {
            SetState(entry.first, to);
        }
    }
    return "Renamed.";
}

const char* Delete(const std::string& name) {
    std::error_code error;
    if (!stdfs::remove(GetFile(name), error)) {
        return "That profile couldn't be deleted.";
    }
    const std::map<std::string, std::string> state = GetState();
    for (const auto& entry : state) {
        if (entry.second == name) {
            SetState(entry.first, "");
        }
    }
    return "Deleted.";
}

bool IsDefault(const std::string& name) {
    const std::string kind = GetKind();
    const auto found = GetState().find(kind);
    return !kind.empty() && found != GetState().end() && found->second == name;
}

const char* TurnDefault(const std::string& name) {
    const std::string kind = GetKind();
    if (kind.empty()) {
        return "No controller is player 1's.";
    }
    SetState(kind, IsDefault(name) ? "" : name);
    return nullptr;
}

const char* s_Said = nullptr;

features::EachFrame s_Frame([] {
    static std::string s_Kind;
    static int s_Frames = 0;
    if (++s_Frames < FRAMES_BETWEEN_LOOKS) {
        return;
    }
    s_Frames = 0;
    const std::string kind = GetKind();
    if (kind != s_Kind) {
        s_Kind = kind;
        const auto found = GetState().find(kind);
        if (!kind.empty() && found != GetState().end()) {
            Load(std::string(found->second));
            return;
        }
    }
    const std::string active = GetActive();
    if (active.empty() || IsAskingForButton()) {
        return;
    }
    const std::vector<std::string> now = GetBindingLines();
    if (s_Written.empty()) {
        s_Written = shared::ReadLines(GetFile(active));
        if (s_Written.empty()) {
            SetState("active", "");  // (its file was taken away)
            return;
        }
    }
    if (now != s_Written && shared::WriteLines(GetFile(active), now)) {
        s_Written = now;
    }
});

// ---------------------------------------------------------------------------------------------------------------------
// In the game's window
// ---------------------------------------------------------------------------------------------------------------------

std::u16string Say(const char* text) { return ToWide(portTr(text)); }

void OpenProfile(const std::string& first) {
    const auto name = std::make_shared<std::string>(first);
    const auto isSure = std::make_shared<bool>(false);
    s_Said = nullptr;
    features::Page page;
    page.text = [name] { return ToWide(*name) + (s_Said != nullptr ? u"\n" + Say(s_Said) : std::u16string()); };
    page.rows = [name, isSure] {
        return std::vector<features::Page::Row>{
            {Say("Load"), [name] { s_Said = Load(*name); }},
            {Say("Rename..."), [name] {
                std::string to = *name;
                if (shared::AskText(Say("Rename"), NAME_LENGTH, &to) && to != *name) {
                    s_Said = Rename(*name, to);
                    if (strcmp(s_Said, "Renamed.") == 0) {
                        *name = to;
                    }
                }
            }},
            {Say("Default for this controller") + u": " + Say(IsDefault(*name) ? "On" : "Off"), [name] { s_Said = TurnDefault(*name); }},
            {Say("Delete") + (*isSure ? u"?" : u""), [name, isSure] {
                if (!*isSure) {
                    *isSure = true;
                    return;
                }
                Delete(*name);
                features::ClosePage();
            }},
        };
    };
    features::OpenPage(page);
}

}  // namespace

void OpenBindingProfiles() {
    s_Said = nullptr;
    features::Page page;
    page.text = [] {
        return s_Said != nullptr ? Say(s_Said)
                                 : Say(GetNames().empty() ? "No profiles yet: Save as new... keeps these bindings under a name." : "Profiles");
    };
    page.rows = [] {
        std::vector<features::Page::Row> rows;
        for (const std::string& name : GetNames()) {
            rows.push_back({ToWide(name) + (name == GetActive() ? u" *" : u""), [name] { OpenProfile(name); }});
        }
        rows.push_back({Say("Save as new..."), [] {
            std::string name;
            if (shared::AskText(Say("Profile name"), NAME_LENGTH, &name)) {
                s_Said = Save(name);
            }
        }});
        return rows;
    };
    features::OpenPage(page);
}

// ---------------------------------------------------------------------------------------------------------------------
// On the full page
// ---------------------------------------------------------------------------------------------------------------------

void DrawBindingProfiles() {
    static std::string s_Chosen;
    static char s_Name[NAME_LENGTH * 4 + 1];
    ImGui::SeparatorText(portTr("Profiles"));
    const std::vector<std::string> names = GetNames();
    if (std::find(names.begin(), names.end(), s_Chosen) == names.end()) {
        s_Chosen = GetActive();
    }
    if (names.empty()) {
        portui::hint("No profiles yet: Save as new... keeps these bindings under a name.");
    } else if (ImGui::BeginCombo(portTrLabel("Profile##bindings"), s_Chosen.c_str())) {
        for (const std::string& name : names) {
            if (ImGui::Selectable(name.c_str(), name == s_Chosen)) {
                s_Chosen = name;
                s_Said = Load(name);
            }
        }
        ImGui::EndCombo();
    }
    ImGui::InputText(portTrLabel("Profile name##bindings"), s_Name, sizeof(s_Name));
    ImGui::BeginDisabled(s_Name[0] == '\0');
    if (portui::button(portTrLabel("Save as new...##bindings"))) {
        s_Said = Save(s_Name);
        s_Chosen = GetActive();
    }
    ImGui::EndDisabled();
    ImGui::BeginDisabled(s_Chosen.empty());
    ImGui::BeginDisabled(s_Name[0] == '\0');
    portui::sameLineOrButton(portTrLabel("Rename...##bindings"));
    if (portui::button(portTrLabel("Rename...##bindings"))) {
        s_Said = Rename(s_Chosen, s_Name);
        s_Chosen = strcmp(s_Said, "Renamed.") == 0 ? s_Name : s_Chosen;
    }
    ImGui::EndDisabled();
    portui::sameLineOrButton(portTrLabel("Delete##bindings"));
    static std::string s_Sure;
    if (portui::button(portTrLabel(s_Sure == s_Chosen && !s_Sure.empty() ? "Delete it for good##bindings" : "Delete##bindings"))) {
        if (s_Sure == s_Chosen) {
            s_Said = Delete(s_Chosen);
            s_Sure.clear();
        } else {
            s_Sure = s_Chosen;
        }
    }
    bool isDefault = !s_Chosen.empty() && IsDefault(s_Chosen);
    if (ImGui::Checkbox(portTrLabel("Default for this controller##bindings"), &isDefault)) {
        s_Said = TurnDefault(s_Chosen);
    }
    ImGui::EndDisabled();
    if (s_Said != nullptr) {
        ImGui::TextWrapped("%s", portTr(s_Said));
    }
}

}  // namespace paper_cut
}  // namespace pce
