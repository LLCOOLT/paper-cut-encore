// What Paper Cut puts on the Journal's map with Fast travel on (port/fast_travel.h, special_places.h): the trip to a place
// Mario has been to, the special places that the story leaves behind, and the straight way to Rogueport. The trips are
// features/travel's, a visit to a special place is the mode of that name, which gives the file back as it was.
#include "encore/journal_map.h"

#include <string>
#include <vector>

#include "encore/open_world.h"
#include "encore/story.h"
#include "framework/kit.h"
#include "framework/mode.h"
#include "framework/package.h"
#include "hud/hud.h"
#include "pause_tabs/sheet_keys.h"
#include "port/mode_lending.h"
#include "port/ap_native.h"
#include "port/discover.h"
#include "port/fast_travel.h"
#include "port/gameplus.h"
#include "port/labs.h"
#include "port/open_world.h"
#include "port/settings.h"
#include "port/special_places.h"
#include "port/tr.h"
#include "pouch/gsw_event.h"
#include "pouch/pouch.h"
#include "special_places/places.h"
#include "tool_kit/tools.h"
#include "tool_kit/world.h"
#include "travel/travel.h"
#include "ui/hud/win_root.h"
#include "world_open.h"

namespace {

using namespace pce;

std::string s_Under;     // the map's place under the cursor, by the area's name ("gor")

bool IsSet(const char* key) {
    const int* const value = portSettingsFind(key);
    return value != nullptr && *value != 0;
}

// In an open world a way can lead where no way leads back from: the map always takes Mario home.
bool IsHomeOffered() { return (IsSet("travel_home") && portLabOn("warp_home")) || portOpenWayHome() != 0; }

// An open world's rides that go only once. The map takes Mario home from their far end too, so it takes him there again.
struct Shore {
    int chapter;
    const char *from, *to;  // the steps of its story in which nothing else leads there
    const char *room, *entrance;
};
const Shore SHORES[] = {
    {5, "STG5_10", "STG5_58", "muj_00", "e_bero"},  // Flavio's ship is wrecked
    {7, "STG7_06", "STG7_26", "moo_00", "w_bero"},  // the cannon was fired
};

/** Those Mario can go back to: he is in Rogueport, and their story is under way. */
std::vector<const Shore*> GetShoresLeft() {
    std::vector<const Shore*> shores;
    if (portOpenWayHome() == 0 || travel::GetArea(travel::GetRoom()) != "gor") {
        return shores;
    }
    const auto getStep = [](const char* event) { return paper_cut::GetStoryStep(pouch::pce_FindStoryEvent(event)); };
    for (const Shore& shore : SHORES) {
        const int story = portOpenChapterStory(shore.chapter);
        if (story >= getStep(shore.from) && story < getStep(shore.to)) {
            shores.push_back(&shore);
        }
    }
    return shores;
}

void GoBack() {
    const std::vector<const Shore*> shores = GetShoresLeft();
    if (shores.size() == 1) {
        travel::RequestTravel(shores[0]->room, shores[0]->entrance);
        return;
    }
    features::Page page;
    page.text = [] { return hud::GetText("TRAVEL_TITLE"); };
    page.rows = [shores] {
        std::vector<features::Page::Row> rows;
        for (const Shore* const shore : shores) {
            rows.push_back({travel::GetAreaName(shore->room), [shore] { travel::RequestTravel(shore->room, shore->entrance); }});
        }
        return rows;
    };
    features::OpenPage(page);
}

bool HasSpecialPlaces() {
    for (int i = 0; i < portSpecialCount(); i++) {
        if (portSpecialSeen(i)) {
            return true;
        }
    }
    return false;
}

void OpenSpecialPlaces() {
    features::Page page;
    page.text = [] { return features::ToWide(portTr("Special places")); };
    page.rows = [] {
        std::vector<features::Page::Row> rows;
        for (int i = 0; i < portSpecialCount(); i++) {
            if (portSpecialSeen(i)) {
                rows.push_back({features::ToWide(portTrGame(portSpecialName(i))), [i] {
                    features::CloseAllPages();
                    const char* const why = portSpecialRequest(i);
                    if (why != nullptr) {
                        tools::Notify(features::ToWide(portTr(why)));
                    }
                }});
            }
        }
        return rows;
    };
    features::OpenPage(page);
}

bool s_IsLeaving = false;

features::EachFrame s_Frame([] {
    if (s_IsLeaving && features::IsFieldFree()) {
        s_IsLeaving = false;
        special_places::Leave();
    }
});

}  // namespace

/** The cursor of the Journal's map is on the place `area`, or on none (null). */
void pce_JournalMapPlace(const char* area) { s_Under = area != nullptr ? area : ""; }

