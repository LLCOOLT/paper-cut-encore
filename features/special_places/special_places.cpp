// A visit to a special place, as Paper Cut has it (port/src/common/special_places_pc.c): Mario, Peach or Bowser walks where
// the story has been, or a scene plays there once more. The mode's framework keeps the file and puts it back; what was picked
// up on the visit stays the player's. Any way out of the place's own rooms leads home, so that no visit runs on into the
// story: a scene's own end does, too.
#include <stdio.h>
#include <string.h>

#include <algorithm>
#include <map>
#include <set>
#include <string>
#include <utility>
#include <vector>

#include "../day_night/day_night.h"
#include "../framework/kit.h"
#include "../framework/mode.h"
#include "../mode_kit/kit.h"
#include "../trophy_shelf/trophy_shelf.h"
#include "fade/fade.h"
#include "places.h"
#include "port/daynight.h"
#include "port/labs.h"
#include "port/settings.h"
#include "port/tr.h"
#include "pouch/gsw_event.h"
#include "pouch/pouch.h"
#include "pouch/switch.h"
#include "wld/fld/item/data.h"
#include "wld/fld/item/item.h"
#include "wld/fld/item/manager.h"
#include "wld/fld/manager.h"
#include "wld/fld/maplink/manager.h"
#include "wld/fld/player/player.h"

extern "C" void portCoopNotice(const char* english);

