// Things that mods put into rooms: maps/MAP.txt has one line for each,
//
//   item NAME ITEM X Y Z            an item to pick up, once in a file: "item gift ITEM_MUSHROOM 120 0 -40"
//   object NAME KIND X Y Z [TURN]   a block, a sign and so on, by the name of its kind; TURN in degrees
//
//   move NAME X Y Z                 an object, a character or an item of the room, to another place
//   remove NAME                     the same, taken away for as long as the room is loaded
//
// with the game's own names and the room's coordinates.
#include <stdio.h>
#include <string.h>

#include <list>
#include <sstream>

#include "../framework/mode.h"
#include "../shared/shared.h"
#include "mods.h"
#include "pouch/pouch.h"
#include "wld/fld/data.h"
#include "wld/fld/item/data.h"
#include "wld/fld/item/item.h"
#include "wld/fld/item/manager.h"
#include "wld/fld/manager.h"
#include "wld/fld/mobj/manager.h"
#include "wld/fld/mobj/mobj.h"
#include "wld/fld/npc/npc.h"

namespace pce {
namespace mods {
namespace {

struct Thing {
    bool isItem = false;
    std::string name, kind, flag;
    float x = 0.0f, y = 0.0f, z = 0.0f, turn = 0.0f;
};

/** "move" and "remove": changes one of the room's own. False: the line says something else. */
bool ChangeRoom(const std::string& line, bool* isDone) {
    std::stringstream words(line);
    std::string what, name;
    float x = 0.0f, y = 0.0f, z = 0.0f;
    words >> what >> name;
    if (name.empty() || (what != "remove" && (what != "move" || !(words >> x >> y >> z)))) {
        return false;
    }
    wld::fld::mobj::Mobj* object = wld::fld::mobj::GetHandle(name.c_str(), wld::fld::mobj::MobjHandle()).get();
    wld::fld::npc::Npc* npc = wld::fld::npc::GetHandle(name.c_str(), wld::fld::npc::NpcHandle()).get();
    wld::fld::item::Item* item = wld::fld::item::GetHandle(name.c_str(), wld::fld::item::ItemHandle()).get();
    wld::chr::Chr* found = object;
    found = found != nullptr ? found : npc;
    found = found != nullptr ? found : item;
    *isDone = found != nullptr;
    if (found == nullptr) {
        return true;
    }
    if (what == "move") {
        found->setPos(x, y, z);
        return true;
    }
    // By their own way of ending, as the scripts' Delete does it, so that nothing keeps a pointer to them.
    found->hide();
    if (object != nullptr) {
        object->m_StateId = wld::fld::mobj::MOBJ_STATE_ZOMBIE;
        object->m_StateManager->change(wld::fld::mobj::MOBJ_STATE_ZOMBIE);
    } else if (npc != nullptr) {
        npc->changeState(wld::fld::npc::NPC_STATE_ZOMBIE, true);
    } else {
        item->m_StateManager->change(wld::fld::item::ITEM_STATE_ZOMBIE);
    }
    return true;
}

bool Read(const std::string& line, const std::string& mod, const std::string& map, Thing* thing) {
    std::stringstream words(line);
    std::string what;
    if (!(words >> what >> thing->name >> thing->kind >> thing->x >> thing->y >> thing->z) || (what != "item" && what != "object")) {
        return false;
    }
    words >> thing->turn;
    thing->isItem = what == "item";
    // Saved with the player's file, like the flags of the game's own items.
    thing->flag = "GSWF_MOD_" + mod + "_" + map + "_" + thing->name;
    // The game finds things by their names, so a mod's must not be one of the room's.
    thing->name = "mod_" + mod + "_" + thing->name;
    return true;
}

void PutItem(const Thing& thing) {
    if (wld::fld::item::GetData(thing.kind.c_str()) == nullptr) {
        fprintf(stderr, "[mods] there is no item %s\n", thing.kind.c_str());
        return;
    }
    wld::fld::item::SetupParam param;
    param.name = thing.name.c_str();
    param.itemId = thing.kind.c_str();
    param.pos = math::Vec3(thing.x, thing.y, thing.z);
    param.getFlag = thing.flag.c_str();
    param.fromType = wld::fld::item::FROM_TYPE_STAY;
    wld::fld::item::ItemHandle handle = wld::fld::item::g_Manager->entry(&param);
    if (wld::fld::item::Item* item = handle.get()) {
        item->m_GetFlag = thing.flag;
    }
}

void PutObject(const Thing& thing) {
    // As the scripts' mobj::Entry does it. Unproven: a kind that the room doesn't have itself may lack its model, which
    // the game loads with the room.
    wld::fld::mobj::EntryParam param = {};
    param.name = thing.name.c_str();
    param.kind = thing.kind.c_str();
    param.pos[0] = thing.x;
    param.pos[1] = thing.y;
    param.pos[2] = thing.z;
    param.rot[1] = thing.turn;
    param.index = -1;
    param.isAobj = strstr(thing.kind.c_str(), "Aobj") != nullptr;
    // The game takes it for granted that both are there.
    const wld::fld::mobj::MobjData* data = param.isAobj ? wld::fld::data::FindAobjData(param.kind) : wld::fld::data::FindMobjData(param.kind);
    if (data == nullptr || wld::fld::data::FindModelMobj(data->model, param.isAobj) == nullptr) {
        fprintf(stderr, "[mods] there is no object %s%s\n", thing.kind.c_str(), data != nullptr ? " with a model here" : "");
        return;
    }
    wld::fld::mobj::Manager* manager = wld::fld::g_Manager->m_MobjManager;
    wld::fld::mobj::Mobj* object = new (manager->m_MobjAlloc.Alloc()) wld::fld::mobj::Mobj(manager);
    object->init(param);
    manager->m_ChrList.push_back(*object);
}

void Fill(const std::string& map) {
    // The things of the room before are gone with it. The texts stay in their places while this room is used.
    static std::list<Thing> s_Things;
    s_Things.clear();
    for (const Mod& mod : GetMods()) {
        if (!mod.isOn || mod.thingCount == 0) {
            continue;
        }
        for (const std::string& line : ReadModFile(mod.folder / "maps" / (map + ".txt"))) {
            bool isDone = false;
            if (ChangeRoom(line, &isDone)) {
                if (!isDone) {
                    fprintf(stderr, "[mods] %s, maps/%s.txt: the room has nothing for \"%s\"\n", mod.name.c_str(), map.c_str(), line.c_str());
                }
                continue;
            }
            Thing thing;
            if (!Read(line, mod.name, map, &thing)) {
                fprintf(stderr, "[mods] %s, maps/%s.txt: can't read \"%s\"\n", mod.name.c_str(), map.c_str(), line.c_str());
                continue;
            }
            s_Things.push_back(thing);
            (thing.isItem ? PutItem : PutObject)(s_Things.back());
        }
    }
    if (!s_Things.empty()) {
        fprintf(stderr, "[mods] %d things put into %s\n", static_cast<int>(s_Things.size()), map.c_str());
    }
}

}  // namespace

void UpdateRooms() {
    // A room is new when the game has loaded one since the last look, also when it is the same as before.
    static bool s_IsFilled = false;
    if (!shared::IsInGame() || !wld::fld::g_Manager->m_MapLoaded) {
        s_IsFilled = false;
        return;
    }
    if (!s_IsFilled && !features::IsModeOn() && !wld::fld::g_Manager->m_SceneMap) {
        s_IsFilled = true;
        Fill(pouch::g_PouchData->mapName);
    }
}

}  // namespace mods
}  // namespace pce
