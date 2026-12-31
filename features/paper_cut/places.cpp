// Where Mario is, the rooms this file has seen and the areas' names, as Paper Cut's own code asks for them
// (port/include/port/area_maps.h, map_edits.h, game_wait.h, overlay). The area's map itself is made by the shared
// area_maps_build_pc.c, which asks the first functions here.
#include <stdio.h>
#include <string.h>

#include <map>
#include <set>
#include <string>
#include <utility>
#include <vector>

#include "collision/mesh/mesh_data.h"
#include "collision/manager.h"
#include "finds/rooms.h"
#include "encore/original_rules.h"
#include "framework/kit.h"
#include "hud/hud.h"
#include "mode_kit/kit.h"
#include "port/area_maps.h"
#include "port/game_wait.h"
#include "port/gameplay.h"
#include "port/gameplus.h"
#include "port/map_edits.h"
#include "port/remake_maps.h"
#include "pouch/gsw_event.h"
#include "pouch/pouch.h"
#include "pouch/switch.h"
#include "shared/shared.h"
#include "travel/travel.h"
#include "wld/fld/player/player.h"

namespace {

const char WAYS_FILE[] = "area_ways.txt";

typedef std::pair<std::string, std::string> Way;  // from this room to that one
std::map<int, std::set<Way>>& GetWays() {
    // One line for each: the file from 1 on, the room and the next one.
    static std::map<int, std::set<Way>> s_Ways = [] {
        std::map<int, std::set<Way>> ways;
        for (const std::string& line : pce::features::ReadLines(WAYS_FILE)) {
            int file = 0;
            char from[64], to[64];
            if (sscanf(line.c_str(), "%d %63s %63s", &file, from, to) == 3) {
                ways[file].insert({from, to});
            }
        }
        return ways;
    }();
    return s_Ways;
}

/** The number of the file being played, from 1 on; 0 for none. */
int GetFile() {
    return pce::hud::IsInGame() && pouch::g_PouchData != nullptr ? pouch::g_PouchData->config.saveSlot + 1 : 0;
}

void WriteWays() {
    std::vector<std::string> lines;
    for (const auto& [number, ways] : GetWays()) {
        for (const Way& way : ways) {
            lines.push_back(std::to_string(number) + " " + way.first + " " + way.second);
        }
    }
    pce::features::WriteLines(WAYS_FILE, lines);
}

/** Keeps the ways Mario takes from room to room. The game doesn't. */
void KeepWays() {
    static int s_File = 0;
    static std::string s_Room;
    const int file = GetFile();
    const std::string room = file > 0 ? pce::travel::GetRoom() : "";
    if (file != s_File) {
        s_File = file;
        s_Room.clear();
    }
    if (room.empty() || room == s_Room) {
        return;
    }
    if (!s_Room.empty() && GetWays()[file].insert({s_Room, room}).second) {
        WriteWays();
    }
    // A new file: the ways of the one that was in its place go, when its rooms do (features/travel).
    if (s_Room.empty() && pouch::g_PouchData->startMode == pouch::START_NEW_GAME &&
        pouch::GetGswEventNo(pouch::g_PouchData->gswEvent, 0) <= pouch::GetGswEventNo("STG0_07", 0) && GetWays().erase(file) > 0) {
        WriteWays();
    }
    s_Room = room;
}

pce::features::EachFrame s_Frame([] {
    KeepWays();
    portGameWaitFrame();
});

// The table is the GameCube game's, where two rooms of the sewers had two pipes each. This game has one room there with all of them: it
// takes the place of the first, and the second isn't shown.
const char PIPE_ROOM[] = "tik_22", PIPE_ROOM_THERE[] = "tik_16", NO_ROOM[] = "tik_17";

/** Only the first six letters tell a room there ("gor_01"). */
bool IsRoom(const std::string& name, const char* map) {
    const bool isPipeRoom = strncmp(map, PIPE_ROOM_THERE, 6) == 0 || strncmp(map, NO_ROOM, 6) == 0;
    return strncmp(name.c_str(), isPipeRoom ? PIPE_ROOM : map, 6) == 0;
}

/** The pipes of that room in the order in which they open, and those that join two rooms elsewhere and open with a flag. */
const struct {
    const char *from, *to;
    int number;        // how many of the pipe room's are open by then, 0: by the flag
    const char* flag;
} PIPES[] = {
    {PIPE_ROOM_THERE, "gor_01", 0, "GSWF_TIK_22_SWITCH"}, {PIPE_ROOM_THERE, "nok_01", 1, nullptr}, {PIPE_ROOM_THERE, "mri_00", 2, nullptr},
    {PIPE_ROOM_THERE, "tou_01", 3, nullptr}, {PIPE_ROOM_THERE, "usu_01", 4, nullptr}, {PIPE_ROOM_THERE, "muj_01", 5, nullptr},
    {PIPE_ROOM_THERE, "pik_01", 6, nullptr}, {PIPE_ROOM_THERE, "bom_02", 7, nullptr}, {"usu_01", "jin_07", 0, "GSWF_JIN_07_BLOCK"},
};
bool IsPipeOpen(int i) {
    const auto& pipe = PIPES[i];
    if (pouch::g_Switch == nullptr || pce_IsOriginal(strcmp(pipe.from, PIPE_ROOM_THERE) == 0 ? PCE_ORIGINAL_PIPE_ROOM : PCE_ORIGINAL_SHORTCUTS)) {
        return false;
    }
    return pipe.flag != nullptr ? pouch::g_Switch->getGswf(pipe.flag) : pouch::g_Switch->getGsw("GSW_TIK_22_DOKAN_OPEN") >= pipe.number;
}

wld::fld::player::Player* GetWalker() { return pce::hud::IsInBattle() ? nullptr : pce::features::GetPlayer(); }

}  // namespace

