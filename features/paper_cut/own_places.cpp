// Paper Cut's own blocks, shortcut pipes and jump stands (port/src/common/remake_maps_pc.c), at its places in this game's rooms.
// The remake's own ones are in the rooms already, so only those are here that it doesn't have.
#include "own_places.h"

#include <stdio.h>
#include <string.h>

#include <algorithm>
#include <iterator>
#include <string>

#include "encore/original_field.h"
#include "encore/original_rules.h"
#include "framework/kit.h"
#include "levels/placer.h"
#include "framework/mode.h"
#include "story_events/story_events.h"
#include "mode_kit/kit.h"
#include "port/map_edits.h"
#include "port/remake_maps.h"
#include "port/save_access.h"
#include "port/settings.h"
#include "port/toggles.h"
#include "tool_kit/tools.h"
#include "travel/travel.h"
#include "wld/chr/chr.h"
#include "wld/fld/data/item_data.h"
#include "wld/fld/item/item.h"
#include "wld/fld/item/manager.h"
#include "wld/fld/manager.h"
#include "world_map_things.h"

namespace pce {
namespace paper_cut {
namespace {

const int FIRST_NUMBER = 0x20000;  // of these among the things of world_map_things.cpp; the editors' begin at 0x10000
const int NO_FLAG = -1, NO_WORD = -1;
const char LAST_STAND_P[] = "ITEM_BADGE_PINCH_DE_MAMORU_P";  // this badge lies where the pipe of Hooktail Castle comes to stand
// The story from which on they are there, by the GameCube's count.
const int ANY_TIME = 0, STEEPLE_REACHED = 193, BOBBERY_JOINED = 239, PALACE_ENTERED = 382;

/** One of them: its place in the GameCube's lengths, and what it does. */
struct Own {
    int group;
    const char* map;
    int type;
    float x, y, z;
    int number;  // a Heart Block's price, a stand's power
    const char *to, *entrance;  // where it leads; of an enemy: his name
    int story, flag;
    int word, usesWord;  // the saved byte that has to be set, and the one it sets when it is used
};

constexpr Own MakeSave(const char* map, float x, float y, float z) {
    return {OWN_BLOCKS, map, PORT_MT_SAVE_BLOCK, x, y, z, 0, "", "", ANY_TIME, NO_FLAG, NO_WORD, NO_WORD};
}
constexpr Own MakeHeart(const char* map, float x, float y, float z, int price) {
    return {OWN_BLOCKS, map, PORT_MT_HEART_BLOCK, x, y, z, price, "", "", ANY_TIME, NO_FLAG, NO_WORD, NO_WORD};
}

const Own THINGS[] = {
    MakeHeart("win_06", 205, 60, -50, 8),
    MakeSave("gra_03", -30, 60, -100),
    MakeHeart("gra_03", -90, 60, -100, 10),  // (at Paper Cut's own place it hangs in a tree here)
    MakeHeart("jin_11", -5, 60, -40, 10),
    MakeHeart("dou_00", -45, 60, -15, 12),
    MakeHeart("rsh_07", 140, 60, -145, 15),  // each trip has its own copy of the car
    MakeSave("eki_01", -150, 60, 50),
    MakeHeart("eki_01", -80, 60, 50, 15),
    MakeSave("aji_18", -80, 60, 40),
    MakeHeart("aji_18", 80, 60, 40, 20),
    MakeSave("las_19", 130, -480, 20),
    MakeHeart("las_19", 200, -480, 20, 10),

    {OWN_PIPES, "gon_05", PORT_MT_PIPE, 215, 915, 150, 0, "gon_01", "w_bero_1", ANY_TIME, NO_FLAG, NO_WORD, NO_WORD},
    // Those there and back open from their far end. The one in gra_06 stands in front of the trees, which this game has there.
    {OWN_PIPES, "las_27", PORT_MT_PIPE, 500, 0, 100, 0, "las_00", "e_bero", ANY_TIME, NO_FLAG, NO_WORD, PORT_RM_GSW_PALACE_PIPE},
    {OWN_PIPES, "las_00", PORT_MT_PIPE, -60, 0, -130, 0, "las_27", "e_bero", PALACE_ENTERED, NO_FLAG, PORT_RM_GSW_PALACE_PIPE, NO_WORD},
    {OWN_PIPES, "gra_06", PORT_MT_PIPE, -190, 0, 380, 0, "usu_01", "e_bero", STEEPLE_REACHED, NO_FLAG, NO_WORD, PORT_RM_GSW_TWILIGHT_PIPE},
    {OWN_PIPES, "usu_01", PORT_MT_PIPE, 330, 0, 130, 0, "gra_06", "sw_bero", STEEPLE_REACHED, NO_FLAG, PORT_RM_GSW_TWILIGHT_PIPE, NO_WORD},
    {OWN_PIPES, "las_10", PORT_MT_PIPE, -150, 0, 250, 0, "las_00", "e_bero", ANY_TIME, NO_FLAG, NO_WORD, NO_WORD},

    {OWN_STANDS, "muj_05", PORT_MT_JUMP_STAND, 20, 0, -110, 130, "muj_01", "e_bero1", BOBBERY_JOINED, NO_FLAG, NO_WORD, PORT_RM_GSW_KEELHAUL_STANDS},
    {OWN_STANDS, "muj_01", PORT_MT_JUMP_STAND, 240, 0, -20, 130, "muj_05", "w_bero", BOBBERY_JOINED, NO_FLAG, PORT_RM_GSW_KEELHAUL_STANDS, NO_WORD},

    // By the names that the enemies of these two rooms have; they bring the battles these have.
    {OWN_FOES, "hei_06", PORT_MT_ENEMY, -250, 100, 0, 0, "パタクリ２", "", ANY_TIME, NO_FLAG, NO_WORD, NO_WORD},
    {OWN_FOES, "dou_02", PORT_MT_ENEMY, -225, 25, 25, 0, "バブル２", "", ANY_TIME, NO_FLAG, NO_WORD, NO_WORD},
};
const int FREE_FRAMES = 10;  // features/levels, which puts the enemies there, begins a room in the first frames Mario is free
const int COUNT = static_cast<int>(std::size(THINGS));

const int* s_Settings[OWN_PLACES_COUNT];
const bool s_IsAdded = [] {
    for (int i = 0; i < OWN_PLACES_COUNT; i++) {
        const OwnPlaces& group = OWN_PLACES[i];
        s_Settings[i] = portSettingsDeclare(group.key, 0, 0, 1);
        portSettingsAddToggle("Remake", group.label, group.note, PORT_SETTING_CHANGES_PLAY, group.key, group.words);
    }
    return true;
}();

bool IsLying(const char* item) {
    for (wld::chr::Chr& chr : wld::fld::g_Manager->m_ItemManager->m_ChrList) {
        const auto* const data = static_cast<wld::fld::item::Item&>(chr).m_Data;
        if (data != nullptr && chr.m_ExistState != wld::chr::EXIST_STATE_REMOVED && strcmp(data->id, item) == 0) {
            return true;
        }
    }
    return false;
}

bool IsWanted(const Own& own, const std::string& room) {
    if (*s_Settings[own.group] == 0 || portConsoleAccurate() != 0 || room.compare(0, strlen(own.map), own.map) != 0) {
        return false;
    }
    if (own.group == OWN_PIPES && strcmp(own.map, "gon_05") == 0 && (!pce_IsOriginal(PCE_ORIGINAL_SHORTCUTS) || IsLying(LAST_STAND_P))) {
        return false;  // the remake's two pipes in that hall go down already; and the badge comes first
    }
    return story_events::GetNow() >= own.story && (own.flag == NO_FLAG || portSaveFlag(own.flag) != 0) &&
           (own.word == NO_WORD || portSaveByte(own.word) != 0);
}

const char* Put(int index) {
    const Own& own = THINGS[index];
    const math::Vec3 at = modes::ToRoom(travel::GetRoom(), own.x, own.y, own.z);
    if (own.type == PORT_MT_ENEMY) {
        levels::Thing foe;
        foe.type = levels::THING_ENEMY;
        foe.name = own.to;
        foe.x = at.get_x();
        foe.y = at.get_y();
        foe.z = at.get_z();
        return levels::Place(foe, FIRST_NUMBER + index, true) ? nullptr : "the room has no such enemy";
    }
    PortMapThing thing;
    portMapThingInit(&thing, own.type);
    thing.pos[0] = own.x;
    thing.pos[1] = own.y;
    thing.pos[2] = own.z;
    thing.arg = own.number;
    snprintf(thing.to, sizeof(thing.to), "%s", own.to);
    snprintf(thing.entrance, sizeof(thing.entrance), "%s", own.entrance);
    return map_things::Put(FIRST_NUMBER + index, thing, at);
}

features::EachFrame s_Frame([] {
    enum State { NOT_THERE, THERE, FAILED };
    static State s_States[COUNT];
    static std::string s_Room, s_Left;  // the room now, and the one that Mario was in last
    static int s_FreeFrames = 0;
    const wld::fld::Manager* const field = wld::fld::g_Manager;
    if (!features::IsInGame() || field == nullptr || tools::IsLoadingMap() || !field->m_MapLoaded) {
        s_Room.clear();  // they went with their room
        return;
    }
    if (field->isBattle() || features::IsModeOn()) {
        return;
    }
    const std::string room = travel::GetRoom();
    if (room != s_Room) {
        // From the next frame on: in this one the map editor may still forget the things of the room before.
        for (int i = 0; i < COUNT; i++) {
            // No other way leads from the one room into the other, so Mario came by this one: its other end is there from now on.
            if (s_States[i] == THERE && THINGS[i].usesWord != NO_WORD && s_Left == THINGS[i].map && room == THINGS[i].to) {
                portSaveBytePut(THINGS[i].usesWord, 1);
            }
        }
        s_Room = s_Left = room;
        s_FreeFrames = 0;
        std::fill(std::begin(s_States), std::end(s_States), NOT_THERE);
        return;
    }
    s_FreeFrames += features::IsFieldFree() ? 1 : 0;
    for (int i = 0; i < COUNT; i++) {
        const bool isFoe = THINGS[i].type == PORT_MT_ENEMY;
        if (isFoe && s_FreeFrames < FREE_FRAMES) {
            continue;
        }
        const bool isWanted = IsWanted(THINGS[i], room);
        if (isWanted && s_States[i] == NOT_THERE) {
            const char* const why = Put(i);
            s_States[i] = why == nullptr ? THERE : FAILED;
            fprintf(stderr, "[own places] %s: %s %s\n", room.c_str(), portMapThingTypeName(THINGS[i].type), why == nullptr ? "put" : why);
        } else if (!isWanted && s_States[i] == THERE) {
            isFoe ? levels::TakeAway(FIRST_NUMBER + i) : map_things::TakeAway(FIRST_NUMBER + i);
            s_States[i] = NOT_THERE;
        }
    }
});

}  // namespace
}  // namespace paper_cut
}  // namespace pce

f32 pce_GetFlutterTime(f32 frames) {
    const f32 LONGER = 96.0f / 68.0f;  // as Paper Cut lengthens the GameCube game's
    const bool isOn = portConsoleAccurate() == 0 && *pce::paper_cut::s_Settings[pce::paper_cut::OWN_FLUTTER] != 0;
    return isOn ? frames * LONGER : frames;
}
