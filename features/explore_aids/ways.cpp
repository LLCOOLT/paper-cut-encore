#include "ways.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

#include <algorithm>
#include <sstream>

#include "floor.h"
#include "framework/kit.h"
#include "framework/package.h"
#include "hud/hud.h"
#include "msg/manager.h"
#include "port/explore_aids.h"
#include "port/place_names.h"
#include "port/tr.h"
#include "pouch/pouch.h"
#include "wld/chr/chr.h"
#include "wld/fld/cases/manager.h"
#include "wld/fld/cases/obj.h"
#include "wld/fld/data/ui_data.h"
#include "ui/hud/items.h"
#include "wld/fld/manager.h"
#include "wld/fld/maplink/manager.h"

namespace explore_aids {

namespace {

const char* const FILE_NAME = "explore_aids-ways.txt";

std::string s_Room;
std::vector<Exit> s_Exits;
std::vector<Way> s_Ways;                               // of the slot
std::vector<std::pair<std::string, std::string>> s_Used;  // room and exit, of the slot
Bounds s_Bounds;
math::Vec3 s_LastPlace;
s32 s_Slot = -1;

/** Every line begins with the save slot, then "way" with two rooms and the direction, or "exit" with a room and a name. */
void Load(s32 slot) {
    s_Slot = slot;
    s_Ways.clear();
    s_Used.clear();
    for (const std::string& line : pce::features::ReadLines(FILE_NAME)) {
        std::istringstream words(line);
        s32 of;
        std::string kind, first, second;
        if (!(words >> of >> kind >> first >> second) || of != slot) {
            continue;
        }
        if (kind == "way") {
            Way way = {first, second, 0, 0};
            // A way without a direction would have no place on the map.
            if (words >> way.dx >> way.dz && abs(way.dx) + abs(way.dz) == 1) {
                s_Ways.push_back(way);
            }
        } else {
            s_Used.emplace_back(first, second);
        }
    }
}

void Save() {
    std::vector<std::string> lines;
    for (const std::string& line : pce::features::ReadLines(FILE_NAME)) {
        if (atoi(line.c_str()) != s_Slot) {
            lines.push_back(line);
        }
    }
    const std::string slot = std::to_string(s_Slot) + " ";
    for (const Way& way : s_Ways) {
        lines.push_back(slot + "way " + way.from + " " + way.to + " " + std::to_string(way.dx) + " " + std::to_string(way.dz));
    }
    for (const auto& used : s_Used) {
        lines.push_back(slot + "exit " + used.first + " " + used.second);
    }
    pce::features::WriteLines(FILE_NAME, lines);
}

bool IsUsed(const std::string& room, const std::string& exit) {
    return std::find(s_Used.begin(), s_Used.end(), std::make_pair(room, exit)) != s_Used.end();
}

/** Where the exit is; false for the ones without a place. */
bool GetPlace(wld::fld::maplink::Manager* links, s32 index, wld::fld::maplink::LinkNode* link, math::Vec3* place) {
    using namespace wld::fld::maplink;
    const s32 type = link->getType();
    if (type == LINK_TYPE_SAVE || type == LINK_TYPE_EVENT) {
        return false;
    }
    // A door that is not there now has no place, and may not be asked for one.
    if (type == LINK_TYPE_DOOR && (link->locateOrNull() == nullptr ||
                                   wld::chr::GetManagerHandle(link->locateOrNull(), wld::chr::ChrHandle()).get() == nullptr)) {
        return false;
    }
    if (link->locateOrNull() == nullptr && link->enterLocateOrNull() == nullptr) {
        return false;
    }
    f32 x, y, z;
    if (!links->getPos(index, x, y, z, false) || (x == 0.0f && y == 0.0f && z == 0.0f) || !std::isfinite(x + y + z)) {
        return false;
    }
    *place = math::Vec3(x, y, z);
    return true;
}

void Widen(const math::Vec3& place) {
    s_Bounds.left = std::min(s_Bounds.left, place.get_x());
    s_Bounds.right = std::max(s_Bounds.right, place.get_x());
    s_Bounds.back = std::min(s_Bounds.back, place.get_z());
    s_Bounds.front = std::max(s_Bounds.front, place.get_z());
}

void ReadExits(const math::Vec3& mario) {
    s_Bounds = {mario.get_x(), mario.get_x(), mario.get_z(), mario.get_z()};
    s_Exits = FindExits(s_Room);
    for (const Exit& exit : s_Exits) {
        Widen(exit.place);
    }
}

/** The exit to `map` that is nearest to `place`. */
Exit* FindExit(const std::string& map, const math::Vec3& place) {
    Exit* best = nullptr;
    f32 bestDistance = 0.0f;
    for (Exit& exit : s_Exits) {
        const f32 distance = (exit.place - place).Length();
        if (exit.nextMap == map && (best == nullptr || distance < bestDistance)) {
            best = &exit;
            bestDistance = distance;
        }
    }
    return best;
}

/** Which way the exit lies from the middle of its room. */
void GetDirection(const Exit& exit, s32* dx, s32* dz) {
    const f32 x = exit.place.get_x() - (s_Bounds.left + s_Bounds.right) * 0.5f;
    const f32 z = exit.place.get_z() - (s_Bounds.back + s_Bounds.front) * 0.5f;
    // Rooms are wider than deep: a way to the back counts only when it is clearly there.
    const bool isSideways = fabsf(x) >= fabsf(z) * 0.7f;
    *dx = isSideways ? (x < 0.0f ? -1 : 1) : 0;
    *dz = isSideways ? 0 : (z < 0.0f ? -1 : 1);
}

void MarkUsed(const std::string& room, Exit* exit) {
    exit->isUsed = true;
    if (!IsUsed(room, exit->name)) {
        s_Used.emplace_back(room, exit->name);
    }
}

pce::features::EachFrame s_Frame([] {
    if (!portSignpostsOn()) {
        s_Room.clear();
        return;
    }
    if (!pce::hud::IsInGame()) {
        s_Room.clear();  // another file may be loaded next
        s_Slot = -1;
        return;
    }
    wld::fld::player::Player* mario = GetMario();
    const wld::fld::maplink::Manager* links = mario != nullptr ? wld::fld::g_Manager->m_MaplinkManager : nullptr;
    if (links == nullptr || !links->m_Ready || links->m_Step != wld::fld::maplink::Manager::STEP_FIELD) {
        return;
    }
    if (s_Slot != pouch::g_PouchData->config.saveSlot) {
        Load(pouch::g_PouchData->config.saveSlot);
        s_Room.clear();
    }
    const std::string& room = pouch::g_PouchData->mapName;
    if (room.empty()) {
        return;
    }
    if (room != s_Room) {
        const std::string before = s_Room;
        Exit* out = FindExit(room, s_LastPlace);
        const bool isWay = !before.empty() && out != nullptr;
        if (isWay) {
            Way way = {before, room, 0, 0};
            GetDirection(*out, &way.dx, &way.dz);
            MarkUsed(before, out);
            const bool isKnown = std::any_of(s_Ways.begin(), s_Ways.end(), [&](const Way& other) {
                return (other.from == before && other.to == room) || (other.from == room && other.to == before);
            });
            if (!isKnown) {
                s_Ways.push_back(way);
            }
        }
        s_Room = room;
        ReadExits(mario->m_Position);
        if (isWay) {
            if (Exit* in = FindExit(before, mario->m_Position)) {
                MarkUsed(room, in);
            }
            Save();
        }
    }
    s_LastPlace = mario->m_Position;
    Widen(s_LastPlace);
});

std::string GetArea(const std::string& map) { return map.substr(0, map.find('_')); }

}  // namespace

/** A room's scripts take the way out of a locked door, a pipe that isn't usable yet or a road that the story closes from the game's list. */
bool IsOpen(const char* name) {
    using namespace wld::fld::cases;
    bool isListed = false;
    for (u32 i = 0; g_Manager != nullptr && i < Manager::OBJ_NUM; i++) {
        const Obj* const way = g_Manager->m_Active[i];
        if (way != nullptr && way->isSame(name, nullptr)) {
            isListed = true;
            if ((way->m_Flags & Obj::FLAG_ENABLED) != 0) {
                return true;
            }
        }
    }
    return !isListed;
}

const std::string& GetRoom() { return s_Room; }
const std::vector<Exit>& GetExits() { return s_Exits; }
const std::vector<Way>& GetWays() { return s_Ways; }
const Bounds& GetBounds() { return s_Bounds; }

std::vector<Exit> FindExits(const std::string& room) {
    std::vector<Exit> exits;
    wld::fld::maplink::Manager* links = wld::fld::g_Manager->m_MaplinkManager;
    if (links == nullptr || !links->m_Ready) {
        return exits;
    }
    for (size_t i = 0; i < links->m_Count; i++) {
        wld::fld::maplink::LinkNode* link = links->m_Links[i];
        math::Vec3 place;
        if (link == nullptr || link->nextMapOrNull() == nullptr || link->nameOrNull() == nullptr || room == link->nextMapOrNull() ||
            strcmp(link->nextMapOrNull(), "none") == 0 || !GetPlace(links, static_cast<s32>(i), link, &place)) {
            continue;
        }
        exits.push_back({link->m_Name, link->m_NextMap, place, IsUsed(room, link->m_Name), link->getType(), IsOpen(link->m_Name.c_str())});
    }
    return exits;
}

std::u16string GetRoomName(const std::string& map) {
    // The game's own caption of the room, whose second line says the part of the place: "Hooktail Castle, Second Floor".
    for (const ui::hud::CaptionPlace& place : ui::hud::g_CaptionPlaces) {
        if (map != place.map || place.msgLabel == nullptr) {
            continue;
        }
        u16 text[256] = {};
        msg::g_Manager->copyLabelText(text, sizeof(text) - sizeof(u16), place.msgLabel, true, false, false);  // with its line feed
        std::u16string name;
        for (const u16* letter = text; *letter != 0; letter++) {
            name += *letter == u'\n' ? std::u16string(u", ") : std::u16string(1, static_cast<char16_t>(*letter));
        }
        name.erase(name.find_last_not_of(u' ') + 1);
        if (!name.empty()) {
            return name;
        }
    }
    const std::u16string name = GetRoomNameInList(map);
    const size_t number = map.find('_');
    // The few rooms without a caption: the area alone. Its number would say nothing to a player.
    const std::u16string end = number != std::string::npos ? u" " + std::u16string(map.begin() + number + 1, map.end()) : u"";
    const bool hasNumber = !end.empty() && name.size() > end.size() && name.compare(name.size() - end.size(), end.size(), end) == 0;
    return hasNumber ? name.substr(0, name.size() - end.size()) : name;
}

std::u16string GetRoomNameInList(const std::string& map) {
    // A place of its own inside an area goes by its own name: Shhwonk Fortress in Petal Meadows.
    const char* english = nullptr;
    const char* const own = portPlaceRoomPlace(map.c_str(), &english);
    const char* const here = portPlaceRoomPlace(s_Room.c_str(), nullptr);
    const bool isSamePlace = own == nullptr ? here == nullptr : here != nullptr && strcmp(own, here) == 0;
    if (own != nullptr && !isSamePlace) {
        const std::string label = std::string("menu_monosiri_") + own;
        const std::u16string name = pce::hud::GetGameText(label.c_str());
        return !name.empty() && name != pce::features::ToWide(label) ? name : pce::features::ToWide(portTr(english));
    }
    const std::string area = GetArea(map);
    // These two count as others, as for the game itself (GetCurrentAreaIndex). Some areas have no place in its list at all.
    const s32 index = wld::fld::data::GetAreaIndex(area == "jon" ? "tik" : area == "hom" ? "eki" : area);
    const wld::fld::data::UIMapData* place = index < wld::fld::data::AREA_NUM ? wld::fld::data::GetUIMapPlace(index) : nullptr;
    std::u16string name = place != nullptr && place->texts[0] != nullptr ? pce::hud::GetGameText(place->texts[0]) : u"";
    if (!name.empty() && isSamePlace && area == GetArea(s_Room) && map.size() > area.size() + 1) {
        const std::string number = map.substr(area.size() + 1);
        name += u" " + std::u16string(number.begin(), number.end());
    }
    return name;
}

}  // namespace explore_aids