extern "C" {

const char* portAreaMapNow(void) {
    static std::string s_Room;
    s_Room = GetFile() > 0 ? pce::travel::GetRoom() : "";
    return s_Room == PIPE_ROOM ? PIPE_ROOM_THERE : s_Room.c_str();
}

int portAreaRoomSeen(int i) {
    if (GetFile() == 0 || i < 0 || i >= portAreaRoomCount) {
        return 0;
    }
    const auto& rooms = pce::travel::GetRooms();
    // (the first room from that name on; the pipe room has another name here, with other rooms in between)
    const char* const map = strcmp(portAreaRooms[i].map, PIPE_ROOM_THERE) == 0 ? PIPE_ROOM : portAreaRooms[i].map;
    const auto room = rooms.lower_bound(map);
    return room != rooms.end() && IsRoom(room->first, portAreaRooms[i].map);
}

int portAreaExitTaken(int i) {
    const int file = GetFile();
    if (file == 0 || i < 0 || i >= portAreaExitCount) {
        return 0;
    }
    // By the rooms, not by the door, and both ways, as Paper Cut has it: who came in by a door knows where it leads.
    const char* const here = portAreaRooms[portAreaExits[i].room].map;
    const char* const there = portAreaExits[i].to;
    for (const Way& way : GetWays()[file]) {
        if ((IsRoom(way.first, here) && IsRoom(way.second, there)) || (IsRoom(way.first, there) && IsRoom(way.second, here))) {
            return 1;
        }
    }
    return 0;
}

int portAreaRoomShown(int i) {
    // Three rooms of the table are Paper Cut's own and not in this game.
    static const char* const OWN[] = {"tik_09", "tik_10", "tik_14"};
    // The GameCube game has the train's passage once more for one scene. This game plays it in the same room, so nobody could
    // ever see every room of the train.
    static const char* const NOT_HERE[] = {NO_ROOM, "rsh_08"};
    for (const char* room : NOT_HERE) {
        if (i >= 0 && i < portAreaRoomCount && strcmp(portAreaRooms[i].map, room) == 0) {
            return 0;
        }
    }
    for (const char* own : OWN) {
        if (i >= 0 && i < portAreaRoomCount && strcmp(portAreaRooms[i].map, own) == 0) {
            return portAreaRoomSeen(i);
        }
    }
    return 1;
}

const char* portAreaMapsFile(void) {
    static char s_Text[32];
    s_Text[0] = '\0';
    if (GetFile() > 0) {
        snprintf(s_Text, sizeof(s_Text), "File %d (Mario)", GetFile());
    }
    return s_Text;
}

const char* portAreaName(const char* area) {
    // By the language too: the texts change with it, and an empty one is asked for again.
    static std::map<std::string, std::string> s_Names;
    if (area == nullptr || strlen(area) < 3) {
        return nullptr;
    }
    std::string& name = s_Names[std::string(area, 3)];
    const std::string now = pce::shared::ToUtf8(pce::hud::GetGameText(("menu_monosiri_" + std::string(area, 3)).c_str()));
    if (now != name) {
        name = now;
    }
    return !name.empty() ? name.c_str() : nullptr;
}

int portCollectiblesForMap(const char* map, int* pieces, int* piecesTotal, int* sprites, int* spritesTotal) {
    pce::finds::Found found[2];
    pce::finds::Count(map != nullptr ? std::string(map).substr(0, 6) : "-", &found[0], &found[1]);
    *pieces = found[0].found;
    *piecesTotal = found[0].all;
    *sprites = found[1].found;
    *spritesTotal = found[1].all;
    return *piecesTotal + *spritesTotal > 0 ? 1 : 0;
}

// The ways that lead elsewhere in this game: past the room that it doesn't have.
const char* portRemakePipeLeads(const char* map, const char* hit) {
    if (strcmp(map, PIPE_ROOM_THERE) == 0 && strncmp(hit, "w_bero", 6) == 0) {
        return "tik_18";
    }
    return strcmp(map, "tik_18") == 0 && strncmp(hit, "e_bero", 6) == 0 ? PIPE_ROOM_THERE : nullptr;
}

/** The GameCube game's pipes between the sewers and the chapters: this game's own are PIPES. */
int portRemakePipeGone(const char* map, const char* hit) {
    if (strncmp(hit, "dokan", 5) != 0) {
        return 0;
    }
    for (const char* const room : {PIPE_ROOM_THERE, "nok_01", "mri_00", "pik_01", "muj_02"}) {
        if (strcmp(map, room) == 0) {
            return 1;
        }
    }
    return 0;
}

/** The i-th of the open ones, seen from either end. */
int portRemakePipeLink(int i, const char** map, const char** to) {
    const int count = static_cast<int>(sizeof(PIPES) / sizeof(PIPES[0]));
    for (int k = 0; k < count * 2; k++) {
        const auto& pipe = PIPES[k / 2];
        if (IsPipeOpen(k / 2) && i-- == 0) {
            *map = k % 2 == 0 ? pipe.from : pipe.to;
            *to = k % 2 == 0 ? pipe.to : pipe.from;
            return 1;
        }
    }
    return 0;
}

const char* portMapEditsRoomName(void) {
    static std::string s_Room;
    s_Room = GetWalker() != nullptr ? pce::travel::GetRoom() : "";
    return s_Room.c_str();
}

int portMapEditsMario(float out[3]) {
    wld::fld::player::Player* const mario = GetWalker();
    if (mario == nullptr) {
        return 0;
    }
    const math::Vec3 at = pce::modes::FromRoom(pce::travel::GetRoom(), mario->m_Position);
    out[0] = at.get_x();
    out[1] = at.get_y();
    out[2] = at.get_z();
    return 1;
}

int portMapEditsFloor(float p[3]) {
    if (GetWalker() == nullptr || g_CollisionScene == nullptr) {
        return 0;
    }
    // From a little above, as far down as Paper Cut looks: 40 and 3000 of its units.
    const std::string room = pce::travel::GetRoom();
    const math::Vec3 start = pce::modes::ToRoom(room, p[0], p[1] + 40.0f, p[2]);
    const math::Vec3 end = pce::modes::ToRoom(room, p[0], p[1] + 40.0f - 3000.0f, p[2]);
    CollisionResult result;
    if (!g_CollisionScene->checkFloor(CollisionSegment(start, end), &result)) {
        return 0;
    }
    p[1] = pce::modes::FromRoom(room, result.m_Hit.m_Pos).get_y();
    return 1;
}

int portMapEditsPutMario(const float p[3], float) {
    if (!pce::features::IsFieldFree() || GetWalker() == nullptr) {
        return 0;
    }
    // (the partner comes after him by himself)
    const math::Vec3 at = pce::modes::ToRoom(pce::travel::GetRoom(), p[0], p[1], p[2]);
    GetWalker()->setPos(at.get_x(), at.get_y(), at.get_z());
    return 1;
}

int portGameWaitSequence(void) { return !pce::hud::IsInGame() ? 0 : pce::hud::IsInBattle() ? 2 : 1; }
int portGameWaitPlayed(int sequence) { return sequence > 0; }

// The console's game runs at 60 Hz everywhere.
int portGame50Hz(void) { return 0; }

}  // extern "C"

