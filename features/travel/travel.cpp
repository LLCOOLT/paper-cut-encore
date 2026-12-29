#include "travel.h"

#include <algorithm>
#include <cstdlib>
#include <cstring>
#include <iterator>
#include <set>

#include "game_ui/game_ui.h"  // (first: a header below has another gfx)

#include "encore/features.h"
#include "encore/open_world.h"
#include "explore_aids/ways.h"
#include "framework/kit.h"
#include "mode_kit/kit.h"
#include "framework/mode.h"
#include "framework/package.h"
#include "framework/scripts.h"
#include "hud/hud.h"
#include "online/online.h"
#include "port/discover.h"
#include "port/open_world.h"
#include "port/tr.h"
#include "pouch/gsw_event.h"
#include "pouch/pouch.h"
#include "pouch/switch.h"
#include "shared/menu_text.h"
#include "shared/places.h"
#include "shared/shared.h"
#include "star_haven/haven.h"
#include "star_haven/room_files.h"
#include "story_extras/people.h"
#include "travel/room_map.h"
#include "wld/fld/data/ui_data.h"
#include "wld/fld/gmap/manager.h"
#include "wld/fld/manager.h"
#include "wld/fld/maplink/manager.h"

extern "C" void portCoopNotice(const char* english);

namespace pce {
namespace travel {
namespace {

using namespace wld::fld;

std::map<std::string, Room> s_Rooms;
int s_File = -1;       // whose rooms these are
std::string s_Last;    // the room that was written down last

std::filesystem::path GetFile() { return shared::GetSaveFolder() / "travel.txt"; }

/** One line for each room: file, room, entrance, and its ways as "NAME>ROOM", with "!" before those Mario has used. */
void Read(int file) {
    s_Rooms.clear();
    s_File = file;
    const std::string key = std::to_string(file + 1) + " ";
    for (const std::string& line : shared::ReadLines(GetFile())) {
        if (line.compare(0, key.size(), key) != 0) {
            continue;
        }
        std::vector<std::string> parts;
        for (size_t start = key.size(); start < line.size();) {
            const size_t end = std::min(line.find(' ', start), line.size());
            parts.push_back(line.substr(start, end - start));
            start = end + 1;
        }
        if (parts.size() < 2) {
            continue;
        }
        Room& room = s_Rooms[parts[0]];
        room.entrance = parts[1] != "-" ? parts[1] : "";
        for (size_t i = 2; i < parts.size(); i++) {
            const size_t split = parts[i].find('>');
            if (split != std::string::npos) {
                const bool isUsed = parts[i][0] == '!';
                room.ways.push_back({parts[i].substr(isUsed ? 1 : 0, split - (isUsed ? 1 : 0)), parts[i].substr(split + 1), isUsed});
            }
        }
    }
}

void Write() {
    const std::string key = std::to_string(s_File + 1) + " ";
    std::vector<std::string> lines;
    for (const std::string& line : shared::ReadLines(GetFile())) {
        if (line.compare(0, key.size(), key) != 0) {
            lines.push_back(line);
        }
    }
    for (const auto& [name, room] : s_Rooms) {
        std::string line = key + name + " " + (room.entrance.empty() ? "-" : room.entrance);
        for (const Way& way : room.ways) {
            line += (way.isUsed ? " !" : " ") + way.name + ">" + way.room;
        }
        lines.push_back(line);
    }
    shared::WriteLines(GetFile(), lines);
}

/** Ways that nobody walks in by: they are only sailed as the boat, or belong to a scene (Paper Cut's kVehicleWays, kSceneWays). */
bool IsWalked(const std::string& room, const std::string& way) {
    static const std::set<std::string> s_Never = {
        "dou_11 w_bero",   "dou_02 e_bero_1", "dou_12 w_bero_1", "dou_12 e_bero_1", "dou_03 w_bero_1",
        "dou_03 e_bero_1", "dou_03 e_bero_2", "dou_03 s_bero",   "dou_09 n_bero",   "dou_09 e_bero_1",
        "dou_05 w_bero_1", "dou_05 w_bero_2", "muj_00 n_bero",   "gor_03 dokan_yuu", "gor_03 dokan_yuu_exit",
    };
    return s_Never.count(room + " " + way) == 0;
}

/** Mario can walk in a room he has just come to. */
void NoteRoom(const std::string& name) {
    maplink::Manager* links = g_Manager->m_MaplinkManager;
    const Room old = s_Rooms.count(name) != 0 ? s_Rooms[name] : Room();
    Room room;
    for (size_t i = 0; i < links->m_Count; i++) {
        maplink::LinkNode* link = links->m_Links[i];
        // The links of the kind "event" belong to scenes, and one that leads to its own room is the other end of a pipe.
        if (link == nullptr || link->nameOrNull() == nullptr || link->nextMapOrNull() == nullptr ||
            link->getType() == maplink::LINK_TYPE_EVENT || link->m_Name.find(' ') != std::string::npos || link->m_NextMap == name ||
            !IsWalked(name, link->m_Name)) {
            continue;
        }
        const bool isHere = link->m_Name == pouch::g_PouchData->beroName;
        const bool wasUsed = std::any_of(old.ways.begin(), old.ways.end(),
                                         [&](const Way& way) { return way.isUsed && way.name == link->m_Name; });
        if (room.entrance.empty() || isHere) {
            room.entrance = link->m_Name;
        }
        room.ways.push_back({link->m_Name, link->m_NextMap, isHere || wasUsed});
    }
    // Come by a scene's own way: the one he used last still stands.
    if (!old.entrance.empty() && room.entrance != pouch::g_PouchData->beroName && IsWalked(name, old.entrance)) {
        room.entrance = old.entrance;
    }
    s_Rooms[name] = room;
    Write();
}

/** The way that Mario leaves by is known from then on. */
void NoteWayOut() {
    const maplink::Manager* links = g_Manager != nullptr ? g_Manager->m_MaplinkManager : nullptr;
    if (links == nullptr || links->m_Step < maplink::Manager::STEP_EXIT_START || links->m_ExitLink.nameOrNull() == nullptr) {
        return;
    }
    const auto found = s_Rooms.find(s_Last);
    if (found == s_Rooms.end()) {
        return;
    }
    for (Way& way : found->second.ways) {
        if (!way.isUsed && way.name == links->m_ExitLink.nameOrNull()) {
            way.isUsed = true;
            Write();
        }
    }
}

const char NEVER[] = "NEVER";

/**
 * The stretches the story keeps Mario in, by its own events (Paper Cut's: fast_travel_pc.c): leaving an area, or one room of
 * it, is refused from `leaveFrom` until `leaveTo`, and arriving is let from `arriveFrom` on. Null: from the start.
 * They hold for the modes and the hub pipe; a trip to a room Mario has been in has its own rules (GetRefusal).
 */
const struct {
    const char* place;
    const char *leaveFrom, *leaveTo, *arriveFrom;
} STORY[] = {
    {"rsh", nullptr, NEVER, NEVER},               // the train's cars, only between stations
    {"gon", "STG1_13_01", "STG1_13_02", nullptr},  // 50 seconds to escape
    {"mri", "STG2_23", "STG2_24", nullptr},        // the time bomb
    {"tou", "STG3_00", "STG3_34", "STG3_34"},
    {"usu", "STG4_10_02", "STG4_15_02", nullptr},  // without his name
    {"gra", "STG4_10_02", "STG4_15_02", nullptr},
    {"jin", "STG4_10_02", "STG4_15_02", nullptr},
    {"muj", "STG5_10", "STG5_58", "STG5_63"},
    {"dou", "STG5_10", "STG5_58", "STG5_63"},
    {"hom", "STG6_00", "STG6_56", NEVER},
    {"eki", "STG6_00", "STG6_56", NEVER},
    {"pik", "STG6_00", "STG6_56", "STG6_56"},
    {"moo", "STG7_06", "STG7_50", "STG7_50"},
    {"aji", "STG7_06", "STG7_50", "STG9_02"},
    {"las", "STG8_14_01", "STG9_02", "STG8_00"},
    {"las_28", nullptr, "STG9_02", "STG9_02"},
    {"las_29", nullptr, "STG9_02", "STG9_02"},
    {"las_30", nullptr, "STG9_02", "STG9_02"},
};
// Rooms that are no part of the world to walk: scenes, minigames, the Pit, and Bowser's stages.
const char* const NOT_THE_WORLD[] = {"aaa", "dmo", "end", "sys", "yuu", "jon", "kpa"};

/** The story has come to `event`; null: it has from the start. */
bool IsReached(const char* event) {
    return event == nullptr || (strcmp(event, NEVER) != 0 && pce_HasStoryReached(event));
}

bool IsInWorld(const std::string& room) {
    return std::none_of(std::begin(NOT_THE_WORLD), std::end(NOT_THE_WORLD), [&](const char* area) { return GetArea(room) == area; });
}

bool IsBetween(const char* from, const char* to) { return IsReached(from) && !IsReached(to); }

bool StartsWith(const std::string& room, const char* area) { return room.compare(0, strlen(area), area) == 0; }

/** Where the story has Mario closed in, or where he isn't himself. */
bool IsFreeToLeave() {
    const pouch::PouchData& pouch = *pouch::g_PouchData;
    if (features::IsModeOn() || pouch.side != pouch::SIDE_MARIO || pouch.exParty != 0 ||
        (pouch.countDown.flags & pouch::COUNTDOWN_RUNNING) != 0 || !IsInWorld(GetRoom()) || IsBetween("STG8_END", "STG9_02")) {
        return false;
    }
    for (const auto& row : STORY) {
        if (row.leaveTo != nullptr && StartsWith(GetRoom(), row.place) && IsBetween(row.leaveFrom, row.leaveTo)) {
            return false;
        }
    }
    return true;
}

const char KEPT[] = "Not now: the story keeps Mario here.";
const char KEPT_NEAR[] = "Not now: the story keeps Mario in this area.";

bool IsNearTwilight(const std::string& room) { return StartsWith(room, "usu") || StartsWith(room, "gra") || StartsWith(room, "jin"); }

/**
 * Why Mario can't be taken to this room now, or null. As in Paper Cut any room he has been in will do, in the middle of a
 * chapter too, but those where a trip was seen to break the game (fast_travel_pc.c's kShutRooms and what stands before it).
 */
const char* GetArriveRefusal(const std::string& room) {
    if (!IsInWorld(room) || IsBetween("STG8_END", "STG9_02")) {
        return KEPT;
    }
    // The pipe to the sewers pushes Mario back while he has no name; among town, trail and steeple he goes freely.
    if (portOpenOn() == 0 && IsBetween("STG4_10", "STG4_15_02") && IsNearTwilight(GetRoom()) && !IsNearTwilight(room)) {
        return KEPT_NEAR;
    }
    // Poshley Heights only by the story's own first ride, and the train's cars only while its chapter lasts.
    if (portOpenOn() == 0 && StartsWith(room, "pik") && !IsReached("STG6_56") && !StartsWith(GetRoom(), "pik")) {
        return KEPT;
    }
    if (StartsWith(room, "rsh") && !IsBetween("STG6_00", "STG6_56")) {
        return KEPT;
    }
    if ((room == "las_26" || room == "las_29") && IsBetween("STG8_14_01", "STG9_02")) {
        return "The doors have shut behind Mario.";
    }
    return nullptr;
}

/** The Grotto's channel has no floor, only water: Mario arrives there as the boat (fast_travel_pc.c's boatRoom). */
const char BOAT_ROOM[] = "dou_10";
bool s_IsBoatDue = false;
features::EachFrame s_Boat([] {
    if (!s_IsBoatDue || !features::IsInGame() || GetRoom() != BOAT_ROOM || !features::IsFieldFree()) {
        return;
    }
    s_IsBoatDue = false;
    modes::RunScript("travel/travel.as", "travel::BecomeBoat");
});

bool MayArrive(const std::string& room) { return GetArriveRefusal(room) == nullptr; }

/** Whether the story lets Mario be in a town whose first visit this file has no record of. */
bool IsTownOpen(const std::string& room) {
    return IsInWorld(room) && std::none_of(std::begin(STORY), std::end(STORY), [&](const auto& row) {
               return StartsWith(room, row.place) && !IsReached(row.arriveFrom);
           });
}

// ---------------------------------------------------------------------------------------------------------------------
// The story's scenes on the way
// ---------------------------------------------------------------------------------------------------------------------

/**
 * Steps of the story that the walk out of a place passes (Paper Cut's kStops, fast_travel_story_pc.c): at exactly `event` a
 * trip first ends in `room`, whose scene waits there, unless it goes to one of the places on this side of it.
 */
const struct Stop {
    const char *event, *room, *entrance;
    const char* before;  // beginnings of rooms' names, with spaces between
} STOPS[] = {
    {"STG1_20", "hei_01", "w_bero", "nok hei_02 hei_03 hei_04 hei_05 hei_06 hei_07 hei_08 hei_09 hei_10 hei_11 hei_12"},
    {"STG2_26", "win_01", "e_bero", "mri"},
    {"STG3_34", "gor_03", "s_bero", "tou gor_04"},
    {"STG4_16", "tik_07", "n_bero", "usu gra jin tik_08"},
    {"STG5_59", "gor_00", "n_bero", "muj dou"},
    {"STG6_56", "gor_04", "s_bero", ""},
};

/**
 * Rooms whose scene plays as Mario comes in at exactly `event` (Paper Cut's kMid). Only a trip within the same area stops
 * there: anywhere else the step stays ahead of him, as on foot.
 */
const struct {
    const char *event, *room;
} SCENES[] = {
    {"STG1_31", "tik_04"},    {"STG1_32", "tik_03"},    {"STG1_END", "win_06"},   {"STG2_02", "mri_00"},
    {"STG2_03_02", "win_05"}, {"STG2_03_03", "win_03"}, {"STG2_03_05", "win_03"}, {"STG2_04", "win_04"},
    {"STG2_05", "win_04"},    {"STG2_05_02", "win_00"}, {"STG2_06", "win_00"},    {"STG2_07", "win_00"},
    {"STG2_10", "mri_01"},    {"STG2_11", "mri_01"},    {"STG2_12", "mri_04"},    {"STG2_12_01", "mri_03"},
    {"STG2_12_02", "mri_04"}, {"STG2_14", "mri_01"},    {"STG2_15_11", "mri_06"}, {"STG2_19", "mri_03"},
    {"STG2_21_06", "mri_14"}, {"STG2_23", "mri_15"},    {"STG2_23_01", "mri_01"}, {"STG2_24", "mri_01"},
    {"STG2_41", "gor_03"},    {"STG3_20_05", "tou_04"}, {"STG4_11_02", "usu_00"}, {"STG4_15_03", "usu_00"},
    {"STG5_19_01", "dou_01"}, {"STG5_29", "dou_11"},    {"STG5_31", "muj_11"},    {"STG5_32", "muj_12"},
    {"STG5_40", "muj_12"},    {"STG5_41", "muj_10"},
};

bool IsAt(const char* event) { return strcmp(pouch::g_PouchData->gswEvent, event) == 0; }

const char WALK_ON[] = "Not yet: a story scene waits in this room. Walk on first.";

/** The room, and the way into it, that a trip to `room` has to stop in first; an empty name: none. */
std::pair<std::string, std::string> FindStop(const std::string& room) {
    if (portOpenOn() != 0) {
        return {};
    }
    for (const Stop& stop : STOPS) {
        if (!IsAt(stop.event) || room == stop.room) {
            continue;
        }
        const std::string before = std::string(stop.before) + " ";
        for (size_t at = 0; at + 1 < before.size();) {
            const size_t end = before.find(' ', at);
            if (room.compare(0, end - at, before, at, end - at) == 0) {
                return {};
            }
            at = end + 1;
        }
        return {stop.room, stop.entrance};
    }
    for (const auto& scene : SCENES) {
        if (IsAt(scene.event) && GetArea(room) == GetArea(scene.room) && room != scene.room && GetRoom() != scene.room) {
            const auto found = s_Rooms.find(scene.room);
            // (a room he has never been in: the walk there is still ahead of him)
            return found != s_Rooms.end() ? std::make_pair(found->first, found->second.entrance) : std::pair<std::string, std::string>();
        }
    }
    return {};
}

/**
 * A trip between Poshley Heights and the rest of the world counts as a ride: the next real one starts from the
 * end where the train then is. The flags are those of the station's own departure (gor_04's evt_train, pik_00's), which on
 * the way back also has the arrival's in front of it.
 */
void RideTrain(const std::string& from, const std::string& to) {
    const auto isOnLine = [](const std::string& room) { return StartsWith(room, "hom") || StartsWith(room, "eki") || StartsWith(room, "rsh"); };
    const bool isOut = StartsWith(to, "pik");
    if (isOut == StartsWith(from, "pik") || isOnLine(from) || isOnLine(to) || !IsReached("STG6_56") || portOpenOn() != 0 ||
        features::IsModeOn()) {
        return;
    }
    pouch::Switch* const flags = pouch::g_Switch;
    flags->setGswf("GSWF_RSH_RND_NPC_INIT_TRG", true);
    flags->setGswf("GSWF_GOR_04_TRAIN_CLEARED", true);
    flags->setGswf("GSWF_HOM_TRAIN_RETURN", !isOut);
    flags->setGswf(isOut ? "GSWF_HOM_TRAIN_STOP_GOROTUKI" : "GSWF_HOM_TRAIN_STOP_PIKARY", false);
    flags->setGswf("GSWF_RSH_GOR_TOUCHAKU", false);
    flags->setGswf("GSWF_RSH_PIK_TOUCHAKU", false);
    flags->setGsw("GSW_HOM_TRAIN_SEQ", isOut ? 0 : 2);
    fprintf(stderr, "[travel] the train went %s\n", isOut ? "out" : "back");
}

/** Leaves for another room. */
bool Go(const std::string& room, const std::string& entrance) {
    if (!shared::IsFieldFree() || gmap::FindMapData(room.c_str(), "") == nullptr) {
        return false;
    }
    // By a way out made for this, as the modes and the maps of a mod have it.
    const bool isLeaving = people::GoTo(room.c_str(), entrance.c_str());
    if (isLeaving) {
        RideTrain(GetRoom(), room);
    }
    return isLeaving;
}

/** Where to go once the pages have closed. */
std::string s_NextRoom, s_NextEntrance;

void Choose(const std::string& room, const std::string& entrance) {
    s_IsBoatDue = room == BOAT_ROOM;
    s_NextRoom = room;
    s_NextEntrance = entrance;
    features::CloseAllPages();
}

struct Town {
    const char* room;
    const char* entrance;
    const char* event;  // from this point of the story on Mario has surely been there
};
const Town TOWNS[] = {
    {"gor_01", "s_bero", "STG0_07"}, {"nok_00", "w_bero", "STG1_END"},  {"win_00", "w_bero", "STG2_END"},
    {"tou_01", "a_door_mon", "STG3_END"}, {"usu_00", "e_bero", "STG4_END"}, {"muj_01", "w_bero", "STG5_END"},
    {"pik_00", "se_bero", "STG6_END"}, {"bom_02", "w_bero", "STG7_END"},
};

// The other rooms that everybody passes, from the step of the story by which Mario has surely been there (Paper Cut's kSeeds,
// fast_travel_pc.c): for a file that has no record of its rooms, such as an imported one.
const Town HUBS[] = {
    {"gor_00", "n_bero", "STG0_07"},   {"gor_02", "w_bero", "STG0_08"},  {"tik_01", "w_bero", "STG0_12"},  {"hei_00", "dokan_2", "STG1_01"},
    {"hei_01", "w_bero", "STG1_02"},   {"nok_00", "w_bero", "STG1_02"},  {"nok_01", "w_bero", "STG1_02"},  {"gon_00", "w_bero", "STG1_09"},
    {"win_00", "w_bero", "STG2_01"},   {"win_01", "w_bero", "STG2_02"},  {"mri_00", "w_bero", "STG2_03"},  {"tou_01", "a_door_mon", "STG3_10"},
    {"tou_07", "n_bero", "STG3_30"},   {"usu_01", "w_bero", "STG4_01"},  {"usu_00", "e_bero", "STG4_01"},  {"gra_00", "w_bero", "STG4_03"},
    {"jin_00", "w_bero", "STG4_09"},   {"muj_00", "e_bero", "STG5_11"},  {"muj_01", "w_bero", "STG5_16"},  {"pik_00", "se_bero", "STG6_50"},
    {"pik_01", "nw_bero", "STG6_50"},  {"bom_02", "w_bero", "STG7_02"},  {"moo_00", "w_bero", "STG7_06"},  {"las_00", "w_bero", "STG8_01"},
};

bool IsKnown(const Town& town) {
    return s_Rooms.count(town.room) != 0 || (pce_HasStoryReached(town.event) && IsTownOpen(town.room));
}

std::u16string GetRoomName(const std::string& room) {
    if (std::any_of(std::begin(TOWNS), std::end(TOWNS), [&](const Town& town) { return room == town.room; })) {
        return GetAreaName(room);
    }
    return explore_aids::GetRoomNameInList(room);
}

/**
 * The place of the Journal's map that a room belongs to. The map has more of them than the rooms' names have beginnings, as the
 * game's own mark of where Mario is shows (GetCurrentAreaIndex in game/src/wld/fld/manager.cpp, which knows only his room).
 */
std::string GetPlace(const std::string& room) {
    static const std::map<std::string, const char*> s_Others = {
        {"hei_02", "stn1"}, {"hei_03", "stn2"}, {"hei_04", "stn2"}, {"hei_05", "stn2"}, {"hei_06", "stn2"}, {"hei_07", "stn2"},
        {"hei_08", "stn2"}, {"hei_09", "stn2"}, {"hei_10", "stn2"}, {"hei_11", "stn2"}, {"hei_12", "stn2"}, {"win_04", "hou"},
        {"win_05", "hou"},  {"tou_01", "uro"},  {"pik_02", "sin"},  {"pik_03", "sin"},  {"bom_00", "bom1"}, {"bom_03", "bom1"},
        {"bom_04", "bom1"}, {"hom_00", "eki"},  {"gra_06", "jin"},  {"muj_10", "dou"},  {"muj_11", "dou"},  {"muj_12", "dou"},
    };
    const auto found = s_Others.find(room);
    if (found != s_Others.end()) {
        return found->second;
    }
    const std::string area = GetArea(room);
    return area == "jon" ? "tik" : area;
}

/** The place's name as the map has it. */
std::u16string GetPlaceName(const std::string& place) {
    const s32 index = wld::fld::data::GetAreaIndex(place);
    const wld::fld::data::UIMapData* const data = index < wld::fld::data::AREA_NUM ? wld::fld::data::GetUIMapPlace(index) : nullptr;
    return data != nullptr && data->texts[0] != nullptr ? hud::GetGameText(data->texts[0]) : GetAreaName(place + "_00");
}

/** The rooms of a place of the Journal's map that Mario can go to now, its town first; each with the way in. */
std::vector<std::pair<std::string, std::string>> GetRoomsOf(const std::string& place) {
    std::vector<std::pair<std::string, std::string>> rooms;
    for (const Town& town : TOWNS) {
        if (GetPlace(town.room) == place && IsKnown(town) && MayArrive(town.room) && GetRoom() != town.room) {
            rooms.emplace_back(town.room, town.entrance);
        }
    }
    const size_t towns = rooms.size();
    for (const auto& [name, room] : s_Rooms) {
        if (GetPlace(name) == place && !room.entrance.empty() && MayArrive(name) && name != GetRoom() &&
            (towns == 0 || rooms[0].first != name)) {
            rooms.emplace_back(name, room.entrance);
        }
    }
    for (const Town& hub : HUBS) {
        const auto isListed = [&hub](const auto& room) { return room.first == hub.room; };
        if (GetPlace(hub.room) == place && IsKnown(hub) && MayArrive(hub.room) && GetRoom() != hub.room &&
            std::none_of(rooms.begin(), rooms.end(), isListed)) {
            rooms.emplace_back(hub.room, hub.entrance);
        }
    }
    return rooms;
}

// The room asked for behind a scene of the story, the event that the scene waits at, and how long Mario has been free since.
struct {
    std::string room, entrance, event, stop;
} s_AfterStop;
int s_StopFrames = 0;

void Leave(const std::string& room, const std::string& entrance) {
    std::string next = room, way = entrance;
    const auto stop = FindStop(room);
    if (!stop.first.empty() && stop.first == GetRoom()) {
        shared::OpenText(features::ToWide(portTr(WALK_ON)));
        return;
    }
    if (!stop.first.empty()) {
        s_AfterStop = {room, entrance, pouch::g_PouchData->gswEvent, stop.first};
        next = stop.first;
        way = stop.second;
        fprintf(stderr, "[travel] %s first: a scene waits there at %s\n", next.c_str(), s_AfterStop.event.c_str());
    }
    fprintf(stderr, "[travel] to %s %s\n", next.c_str(), way.c_str());
    if (!Go(next, way)) {
        s_AfterStop = {};
        shared::OpenText(hud::GetText("TRAVEL_FAILED"));
    } else {
        portDiscoverUsed("fast_travel");
    }
}

/** Once the scene has moved the story on, the trip goes on; one that doesn't begin ends the trip there, and says why. */
void GoOnAfterStop() {
    if (s_AfterStop.room.empty() || (s_StopFrames == 0 && GetRoom() != s_AfterStop.stop && IsAt(s_AfterStop.event.c_str()))) {
        return;
    }
    const bool isOver = !IsAt(s_AfterStop.event.c_str());
    if (++s_StopFrames < (isOver ? 60 : 600)) {
        return;
    }
    const auto after = s_AfterStop;
    s_AfterStop = {};
    s_StopFrames = 0;
    if (!isOver) {
        portCoopNotice(WALK_ON);
    } else if (const char* const why = GetRefusal() != nullptr ? GetRefusal() : GetArriveRefusal(after.room)) {
        portCoopNotice(why);
    } else {
        Leave(after.room, after.entrance);
    }
}

shared::EachFrame s_Frame([] {
    if (!shared::IsInGame()) {
        s_File = -1;
        s_Last.clear();
        s_NextRoom.clear();
        return;
    }
    if (features::IsModeOn()) {
        s_AfterStop = {};
        return;
    }
    NoteWayOut();
    if (!shared::IsFieldFree()) {
        s_StopFrames = 0;
        return;
    }
    const int file = pouch::g_PouchData->config.saveSlot;
    if (file != s_File) {
        Read(file);
        s_Last.clear();
    }
    const std::string room = GetRoom();
    if (room != s_Last) {
        // A new file: the rooms of the one that was in its place go.
        if (s_Last.empty() && pouch::g_PouchData->startMode == pouch::START_NEW_GAME &&
            pouch::GetGswEventNo(pouch::g_PouchData->gswEvent, 0) <= pouch::GetGswEventNo("STG0_07", 0)) {
            s_Rooms.clear();
        }
        s_Last = room;
        if (!star_haven::IsHere()) {  // (which has a row of its own, while it is open)
            NoteRoom(room);
        }
    }
    if (!s_NextRoom.empty() && !features::IsPageOpen() && !game_ui::IsListOpen()) {
        const std::string next = s_NextRoom;
        s_NextRoom.clear();
        s_AfterStop = {};
        Leave(next, s_NextEntrance);
    }
    GoOnAfterStop();
});

}  // namespace

const std::map<std::string, Room>& GetRooms() { return s_Rooms; }
bool CanReach(const std::string& room) {
    return (s_Rooms.count(room) != 0 || IsKnownTown(room)) && IsInWorld(room) && MayArrive(room);
}
std::string GetRoom() { return pouch::g_PouchData->mapName; }
std::string GetArea(const std::string& room) { return room.substr(0, room.find('_')); }
bool CanLeave() { return IsFreeToLeave(); }

/**
 * A match of the Glitz Pit is booked, and Security comes through the locker room's door for Mario: he would be gone when
 * Mario comes back, and the match with him. The title match's booking also stands after its guard has been, while Mario
 * finds his way to the ring by himself.
 */
bool IsGuardComing() {
    const std::string room = GetRoom();
    pouch::Switch* const flags = pouch::g_Switch;
    if ((room != "tou_07" && room != "tou_08" && room != "tou_10") || !flags->getGswf("GSWF_TOU_MATCH_MAKE")) {
        return false;
    }
    if (IsAt("STG3_21")) {
        return flags->getGswf("GSWF_TOU_CHAMPION_OPENING");
    }
    return !IsBetween("STG3_20_02", "STG3_21") || !flags->getGswf("GSWF_TOU_CHAMPION_TRG");
}

const char* GetRefusal() {
    if (online::IsWorldShared() && !online::GetRoom().isHost()) {
        return "Playing together: the host travels, and everyone comes along.";
    }
    if ((pouch::g_PouchData->countDown.flags & pouch::COUNTDOWN_RUNNING) != 0) {
        return "Not while the timer runs.";
    }
    if (IsBetween("STG8_END", "STG9_02")) {
        return KEPT;
    }
    if (!IsInWorld(GetRoom())) {
        return "Not from here: walk to a room on the map first.";
    }
    // Professor Frankly's scene plays as the teleporter house's door closes behind Mario: no other way out stands for it.
    if (portOpenOn() == 0 && IsAt("STG7_26") && GetRoom() == "tik_00") {
        return "Not yet: walk out through the door first.";
    }
    return IsGuardComing() ? "Not yet: a match is booked. Go with the guard." : nullptr;
}

bool IsKnownTown(const std::string& room) {
    for (const Town& town : TOWNS) {
        if (room == town.room) {
            return IsKnown(town) && IsTownOpen(room);
        }
    }
    for (const Town& hub : HUBS) {
        if (room == hub.room) {
            return IsKnown(hub);
        }
    }
    return s_Rooms.count(room) != 0;
}

void RequestTravel(const std::string& room, const std::string& entrance) { Choose(room, entrance); }

/** How many ways into the room Mario can choose from. */
size_t CountKnown(const Room& room) {
    return std::count_if(room.ways.begin(), room.ways.end(),
                         [&](const Way& way) { return way.isUsed || way.name == room.entrance; });
}

/** The ways into a room that Mario has been in, each by where it leads; the way he took last first. */
void OpenEntrances(const std::string& room) {
    game_ui::ListPage page;
    page.title = [room] { return GetRoomName(room); };
    page.rows = [room] {
        std::vector<game_ui::ListRow> rows;
        const auto found = s_Rooms.find(room);
        if (found == s_Rooms.end()) {
            return rows;
        }
        const auto add = [&](const Way& way) {
            const std::u16string from = GetRoomName(way.room);
            if (from.empty() || (!way.isUsed && way.name != found->second.entrance)) {  // (one he never used may be locked)
                return;
            }
            rows.push_back({from, u"", features::ToWide(portTr("The way in that Mario arrives by.")),
                            [room, name = way.name] {
                                game_ui::CloseAllLists();
                                Choose(room, name);
                            }});
        };
        for (const Way& way : found->second.ways) {
            if (way.name == found->second.entrance) {
                add(way);
            }
        }
        for (const Way& way : found->second.ways) {
            if (way.name != found->second.entrance) {
                add(way);
            }
        }
        return rows;
    };
    game_ui::OpenList(page);
}

/** The rooms beside the known ones that Mario hasn't seen: dark, without a name. */
std::set<std::string> GetUnseen(const std::string& place) {
    std::set<std::string> unseen;
    for (const auto& [name, room] : s_Rooms) {
        for (const Way& way : room.ways) {
            if (GetPlace(name) == place && GetPlace(way.room) == place && s_Rooms.count(way.room) == 0 && IsInWorld(way.room) &&
                gmap::FindMapData(way.room.c_str(), "") != nullptr) {
                unseen.insert(way.room);
            }
        }
    }
    return unseen;
}

void OpenRoomList(const std::string& place) {
    game_ui::ListPage page;
    page.title = [place] { return GetPlaceName(place); };
    page.rows = [place] {
        std::vector<game_ui::ListRow> rows;
        for (const auto& [name, entrance] : GetRoomsOf(place)) {
            const auto found = s_Rooms.find(name);
            const size_t ways = found != s_Rooms.end() ? CountKnown(found->second) : 0;
            game_ui::ListRow row;
            row.name = GetRoomName(name);
            row.choose = [name = name, entrance = entrance, ways] {
                if (ways > 1) {
                    OpenEntrances(name);
                } else {
                    game_ui::CloseAllLists();
                    Choose(name, entrance);
                }
            };
            rows.push_back(row);
        }
        if (place == "gor" && star_haven::IsOpen() && !star_haven::IsHere()) {
            game_ui::ListRow row;
            row.name = features::ToWide(portTr("Star Haven"));
            row.choose = [] {
                game_ui::CloseAllLists();
                Choose(star_haven::ROOM, star_haven::ARRIVAL);
            };
            rows.push_back(row);
        }
        for (size_t i = GetUnseen(place).size(); i > 0; i--) {
            game_ui::ListRow row;
            row.name = u"???";
            row.help = features::ToWide(portTr("Mario hasn't been here yet."));
            row.isDim = true;
            rows.push_back(row);
        }
        return rows;
    };
    game_ui::OpenList(page);
}

/** The rooms where they lie to each other, or as a list where an area has no such map. */
bool OpenPlace(const std::string& place) {
    const auto known = GetRoomsOf(place);
    if (known.empty()) {
        return false;
    }
    std::vector<MapRoom> rooms;
    for (const auto& [name, entrance] : known) {
        MapRoom room;
        room.room = name;
        room.name = GetRoomName(name);
        room.choose = [name = name, entrance = entrance] {
            const auto found = s_Rooms.find(name);
            if (found != s_Rooms.end() && CountKnown(found->second) > 1) {
                OpenEntrances(name);
            } else {
                Choose(name, entrance);
            }
        };
        rooms.push_back(room);
    }
    if (GetPlace(GetRoom()) == place) {
        MapRoom here;
        here.room = GetRoom();
        here.name = GetRoomName(GetRoom());
        here.isHere = true;
        rooms.push_back(here);
    }
    for (const std::string& name : GetUnseen(place)) {
        MapRoom room;
        room.room = name;
        room.isUnseen = true;
        rooms.push_back(room);
    }
    // (Star Haven is in the list alone: it lies above every map.)
    if ((place == "gor" && star_haven::IsOpen()) ||
        !OpenRoomMap(GetPlaceName(place), rooms, [place] { OpenRoomList(place); })) {
        OpenRoomList(place);
    }
    return true;
}

bool IsIn(const std::string& place) { return GetPlace(GetRoom()) == place; }
bool HasRooms(const std::string& place) { return !GetRoomsOf(place).empty(); }

std::u16string GetAreaName(const std::string& room) {
    const std::string label = "TRAVEL_AREA_" + features::ToCapitals(GetArea(room));
    const std::u16string own = shared::GetGameAreaName(room);
    return !own.empty() ? own : features::FindText(label.c_str()) != nullptr ? hud::GetText(label.c_str()) : u"?";
}

}  // namespace travel
}  // namespace pce
