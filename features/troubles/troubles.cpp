// Several Troubles at once. The game knows one that Mario works on, by its number in GSW_IRI_NUM, and keeps marks of its own
// for each. So up to three can be held if the number changes at the right moment: in every room it is the one that has to do
// with the room, at the Trouble Center's desk the one that was chosen on the board, and otherwise the player's choice.
#include "encore/troubles.h"

#include <imgui.h>
#include <stdio.h>
#include <string.h>

#include <algorithm>
#include <sstream>
#include <string>
#include <vector>

#include "adventure_book/book.h"
#include "as/string.h"
#include "framework/kit.h"
#include "framework/mode.h"
#include "game_ui/game_ui.h"
#include "hud/hud.h"
#include "hud/keys.h"
#include "mode_kit/kit.h"
#include "msg/manager.h"
#include "msg/text_writer.h"
#include "paper_cut/comfort_setting.h"
#include "paper_cut/text_tags.h"
#include "port/settings.h"
#include "port/tr.h"
#include "port/discover.h"
#include "pouch/pouch.h"
#include "pouch/switch.h"
#include "settings_ui.h"
#include "travel/travel.h"
#include "wld/fld/data/ui_data.h"
#include "wld/fld/item/data.h"
#include "wld/fld/player/manager.h"
#include "your_troubles/trouble.h"