/** (what can't be done now says why and leaves the map open) */
u32 pce_JournalMapKeys(u32 trigger) {
    if (!portTravelOn() && !portOpenWayHome()) {
        return trigger;
    }
    const auto show = [&trigger](sheet_keys::Slot slot, const char* label, u32 button) {
        if (sheet_keys::Show(slot, hud::GetText(label), true)) {
            trigger |= button;
        }
    };
    if (portSpecialVisiting() >= 0) {
        show(sheet_keys::RIGHT_TOP, "TRAVEL_KEY_BACK", ui::hud::WIN_KEY_R);
        if ((trigger & ui::hud::WIN_KEY_R) != 0) {
            s_IsLeaving = true;
            return ui::hud::WIN_KEY_CLOSE;
        }
        return trigger & ~(ui::hud::WIN_KEY_A | ui::hud::WIN_KEY_X);
    }
    const bool isFree = portTravelOn();
    if (isFree) {
        show(sheet_keys::LEFT_TOP, "TRAVEL_KEY_GO", ui::hud::WIN_KEY_A);
    }
    if (isFree && HasSpecialPlaces()) {
        show(sheet_keys::LEFT_BOTTOM, "TRAVEL_KEY_SPECIAL", ui::hud::WIN_KEY_X);
    }
    const bool isBack = !GetShoresLeft().empty();  // in Rogueport, so the key has nothing else to do
    if (isBack || IsHomeOffered()) {
        show(sheet_keys::RIGHT_TOP, isBack ? "TRAVEL_KEY_BACK" : "TRAVEL_KEY_HOME", ui::hud::WIN_KEY_R);
    }
    const bool isGo = isFree && (trigger & ui::hud::WIN_KEY_A) != 0;
    const bool isSpecial = isFree && !isGo && (trigger & ui::hud::WIN_KEY_X) != 0 && HasSpecialPlaces();
    const bool isHome = !isGo && !isSpecial && (trigger & ui::hud::WIN_KEY_R) != 0 && (isBack || IsHomeOffered());
    if (!isGo && !isSpecial && !isHome) {
        return trigger;
    }
    const char* const why = isHome && !isBack ? portTravelHomeRequest() : portTravelDepartRefusal();
    if (why != nullptr) {
        tools::Notify(features::ToWide(portTr(why)));
        return 0;
    }
    if (isGo && s_Under.empty()) {
        return 0;  // the cursor is between the places
    }
    if (isGo && !travel::HasRooms(s_Under)) {
        const bool isHere = travel::IsIn(s_Under);
        tools::Notify(isHere ? features::ToWide(portTr("Mario is there already.")) : hud::GetText("TRAVEL_NOT_YET"));
        return 0;
    }
    if (isGo) {
        tools::WhenFree([] { travel::OpenPlace(s_Under); });
    } else if (isSpecial) {
        tools::WhenFree(OpenSpecialPlaces);
    } else if (isBack) {
        tools::WhenFree(GoBack);
    }
    return ui::hud::WIN_KEY_CLOSE;
}

extern "C" {

int portTravelOn(void) { return portGameplus("fast_travel") != 0 ? 1 : 0; }

const char* portTravelHomeRequest(void) {
    if (const char* const why = portTravelDepartRefusal()) {
        return why;
    }
    if (travel::GetRoom() == "gor_01") {
        return "Mario is there already.";
    }
    portDiscoverUsed("warp_home");
    travel::RequestTravel("gor_01", "s_bero");
    return nullptr;
}

// --- Special places ---

// (the two rows without rooms: the remake hasn't got them)
int portPcApSpecialHere(int index) {
    return index >= 0 && index < portSpecialCount() && special_places::GetPlace(index).map[0] != '\0' ? 1 : 0;
}

int portSpecialCount(void) { return special_places::CountPlaces(); }

const char* portSpecialName(int i) { return i >= 0 && i < portSpecialCount() ? special_places::GetPlace(i).name : ""; }

int portSpecialSeen(int i) {
    if (i < 0 || i >= portSpecialCount() || !features::IsInGame()) {
        return 0;
    }
    const special_places::Place& place = special_places::GetPlace(i);
    // (a Paper Cut Archipelago slot's file: only a place the slot has found)
    if (place.seen == nullptr || portPcApLocked(PORT_PCAP_SPECIAL, i) || (place.setting != nullptr && !IsSet(place.setting))) {
        return 0;
    }
    return pce_HasStoryReached(place.seen) ? 1 : 0;
}

const char* portSpecialRefusal(int) { return portTravelDepartRefusal(); }

const char* portSpecialRequest(int i) {
    if (!portSpecialSeen(i)) {
        return "Not seen in the story yet.";
    }
    if (const char* const why = portSpecialRefusal(i)) {
        return why;
    }
    special_places::Visit(i);
    return nullptr;
}

int portSpecialVisiting(void) { return features::IsModeOn() ? special_places::GetVisited() : -1; }

int portSpecialLending(void) { return portSpecialVisiting() >= 0 ? PORT_LEND_MAP : 0; }

const char* portSpecialLeave(void) {
    if (portSpecialVisiting() < 0) {
        return "Mario hasn't been here yet.";
    }
    special_places::Leave();
    return nullptr;
}

}  // extern "C"