// ---------------------------------------------------------------------------------------------------------------------
// What the file has collected (port/gameplus.h). Its pictures are this game's own: side_bars/side_bars.cpp.
// ---------------------------------------------------------------------------------------------------------------------

extern "C" {

int portCollectInField(void) { return pce::features::IsInGame() && !pce::hud::IsInBattle() && pouch::g_PouchData != nullptr ? 1 : 0; }

int portCollected(int scope, int kind, int* found, int* total) {
    *found = *total = 0;
    if (!pce::features::IsInGame() || pouch::g_PouchData == nullptr) {
        return 0;
    }
    if (kind == PORT_COLLECT_PIECES || kind == PORT_COLLECT_SPRITES) {
        const std::string map = pouch::g_PouchData->mapName.c_str();
        pce::finds::Found counts[2];
        pce::finds::Count(scope == PORT_COLLECT_ROOM ? map.substr(0, 6) : scope == PORT_COLLECT_AREA ? map.substr(0, 3) : "", &counts[0], &counts[1]);
        const pce::finds::Found& count = counts[kind == PORT_COLLECT_PIECES ? 0 : 1];
        *found = count.found;
        *total = count.all;
    } else if (scope == PORT_COLLECT_GAME) {
        const pce::modes::Count count = kind == PORT_COLLECT_BADGES    ? pce::modes::CountBadges()
                                        : kind == PORT_COLLECT_TATTLES ? pce::modes::CountTattles()
                                                                       : pce::modes::CountRecipes();
        *found = count.have;
        *total = kind == PORT_COLLECT_RECIPES && count.have == 0 ? 0 : count.all;  // (none before the first)
    }
    return *total > 0 ? 1 : 0;
}

int portCollectIcon(int) { return -1; }
int portCollectBanner(int) { return 0; }

}  // extern "C"