namespace pce {
namespace troubles {
namespace {

using adventure_book::Row;
using adventure_book::ShowList;
using adventure_book::ShowText;
using modes::FormatLabel;
using modes::GetText;

const int TROUBLE_COUNT = 30;
const size_t LIMIT = 3;
const char ACTIVE[] = "GSW_IRI_NUM";
// Where the game has the texts of the board.
const char TEXT_FILE[] = "gor_shop";

/** The rooms each Trouble has to do with, from the game's scripts; the client is in the first. */
const char* const ROOMS[TROUBLE_COUNT] = {
    "gor_02 gor_01",                                             // 1
    "gor_01 gor_02",
    "gor_02",
    "gor_02 gor_00 gor_01",
    "gor_01",
    "gor_00",
    "gon_08",
    "nok_01",
    "gor_01",
    "mri_01",                                             // 10
    "gor_03",
    "tik_06 jon_00 jon_01 jon_02 jon_03 jon_04 jon_05 jon_06",
    "tou_04 tou_05 tou_01 tou_06 gor_02",
    "nok_01 tik_12",
    "nok_00",
    "gor_01 gon_11",
    "usu_00 mri_01 nok_01",
    "gor_01",
    "gor_02 gor_03",
    "usu_01 gor_01",                                      // 20
    "dou_04",
    "rsh_03",
    "pik_00 tou_01 tou_04 tou_05",
    "tou_01",
    "bom_01 bom_02 pik_00 tou_01 gor_01",
    "bom_02",
    "pik_01",
    "win_00",
    "pik_00 pik_01",
    "bom_02 jon_00 jon_01 jon_02 jon_03 jon_04 jon_05 jon_06",                                             // 30
};

/** Ours, in the save: the Troubles that are held, the one Mario works on among them. */
std::string GetPlaceWord(size_t place) { return "GSW_PCE_TROUBLE_" + std::to_string(place + 1); }
std::vector<int> GetHeld() {
    std::vector<int> held;
    for (size_t i = 0; i < LIMIT; i++) {
        const int number = pouch::g_Switch->getGsw(GetPlaceWord(i).c_str());
        if (number >= 1 && number <= TROUBLE_COUNT) {
            held.push_back(number);
        }
    }
    return held;
}
void SetHeld(const std::vector<int>& held) {
    for (size_t i = 0; i < LIMIT; i++) {
        pouch::g_Switch->setGsw(GetPlaceWord(i).c_str(), i < held.size() ? held[i] : 0);
    }
}
bool IsHeld(int number) {
    const std::vector<int> held = GetHeld();
    return std::find(held.begin(), held.end(), number) != held.end();
}

int GetActive() { return pouch::g_Switch->getGsw(ACTIVE); }

const paper_cut::Setting s_IsSeveral("troubles_more"), s_HasNotes("trouble_notes");
bool IsOn() { return s_IsSeveral.IsOn(); }

// The one Mario works on as it was seen last, and whether the number is 0 only for the desk, so that another can be taken.
int s_Active = 0;
bool s_IsAtDesk = false;

bool HasRoom(int number, const std::string& map) { return strstr(ROOMS[number - 1], map.c_str()) != nullptr; }

bool s_IsListWanted = false;

/** Mario comes to another room. */
// Not proven in play: that the map's name changes before the room puts its people in their places.
void Enter(const std::string& map) {
    const int active = GetActive();
    if (active == 0 || active > TROUBLE_COUNT || HasRoom(active, map)) {
        return;
    }
    for (const int number : GetHeld()) {
        if (HasRoom(number, map)) {
            pouch::g_Switch->setGsw(ACTIVE, number);
            s_Active = number;
            return;
        }
    }
}

void Follow() {
    static std::string s_Map;
    static s64 s_PlayTime = 0;
    if (!adventure_book::IsOwnFile()) {
        s_Map.clear();
        s_Active = 0;
        s_IsAtDesk = false;
        return;
    }
    std::vector<int> held = GetHeld();
    if (!IsOn() && held.empty()) {
        s_Active = 0;
        return;
    }
    const pouch::PouchData* pouch = pouch::g_PouchData;
    const int active = GetActive();
    if (s_Map.empty() || pouch->playTime < s_PlayTime) {
        // A file has been loaded: what was seen before is of another one.
        s_Active = active;
        s_IsAtDesk = false;
    }
    s_PlayTime = pouch->playTime;
    if (active != 0) {
        if (!IsHeld(active) && active <= TROUBLE_COUNT && held.size() < LIMIT) {
            held.push_back(active);
            SetHeld(held);
            if (held.size() >= 2) {
                portDiscoverUsed("troubles_more");
            }
        }
        s_Active = active;
        s_IsAtDesk = false;
    } else if (!s_IsAtDesk && s_Active != 0) {
        // It is solved or given up.
        held.erase(std::remove(held.begin(), held.end(), s_Active), held.end());
        SetHeld(held);
        s_Active = 0;
    }
    if (active == 0 && !held.empty() && features::IsFieldFree()) {
        // The talk is over, and Mario goes on with another one.
        s_IsAtDesk = false;
        const int next = IsHeld(s_Active) ? s_Active : held.back();
        pouch::g_Switch->setGsw(ACTIVE, next);
        s_Active = next;
        Enter(pouch->mapName);
    }
    if (pouch->mapName != s_Map) {
        s_Map = pouch->mapName;
        Enter(s_Map);
    }
}
features::EachFrame s_Follow(Follow);

/** Whether the board's texts are there. They are loaded for this map if they aren't, which takes a moment. */
bool HasTexts() {
    static std::string s_LoadedFor;
    const std::u16string text = msg::AsChar16(msg::g_Manager->getText("irai_client_01"));
    if (!text.empty() && text != u" ") {
        return true;
    }
    const std::string map = pouch::g_PouchData->mapName;
    if (s_LoadedFor != map && features::IsFieldFree()) {
        s_LoadedFor = map;
        msg::g_Manager->loadFile(TEXT_FILE, 1);
    }
    return false;
}

std::string GetLabel(const char* what, int number) {
    char label[32];
    snprintf(label, sizeof(label), "irai_%s_%02d", what, number);
    return label;
}

/** All that Mario has taken: also the only one, with "several" off. */
std::vector<int> GetTaken() {
    std::vector<int> taken = GetHeld();
    const int active = GetActive();
    if (active >= 1 && active <= TROUBLE_COUNT && std::find(taken.begin(), taken.end(), active) == taken.end()) {
        taken.push_back(active);
    }
    return taken;
}

// ---- The notes on the map ----

// Not proven in play: that the map's explanation has room for the line.
void UpdateMap() {
    static adventure_book::Additions s_Notes;
    static std::vector<int> s_Shown;
    static int s_Frames = 0;
    if (++s_Frames % 30 != 0 || !features::IsInGame()) {
        return;
    }
    const std::vector<int> taken =
        s_HasNotes.IsOn() && adventure_book::IsOwnFile() ? GetTaken() : std::vector<int>();
    if (taken == s_Shown || (!taken.empty() && !HasTexts())) {
        return;
    }
    s_Shown = taken;
    s_Notes.clear();
    for (s32 i = 0; i < wld::fld::data::AREA_NUM; i++) {
        const wld::fld::data::UIMapData* place = wld::fld::data::GetUIMapData(i);
        if (place == nullptr || place->name == nullptr || place->texts[1] == nullptr) {
            continue;
        }
        std::string notes;
        for (const int number : taken) {
            // The place where the client is.
            if (strncmp(ROOMS[number - 1], place->name, 3) == 0) {
                notes += "\n" + FormatLabel("TROUBLES_NOTE", {GetText(GetLabel("client", number))});
            }
        }
        if (!notes.empty()) {
            s_Notes.put(place->texts[1], notes);
        }
    }
}
features::EachFrame s_UpdateMap(UpdateMap);

// ---- The list ----

void Choose(int number) {
    if (IsHeld(number)) {
        pouch::g_Switch->setGsw(ACTIVE, number);
        s_Active = number;
    }
    ShowText(FormatLabel("TROUBLES_CHOSEN", {GetText(GetLabel("contents", number))}));
}

void OpenList() {
    if (GetTaken().empty()) {
        ShowText(GetText("TROUBLES_NONE"));
        return;
    }
    ShowList(GetText("TROUBLES_WHICH"), [] {
        std::vector<Row> rows;
        for (const int number : GetTaken()) {
            const std::string text = GetText(GetLabel("contents", number));
            rows.push_back({number == GetActive() ? FormatLabel("TROUBLES_CURRENT", {text}) : text, [number] { Choose(number); }});
        }
        return rows;
    });
}
features::EachFrame s_List([] {
    static int s_Waited = 0;
    if (!s_IsListWanted || !features::IsFieldFree()) {
        s_Waited = 0;
        return;
    }
    // After three seconds it opens without the texts.
    if (HasTexts() || ++s_Waited > 90) {
        s_IsListWanted = false;
        OpenList();
    }
});

/** Under the switch on the settings page: which of them Mario works on. */
void DrawListButton(int) {
    ImGui::BeginDisabled(!features::IsInGame());
    if (portui::button(portTrLabel("Notes##troubles"))) {
        s_IsListWanted = true;
    }
    ImGui::EndDisabled();
    if (s_IsListWanted) {
        portui::hint("Close the menu: it begins as soon as Mario can walk.");
    }
}
features::EachFrame s_AddButton([] {
    static bool s_IsAdded = false;
    if (!s_IsAdded) {
        s_IsAdded = true;
        portSettingsSetBelow("troubles_more", DrawListButton);
    }
});

}  // namespace
}  // namespace troubles
}  // namespace pce