namespace pce {
namespace special_places {
namespace {

using namespace modes;
namespace maplink = wld::fld::maplink;
using wld::fld::player::Player;
using pouch::SIDE_KOOPA;
using pouch::SIDE_MARIO;
using pouch::SIDE_PEACH;

const char MODE[] = "special_places";
const char OUT[] = "special_places.out";  // the script says that Bowser goes out of his hall
const char BUNK[] = "special_places.bunk";  // it says that Mario asks for the bed
/** No view shows the bedroom behind the left wall of Mario's house. */
const f32 BEDROOM_WALL = -12.0f;
const char* const MORE = "special_more";
const char* const BOWSER = "special_bowser";
const char* const PEACH = "special_peach";
const char* const PEACH_NOTE = "Peach's rooms: the door to the corridor leads back.";

const Place PLACES[] = {
    // Where a map has only entrances that belong to scenes, the entrance is a place on its floor.
    {"Mario's house", nullptr, "STG0_02", nullptr, "aaa_00", "*-8,3,-24,90", "aaa_00", SIDE_MARIO, nullptr},
    {"Bowser's Castle", BOWSER, "STG1_19_02", nullptr, "kpa_01", "*65,0,0,90", "kpa_01", SIDE_KOOPA,
     "Bowser's Castle: the far door leads back."},
    {"Bowser's stage 1", BOWSER, "STG2_25_04", nullptr, "kpa_02", "STG2_Koopa_Phase_2_enter", "kpa_02", SIDE_KOOPA, nullptr},
    {"Bowser's stage 2", BOWSER, "STG4_15_07", nullptr, "kpa_03", "enter", "kpa_03 kpa_04", SIDE_KOOPA, nullptr},
    {"Bowser's stage 3", BOWSER, "STG6_55_03", nullptr, "kpa_05", "STG6_Koopa_Phase2_enter", "kpa_05 kpa_06", SIDE_KOOPA, nullptr},
    {"Riverside Station", MORE, "STG6_56", nullptr, "hom_00", "n_bero_2", "hom_00 eki_", SIDE_MARIO, nullptr},
    {"Bowser's Castle: the first interlude", MORE, "STG1_19_02", "STG1_19", "kpa_00", "STG1_KoopaFirst_Phase1_enter",
     "kpa_00 kpa_01", SIDE_KOOPA, nullptr},
    {"Bowser meets Rawk Hawk", MORE, "STG6_55_04", "STG6_55_03", "kpa_07", "STG6_Koopa_Phase3_enter", "kpa_07", SIDE_KOOPA, nullptr},
    {"The voyage to Rogueport", MORE, "STG0_02", "STG0_02", "muj_20", "prologue", "muj_20 sys_01 gor_10", SIDE_MARIO, nullptr},
    {"The voyage to Keelhaul Key", MORE, "STG5_10", nullptr, "muj_20", "from_gor_00", "muj_20", SIDE_MARIO, nullptr},
    {"The blimp to Glitzville", MORE, "STG3_00", "STG3_34", "tou_20", "second", "tou_20 tou_00", SIDE_MARIO, nullptr},
    // (hom_10: this game shows both ways of the ride in hom_11 and hom_12)
    {"The Excess Express from outside", MORE, nullptr, nullptr, "", "", "", SIDE_MARIO, nullptr},
    {"The Excess Express at dusk", MORE, "STG6_56", nullptr, "hom_11", "init", "hom_11", SIDE_MARIO, nullptr},
    {"The Excess Express at night", MORE, "STG6_56", nullptr, "hom_12", "init", "hom_12", SIDE_MARIO, nullptr},
    {"The cannon to the Moon", MORE, "STG7_06", "STG7_05", "moo_03", "from_bom_01", "moo_03 moo_04", SIDE_MARIO, nullptr},
    {"The X-Nauts' flight", MORE, "STG7_07_01", "STG7_07_01", "moo_04", "from_aji_14", "moo_04", SIDE_MARIO, nullptr},
    {"The ending: the sea", MORE, "STG9_02", "STG8_END", "gor_12", "epilogue", "gor_12", SIDE_MARIO, nullptr},
    {"The ending: Peach at dawn", MORE, "STG9_02", "STG8_END", "muj_21", "epilogue", "muj_21", SIDE_MARIO, nullptr},
    {"The staff roll", MORE, "STG9_02", "STG9_00", "end_00", "staff_credit", "end_00", SIDE_MARIO, nullptr},
    {"The opening storybook", MORE, "STG0_02", nullptr, "dmo_00", "demo_op_short", "dmo_00", SIDE_MARIO, nullptr},
    {"The digest movie", MORE, nullptr, nullptr, "", "", "", SIDE_MARIO, nullptr},  // (on no disc)
    {"The Pirate's Grotto's wave run", MORE, "STG5_30", nullptr, "dou_10", "n_bero", "dou_10", SIDE_MARIO, nullptr},
    {"The Excess Express: morning", MORE, "STG6_56", "STG6_01", "rsh_02", "w_bero", "rsh_", SIDE_MARIO, nullptr},
    {"The Excess Express: afternoon", MORE, "STG6_56", "STG6_08", "rsh_02", "w_bero", "rsh_", SIDE_MARIO, nullptr},
    {"The Excess Express: night", MORE, "STG6_56", "STG6_14", "rsh_02", "w_bero", "rsh_", SIDE_MARIO, nullptr},
    {"Peach's room", PEACH, "STG1_19", "STG5_00", "aji_16", "e_bero", "aji_16 aji_15", SIDE_PEACH, PEACH_NOTE},
    {"TEC's room", PEACH, "STG1_19", "STG5_00", "aji_17", "w_bero", "aji_17 aji_09", SIDE_PEACH, PEACH_NOTE},
    {"Grodus's office", PEACH, "STG1_19", "STG5_00", "aji_10", "w_bero", "aji_10 aji_11", SIDE_PEACH, PEACH_NOTE},
    {"The X-Nauts' lab", PEACH, "STG6_18", "STG5_00", "aji_06", "s_bero", "aji_06", SIDE_PEACH, PEACH_NOTE},
    {"The X-Nauts' locker room", PEACH, "STG3_34", "STG5_00", "aji_09", "s_bero", "aji_09 aji_17", SIDE_PEACH, PEACH_NOTE},
};

int s_Wanted = -1;     // asked for; the mode begins when Mario can go
int s_WaitFrames = 0;  // the mode asked for has this long to begin
int s_Visited = -1;
bool s_IsThere = false, s_IsLeaving = false;

bool IsInRooms(const Place& place, const std::string& room) {
    std::string rooms = place.rooms;
    for (size_t at = 0; at < rooms.size();) {
        const size_t end = std::min(rooms.find(' ', at), rooms.size());
        if (room.compare(0, end - at, rooms, at, end - at) == 0) {
            return true;
        }
        at = end + 1;
    }
    return false;
}

// ---------------------------------------------------------------------------------------------------------------------
// What is found on the visit
// ---------------------------------------------------------------------------------------------------------------------

std::map<std::string, std::string> s_Lying;  // the items that lie in the place, by the flag that says they were taken
std::vector<std::pair<std::string, std::string>> s_Found;

/** The save's flag that says the item was taken: a script gives it one, the map's own items have it by their place. "": none. */
std::string GetTakenFlag(const wld::fld::item::Item& item) {
    if (!item.m_GetFlag.empty()) {
        return item.m_GetFlag.c_str();
    }
    const auto* const place = static_cast<const wld::fld::item::DisposData*>(item.m_Dispos);
    if (place == nullptr) {
        return "";
    }
    if (place->getFlag != nullptr) {
        return strncmp(place->getFlag, "GSWF_", 5) == 0 ? place->getFlag : "";  // (the others are the area's own and are forgotten)
    }
    return wld::fld::item::MakeDisposGetFlag(place->map, place->name);
}

void WatchItems() {
    for (wld::chr::Chr& chr : wld::fld::item::g_Manager->m_ChrList) {
        const auto& item = static_cast<const wld::fld::item::Item&>(chr);
        const std::string flag = GetTakenFlag(item);
        if (item.m_Data != nullptr && item.m_Data->id != nullptr && !flag.empty() && !pouch::g_Switch->getGswf(flag.c_str())) {
            s_Lying[flag] = item.m_Data->id;
        }
    }
    for (auto it = s_Lying.begin(); it != s_Lying.end();) {
        if (pouch::g_Switch->getGswf(it->first.c_str())) {
            fprintf(stderr, "[special] picked up: %s (%s)\n", it->second.c_str(), it->first.c_str());
            s_Found.push_back(*it);
            it = s_Lying.erase(it);
        } else {
            ++it;
        }
    }
}

bool s_HasRested = false;  // on the top bunk of Mario's house

/** As a night at an inn: everybody's HP and FP. */
void Refresh() {
    pouch::PouchData& pouch = *pouch::g_PouchData;
    pouch.hp = pouch.maxHp;
    pouch.fp = pouch.maxFp;
    for (pouch::PouchParty& partner : pouch.party) {
        partner.hp = partner.maxHp;
    }
}

/** Once the file is back. */
void KeepFinds() {
    if (s_HasRested) {
        s_HasRested = false;
        Refresh();
    }
    for (const auto& [flag, item] : s_Found) {
        if (!pouch::g_Switch->getGswf(flag.c_str()) && pouch::g_PouchData->getItem(item.c_str())) {
            pouch::g_Switch->setGswf(flag.c_str(), true);
            fprintf(stderr, "[special] kept: %s (%s)\n", item.c_str(), flag.c_str());
        }
    }
    s_Found.clear();
}

// ---------------------------------------------------------------------------------------------------------------------
// The visit
// ---------------------------------------------------------------------------------------------------------------------

/** The room that the way out leads to, "" while nobody leaves. */
std::string GetNextRoom() {
    const maplink::Manager* links = maplink::g_Instance;
    if (links == nullptr || links->m_Step < maplink::Manager::STEP_FIELD || links->m_Step > maplink::Manager::STEP_EXIT_END ||
        (links->m_Step < maplink::Manager::STEP_EXIT_START && (links->m_Flags & maplink::Manager::FLAG_EXIT) == 0)) {
        return "";
    }
    const char* next = links->m_ExitLink.nextMapOrNull();
    return next != nullptr ? next : "";
}

void End(const char* why) {
    fprintf(stderr, "[special] %s: %s\n", PLACES[s_Visited].name, why);
    s_IsLeaving = true;
    features::LeaveMode();
}

void Watch() {
    const maplink::Manager* links = maplink::g_Instance;
    if (links == nullptr || !wld::fld::g_Manager->m_MapLoaded || links->m_Step < maplink::Manager::STEP_ENTER) {
        return;
    }
    const Place& place = PLACES[s_Visited];
    const std::string room = pouch::g_PouchData->mapName;
    s_IsThere = s_IsThere || room == place.map;
    if (!s_IsThere) {
        return;
    }
    WatchItems();
    Player* const player = features::GetPlayer();
    if (s_Visited == 0 && player != nullptr && player->m_Position.get_x() < BEDROOM_WALL) {
        player->setPos(BEDROOM_WALL, player->m_Position.get_y(), player->m_Position.get_z());
    }
    const std::string next = GetNextRoom();
    if (!next.empty() && !IsInRooms(place, next)) {
        End("its way out goes home");
    } else if (GetScriptValue(OUT) == "1") {
        End("its way out goes home");
    } else if (IsStopHeld()) {
        End("left");
    } else if (room == "end_00" && strcmp(pouch::g_PouchData->gswEvent, place.stage) != 0) {
        End("over");  // (the credits would end on the title)
    }
}

FrameFunction s_Frame([](bool) {
    wld::fld::Manager* const field = wld::fld::g_Manager;
    if (!features::IsModeOn() || field == nullptr) {
        if (s_WaitFrames > 0 && --s_WaitFrames == 0) {
            s_Wanted = -1;
        }
        if (s_Visited >= 0) {
            s_Visited = -1;
            day_night::HoldHour("", 0.0f);
            s_Lying.clear();
        }
        s_IsLeaving = false;
        return;
    }
    if (s_Visited < 0) {
        return;
    }
    if (!s_IsLeaving) {
        Watch();
        return;
    }
    // In the middle of a way out, too, the map ends as it does for a game over; the framework then starts the player's own.
    const maplink::Manager* links = maplink::g_Instance;
    fade::Fade* const fade = fade::g_Manager->getFade(fade::CH_Field);
    if ((fade == nullptr || fade->isEnd()) && field->m_MapLoaded && links != nullptr && links->m_Step >= maplink::Manager::STEP_ENTER) {
        field->m_ExitRequest = true;
    }
});

bool IsBunkAsked() { return !GetScriptValue(BUNK).empty(); }

/** Mario walks about the house, reads what the trophies on its furniture are for, and can rest on the top bunk. */
void StayAtHome() {
    WaitFor(
        [] { return trophy_shelf::IsAsked() || IsBunkAsked(); },
        [] {
            if (trophy_shelf::IsAsked()) {
                Say(trophy_shelf::TakeText(), StayAtHome);
                return;
            }
            SetScriptValue(BUNK, "");
            Ask(portTrGame("Take a rest on the top bunk?"), {portTrGame("Rest")}, [](int row) {
                if (row != 0) {
                    StayAtHome();
                    return;
                }
                Call("special_places::Rest", [] {
                    s_HasRested = true;
                    Refresh();
                    portDayNightSlept();
                    fprintf(stderr, "[special] rested on the top bunk\n");
                    StayAtHome();
                });
            }, "SPECIAL_PLACES_NOT_NOW");
        },
        true);
}

void Arrive(bool isThere) {
    if (s_Visited < 0) {
        return;  // left before Mario had arrived
    }
    const Place& place = PLACES[s_Visited];
    if (!isThere) {
        s_Visited = -1;
        Say(GetText("SPECIAL_PLACES_CLOSED"));
        return;
    }
    const auto stay = [] { WaitFor([] { return false; }, nullptr, true); };  // the frame function above ends it
    if (place.note != nullptr) {
        portCoopNotice(place.note);
    }
    if (strcmp(place.map, "aaa_00") == 0) {
        SetScriptValue(BUNK, "");
        const int* const bunk = portSettingsFind("mario_bunk");
        SetScriptValue("special_places.has_bunk", bunk != nullptr && *bunk != 0 && portLabOn("mario_bunk") ? "1" : "");
        Call("special_places::ShowInside", [] {
            if (trophy_shelf::Collect() > 0) {
                Call("special_places::SetTrophies", StayAtHome);
            } else {
                StayAtHome();
            }
        });
    } else if (place.note != nullptr && place.side == SIDE_KOOPA) {
        Call("special_places::KeepHall", stay);
    } else {
        stay();
    }
}

Mode s_Mode(MODE, [] {
    s_Visited = s_Wanted >= 0 ? s_Wanted : 0;  // from the list of modes, without a choice, it is Mario's house
    s_Wanted = -1;
    s_WaitFrames = 0;
    s_IsThere = s_IsLeaving = false;
    s_Lying.clear();
    s_Found.clear();
    s_HasRested = false;
    SetScriptValue(OUT, "");
    AfterMode(KeepFinds);
    const Place& place = PLACES[s_Visited];
    // This game has painted the third ride by daylight; the GameCube version's is the ride at night.
    if (strcmp(place.map, "hom_12") == 0) {
        day_night::HoldHour(place.map, 22.0f);
    }
    fprintf(stderr, "[special] trip: %s (%s %s)\n", place.name, place.map, place.entrance);
    if (place.stage != nullptr) {
        pouch::GswEvent().set_v_direct(place.stage);
    }
    pouch::g_PouchData->requestSide = place.side;
    GoTo(place.map, place.entrance, Arrive);
});

}  // namespace

const Place& GetPlace(int number) { return PLACES[number]; }
int CountPlaces() { return static_cast<int>(sizeof(PLACES) / sizeof(PLACES[0])); }

void Visit(int number) {
    s_Wanted = number;
    s_WaitFrames = 1800;
    features::RequestMode(MODE);
}

int GetVisited() { return features::IsModeOn() ? s_Visited : s_Wanted; }

void Leave() {
    if (features::IsModeOn() && s_Visited >= 0 && !s_IsLeaving) {
        End("left from the map");
    }
}

}  // namespace special_places
}  // namespace pce
