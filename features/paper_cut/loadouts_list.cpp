// Paper Cut's page of badge loadouts over the Start menu's Badges page (port/badge_loadouts.h), in the game's own list: which of the
// file's four, and to wear it, to store the badges worn now in it, to name it and to share it as a code.
#include "loadouts_list.h"

#include <stdio.h>

#include <vector>

#include "framework/kit.h"
#include "framework/package.h"
#include "encore/features.h"
#include "game_ui/game_ui.h"
#include "new_items/items.h"
#include "pages/pages.h"
#include "paper_cut/text_tags.h"
#include "port/gameplus.h"
#include "port/loadout_codes.h"
#include "port/pause_forms.h"
#include "port/playbill.h"
#include "port/settings.h"
#include "port/tr.h"
#include "shared/shared.h"

namespace {

using pce::features::ToWide;
using pce::game_ui::ListPage;
using pce::game_ui::ListRow;

int s_Loadout = 0;
bool s_IsStoreAsked = false;  // the badges that it has are to be written over: A once more
bool s_IsCodeAsked = false;
std::string s_Answer;         // of the row that was chosen last, in the menu's language

std::u16string Tr(const char* english) { return ToWide(portTrGame(english)); }

std::string GetName(int loadout) {
    char name[PORT_LOADOUT_NAME] = "";
    portLoadoutGet(loadout, name, sizeof(name));
    return name[0] != '\0' ? name : std::string(portTrGame("Loadout")) + " " + std::to_string(loadout + 1);
}

template <typename... Values>
void Say(const char* english, Values... values) {
    char line[200];
    snprintf(line, sizeof(line), portTrGame(english), values...);
    s_Answer = line;
}

void Turn(int dir) {
    s_Loadout = (s_Loadout + dir + PORT_LOADOUT_COUNT) % PORT_LOADOUT_COUNT;
    s_IsStoreAsked = false;
    s_Answer.clear();
}

void Wear() {
    int cost = 0, found = 0;
    s_IsStoreAsked = false;
    switch (portLoadoutWearNow(s_Loadout, &cost, &found)) {
    case PORT_LOADOUT_WORN: Say("Wearing %d badges, %d BP.", found, cost); break;
    case PORT_LOADOUT_TOO_MANY_BP: Say("Needs %d BP: more than Mario has. Nothing changed.", cost); break;
    case PORT_LOADOUT_EMPTY: Say("%s", portTrGame("This loadout is empty: Store worn fills it.")); break;
    default: Say("%s", portTrGame("No game is being played.")); break;
    }
}

void Store() {
    if (portLoadoutGet(s_Loadout, nullptr, 0) > 0 && !s_IsStoreAsked) {
        s_IsStoreAsked = true;
        Say("%s", portTrGame("Press {A} again to store the badges worn now in this loadout."));
        return;
    }
    s_IsStoreAsked = false;
    const int stored = portLoadoutStore(s_Loadout);
    Say("Stored: %d badges.", stored);
    if (stored > 0) {  // (what the Playbill pays)
        portModeGoal(PB_BADGES, "loadout");
        portModeRank(PB_BADGES, 1);
    }
}

std::vector<ListRow> MakeRows() {
    if (s_IsCodeAsked && !pce::paper_cut::GetLoadoutCodeAnswer().empty()) {
        s_IsCodeAsked = false;
        s_Answer = pce::paper_cut::GetLoadoutCodeAnswer();
    }
    const auto add = [](std::vector<ListRow>* rows, const char* name, const char* help, std::function<void()> choose) {
        ListRow row;
        row.name = Tr(name);
        row.help = !s_Answer.empty() ? pce::paper_cut::ToGameText(s_Answer.c_str()) : *help != '\0' ? Tr(help) : ToWide(GetName(s_Loadout));
        row.choose = std::move(choose);
        rows->push_back(row);
        return &rows->back();
    };
    std::vector<ListRow> rows;
    if (portGameplus("badge_loadouts") == 0) {
        add(&rows, "Turn on Badge loadouts", "", [] {
            if (int* const isOn = portSettingsFind("badge_loadouts")) {
                *isOn = 1;
                portSettingsSave();
                Say("%s", portTrGame("Badge loadouts are on."));
            }
        });
        return rows;
    }
    int found = 0;
    const int badges = portLoadoutGet(s_Loadout, nullptr, 0), cost = portLoadoutCost(s_Loadout, &found);
    ListRow* const which = add(&rows, "Loadout", "Left and right: the file's four loadouts.", [] { Turn(1); });
    which->value = ToWide(GetName(s_Loadout));
    which->turn = Turn;
    ListRow* const wear = add(&rows, "Wear", "Wears this loadout in place of the badges worn now, when Mario's BP covers it.", Wear);
    if (badges > 0) {
        wear->value = ToWide(std::to_string(badges) + " / " + std::to_string(cost) + " BP");
    }
    wear->isDim = badges <= 0;
    add(&rows, "Store worn", "This loadout becomes the badges worn now.", Store);
    add(&rows, "Rename", "", [] {
        s_Answer.clear();
        portPauseTextOpen("Rename", GetName(s_Loadout).c_str(), PORT_LOADOUT_NAME - 1, PORT_PAUSE_CHARS_NAME, [](const char* text) {
            portLoadoutRename(s_Loadout, text);
        });
    });
    if (portLoadoutCodesOn() != 0) {
        add(&rows, "Share as code", "Copies this loadout as a short code to paste wherever you share it.", [] {
            s_Answer = portTrGame(pce::paper_cut::ShareLoadout(s_Loadout).c_str());
        })->isDim = badges <= 0;
        add(&rows, "Load code", "A friend's code, pasted or typed, in this loadout's place.", [] {
            s_Answer.clear();
            s_IsCodeAsked = true;  // (typed on a page of its own, so the answer comes later)
            pce::paper_cut::LoadLoadoutCode(s_Loadout);
        });
    }
    if (pce_GetOption("new_items.folding") != 0) {
        // (its pages stand over the field)
        add(&rows, "Fuse badges", "Combine two badges into one that does both, or split one back.", [] {
            pce::pages::Request(pce::new_items::OpenFolding);
            s_Answer = pce::shared::ToUtf8(pce::pages::GetText("NEW_ITEMS_FOLD_LATER"));
        });
    }
    return rows;
}

}  // namespace

void pce::paper_cut::OpenLoadouts() {
    s_IsStoreAsked = false;
    s_Answer.clear();
    ListPage page;
    page.title = [] { return Tr("Badge loadouts"); };
    page.rows = MakeRows;
    game_ui::OpenList(page);
}