using namespace pce::troubles;

void pce_ChooseTrouble(s32 number) {
    if (number < 1) {
        pce::troubles::OpenBoardSoon();  // those that players wrote come after the game's own
        return;
    }
    if (!IsOn() || !pce::adventure_book::IsOwnFile()) {
        return;
    }
    if (IsHeld(number)) {
        // The desk speaks of it, and can cancel it.
        pouch::g_Switch->setGsw(ACTIVE, number);
        s_Active = number;
        s_IsAtDesk = false;
    } else if (GetActive() != 0 && GetHeld().size() < LIMIT) {
        // As if there were none: so it can be taken. Without it the one from before comes back when Mario walks again.
        s_IsAtDesk = true;
        pouch::g_Switch->setGsw(ACTIVE, 0);
    }
}

void pce_KeepTroubles(bool isBefore) {
    static std::vector<std::string> s_Flags;
    static std::vector<std::pair<std::string, s32>> s_Words;
    const std::string badge = wld::fld::item::GetCollectedFlag(as::string("ITEM_KEY_PIKKYORO_B2"));
    if (!isBefore) {
        for (const std::string& flag : s_Flags) {
            pouch::g_Switch->setGswf(flag.c_str(), true);
        }
        for (const auto& word : s_Words) {
            pouch::g_Switch->setGsw(word.first.c_str(), word.second);
        }
        s_Flags.clear();
        s_Words.clear();
        return;
    }
    s_Flags.clear();
    s_Words.clear();
    const int active = GetActive();
    for (const int number : GetHeld()) {
        if (number == active) {
            continue;  // this one is given up
        }
        char mark[8];
        snprintf(mark, sizeof(mark), "_%02d_", number);
        // "GSWF_IRI_FLAG_01_00", "GSWF_IRI_ITEM_01_HOUSE_KEY", "GSWF_IRI_09_TALK".
        for (const auto& flag : pouch::g_Switch->m_Gswf) {
            const std::string name = flag.first.c_str();
            if (flag.second && name.compare(0, 9, "GSWF_IRI_") == 0 && name.compare(0, 14, "GSWF_IRI_COMP_") != 0 &&
                name.find(mark, 8) < 14) {
                s_Flags.push_back(name);
            }
        }
        for (const auto& word : pouch::g_Switch->m_Gsw) {
            const std::string name = word.first.c_str();
            if (word.second != 0 && name.compare(0, 8, "GSW_IRI_") == 0 && name.find(mark, 7) == 7) {
                s_Words.push_back({name, word.second});
            }
        }
        if (number == 16 && pouch::g_Switch->getGswf(badge.c_str())) {
            s_Flags.push_back(badge);
        }
    }
}

bool pce_IsTroubleNear(s32 number) {
    if (!s_HasNotes.IsOn() || !pce::features::IsInGame() || pce::features::IsModeOn() || number < 1 || number > TROUBLE_COUNT) {
        return false;
    }
    std::istringstream rooms(ROOMS[number - 1]);
    for (std::string room; rooms >> room;) {
        if (pce::travel::CanReach(room)) {
            return true;
        }
    }
    return false;
}

bool pce_FocusTrouble(s32 number) {
    if (!IsOn() || !pce::adventure_book::IsOwnFile() || GetActive() == 0 || !IsHeld(number)) {
        return false;
    }
    pouch::g_Switch->setGsw(ACTIVE, number);
    s_Active = number;  // (so that it is this one that is gone when the scene ends it)
    return true;
}

bool pce_HoldsTrouble(s32 number) { return pce::features::IsInGame() && !pce::features::IsModeOn() && IsHeld(number); }
