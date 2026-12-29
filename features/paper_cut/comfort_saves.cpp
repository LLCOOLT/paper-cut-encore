// The Saves page's sections in this game: its saves aren't memory cards, so what Paper Cut does with those is done by this
// game's own folders. A button here asks for a page of the game, which opens as soon as Mario can walk.
#include "comfort_saves.h"

#include <imgui.h>
#include <stdio.h>

#include <atomic>
#include <string>

#include "../backups/backups.h"
#include "../framework/kit.h"
#include "../game_ui/game_ui.h"
#include "../game_ui/sheets.h"
#include "../shared/save_files.h"
#include "../shared/shared.h"
#include "../shared/title_pages.h"
#include "../tool_kit/tools.h"
#include "port/pause_forms.h"
#include "port/settings.h"
#include "port/tr.h"
#include "settings_ui.h"

extern "C" int portSettingsIsOpen(void);

namespace pce {
namespace {

typedef void (*Action)();

struct Button {
    const char* text;  // a text of the folder the action is in, or null: `label`, one of Paper Cut's
    const char* label;
    Action action;
    bool needsGame = false;  // it is about the file that is played
};

struct Section {
    const char* label;
    const char* note;
    const char* keywords;
    Button buttons[3];
};

const Section SECTIONS[] = {
    {"Restore a backup",
     "Puts one of a file's dated backups back in its place (the file as it is now becomes a backup too, so this can be "
     "undone).",
     "backup restore undo", {{"SAVE_BACKUPS_RESTORE", nullptr, save_backups::OpenFiles}}},
    {"Back up everything",
     "Copies all your saves and what is kept beside them into a dated folder, and puts one of those copies back.",
     "backup restore all saves library folder",
     {{"BACKUPS_MAKE", nullptr, backups::Make}, {"BACKUPS_RESTORE", nullptr, backups::OpenList}}},
    {"Import saves",
     "Takes a save of the GameCube game, of Paper Cut, or of this game on a console or in an emulator. What it replaces is "
     "backed up first.",
     "import gamecube dolphin gci gcs sav raw memory card image switch emulator bring in",
     {{"IMPORT_SAVES_START", nullptr, import_saves::OpenStart}, {"SWITCH_SAVES_BRING_IN", nullptr, switch_saves::AskBringIn}}},
    {"Export saves",
     "Copies your saves into a folder, for this game on a console or in an emulator, or carries the file you are playing over "
     "into a save of the GameCube game (Paper Cut's, or one from an emulator).",
     "export switch emulator hand out copy gamecube dolphin gci paper cut",
     {{"SWITCH_SAVES_HAND_OUT", nullptr, switch_saves::AskHandOut}, {"IMPORT_SAVES_OUT_START", nullptr, import_saves::OpenExport, true}}},
    {"Move from an older Paper Cut",
     "Brings the settings, the saves and what is kept with them from the save folder of another copy of Paper Cut Encore. The older folder "
     "stays as it is.",
     "move older encore folder settings saves update bring",
     {{"SWITCH_SAVES_OLDER_MOVE", nullptr, switch_saves::AskOlderFolder}}},
    {"Save files", "The files kept beside the four of the title screen: play one again, name it or delete it.",
     "unlimited save files library slots named thumbnail chapter play time",
     {{"SAVE_LIBRARY_OPEN", nullptr, save_library::OpenList}, {"SAVE_LIBRARY_ADD", nullptr, save_library::AddAll}}},
};
const int SECTION_COUNT = static_cast<int>(sizeof(SECTIONS) / sizeof(SECTIONS[0]));

std::atomic<Action> s_Asked{nullptr};
const char NEEDS_FILE[] = "Start it in the field, with a file loaded.";
const char WAITS[] = "Close the menu: it begins as soon as Mario can walk.";
const char WAITS_FOR_TITLE[] = "It begins on the title screen, once the menu is closed.";

std::string GetLabel(const Button& button) {
    return button.text != nullptr ? shared::ToUtf8(shared::GetText(button.text)) : std::string(portTr(button.label));
}

/** Without a file these pages open over the title screen; the launcher comes before it. */
bool CanAsk(const Button& button) { return tools::IsInGame() || !button.needsGame; }

const char* GetWaiting() { return tools::IsInGame() ? WAITS : WAITS_FOR_TITLE; }

/** Null when it was asked for, otherwise why not. */
const char* Ask(const Button& button) {
    if (!CanAsk(button)) {
        return NEEDS_FILE;
    }
    s_Asked = button.action;
    return nullptr;
}

void DrawSection(const Section& section) {
    ImGui::PushID(section.label);
    bool isFirst = true, isWaiting = false, isLacking = false;
    for (const Button& button : section.buttons) {
        if (button.action == nullptr) {
            break;
        }
        const std::string label = GetLabel(button);
        if (!isFirst) {
            portui::sameLineOrButton(label.c_str());
        }
        isFirst = false;
        ImGui::BeginDisabled(!CanAsk(button));
        if (portui::button(label.c_str())) {
            Ask(button);
        }
        if (button.text != nullptr) {
            portLauncherTestItemHere(button.text);  // (the tests' click: in the launcher)
        }
        ImGui::EndDisabled();
        isLacking = isLacking || !CanAsk(button);
        isWaiting = isWaiting || s_Asked == button.action || (button.action == import_saves::OpenStart && import_saves::IsDropWaiting());
    }
    if (isWaiting) {
        portui::hint(GetWaiting());
    } else if (isLacking) {
        portui::hint(NEEDS_FILE);
    }
    ImGui::PopID();
}

int GetRows(const Section& section, PortPauseRow* out, int max) {
    int count = 0;
    for (int i = 0; i < 3 && count < max && section.buttons[i].action != nullptr; i++) {
        PortPauseRow row = {};
        row.note = section.note;
        snprintf(row.text, sizeof(row.text), "%s", GetLabel(section.buttons[i]).c_str());
        row.id = i;
        row.flags = CanAsk(section.buttons[i]) ? 0 : PORT_PAUSE_ROW_DIM;
        out[count++] = row;
    }
    return count;
}

const char* Act(const Section& section, int id, int dir) {
    if (dir != 0 || id < 0 || id >= 3 || section.buttons[id].action == nullptr) {
        return nullptr;
    }
    const char* const refusal = Ask(section.buttons[id]);
    return refusal != nullptr ? refusal : GetWaiting();
}

/** Paper Cut's pages take plain functions, so each section has its own. */
template <int INDEX>
struct Functions {
    static void Draw(int) { DrawSection(SECTIONS[INDEX]); }
    static int Rows(PortPauseRow* out, int max) { return GetRows(SECTIONS[INDEX], out, max); }
    static const char* Choose(int id, int dir) { return Act(SECTIONS[INDEX], id, dir); }
    static void Add() {
        static const PortPauseForm s_Form = {"Saves", SECTIONS[INDEX].label, Rows, Choose, PORT_PAUSE_FORM_OWN};
        portSettingsAddSection("Saves", SECTIONS[INDEX].label, SECTIONS[INDEX].note, 0, Draw, SECTIONS[INDEX].keywords);
        portPauseSetForm(SECTIONS[INDEX].label, &s_Form);
    }
};

template <int INDEX>
void AddFrom() {
    if constexpr (INDEX < SECTION_COUNT) {
        Functions<INDEX>::Add();
        AddFrom<INDEX + 1>();
    }
}

// In Paper Cut the files of the memory card add these (settings/features/saves.cpp and save_manager.cpp), which aren't in this
// program. Neither is what else they have: copies for the other releases and for Dolphin.
const bool s_IsAdded = [] {
    portSettingsDeclare("save_backups", 5, 0, 20);
    portSettingsAddSlider("Saves", "Backups kept",
                          "How many dated copies of each save file to keep, one made each time you save; past that, the "
                          "oldest goes. 0: none.",
                          0, "save_backups", 0, 20, "%d", "backup restore");
    AddFrom<0>();
    return true;
}();

features::EachFrame s_Frame([] {
    // (behind the settings page nobody would see it, nor could answer)
    if (s_Asked.load() == nullptr || portSettingsIsOpen() != 0) {
        return;
    }
    if (features::IsFieldFree() && !features::IsPageOpen()) {
        s_Asked.exchange(nullptr)();
    } else if (shared::IsTitleUp() && !game_ui::IsSheetOpen() && !game_ui::IsListOpen() && !shared::IsPageOpen() && !shared::IsSaving()) {
        shared::Run(s_Asked.exchange(nullptr));
    }
});

}  // namespace

bool paper_cut::PressSavesButton(const std::string& label) {
    for (const Section& section : SECTIONS) {
        for (const Button& button : section.buttons) {
            if (button.action != nullptr && button.text != nullptr && label == button.text) {
                return Ask(button) == nullptr;
            }
        }
    }
    return false;
}

}  // namespace pce
