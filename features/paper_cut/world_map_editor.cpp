// What Paper Cut's map and level editors ask of the room and of the game (port/map_edits.h), and the things of its sets put
// into the room. The sets themselves are Paper Cut's own (map_edits_store_pc.c); features/levels puts the things of this
// game's own levels into a room and does it here as well.
#include <math.h>
#include <stdio.h>
#include <string.h>

#include <algorithm>
#include <map>
#include <string>
#include <vector>

#include "collision/mesh/mesh_data.h"
#include "collision/manager.h"
#include "collision/object/obj_root.h"
#include "framework/kit.h"
#include "framework/mode.h"
#include "global/c_collision_scene.h"
#include "global/collision_result.h"
#include "gfx/lct/locator.h"
#include "gfx/models/default_obj.h"
#include "hud/hud.h"
#include "levels/placer.h"
#include "mode_kit/kit.h"
#include "nn/g3d/g3d_ModelObj.h"
#include "pce/testing.h"
#include "port/levels.h"
#include "port/map_edits.h"
#include "port/map_edits_store.h"
#include "port/save_access.h"
#include "pouch/pouch.h"
#include "shared/shared.h"
#include "snd/snd.h"
#include "story_events/story_events.h"
#include "story_extras/people.h"
#include "tool_kit/tools.h"
#include "pouch/switch.h"
#include "sw/sw.h"
#include "travel/travel.h"
#include "ui/hud/monosiri.h"
#include "wld/btl/battle.h"
#include "wld/chr/hit_part.h"
#include "wld/fld/gmap/gmap.h"
#include "wld/fld/gmap/manager.h"
#include "wld/fld/item/data.h"
#include "wld/fld/item/item.h"
#include "wld/fld/item/manager.h"
#include "wld/fld/manager.h"
#include "wld/fld/maplink/manager.h"
#include "wld/fld/mobj/manager.h"
#include "wld/fld/mobj/mobj.h"
#include "wld/fld/npc/manager.h"
#include "wld/fld/npc/npc.h"
#include "wld/fld/player/manager.h"
#include "wld/fld/player/player.h"
#include "world_map_things.h"
#include "world_numbers.h"

namespace {

namespace fld = wld::fld;
using pce::paper_cut::FindItem;
namespace map_things = pce::paper_cut::map_things;

const float UNITS = 10.0f;            // Paper Cut's lengths are the GameCube's, ten to one of this game's
const float ZONE_RADIUS = 40.0f;      // a loading zone's, where it names none
const int FIRST_NUMBER = 0x10000;     // of our things among those features/levels has placed
const int FRAMES_BETWEEN = 3;         // from taking things away to placing them again: the game lets go of a name only then
const int FRAMES_BEFORE_PLACING = 5;  // features/levels begins the map in the first frame Mario is free
const char STOP_NAME[] = "paper_cut_map_editor";
const char OWN_PREFIX[] = "pce_";     // of the names of things put there by the port

// --- the room --------------------------------------------------------------------------------------------------------

/** The field with its room there and no battle. */
fld::Manager* GetField() {
    fld::Manager* const field = fld::g_Manager;
    return pce::features::IsInGame() && field != nullptr && field->m_MapLoaded && !field->isBattle() ? field : nullptr;
}

fld::gmap::Gmap* GetRoomModel() {
    fld::Manager* const field = GetField();
    return field != nullptr && field->m_GmapManager != nullptr ? field->m_GmapManager->getGmap() : nullptr;
}

/** The names of the parts of the room's model, or null while it loads. */
const nn::g3d::ResDic* GetModelNames(fld::gmap::Gmap* room) {
    auto* const model = room != nullptr ? room->m_ModelLoads.m_Model.get() : nullptr;
    gfx::models::DefaultObj* const object = model != nullptr ? model->getObj() : nullptr;
    if (object == nullptr || object->m_Locators == nullptr || object->m_Locators->m_Skeleton == nullptr) {
        return nullptr;
    }
    return object->m_Locators->m_Skeleton->GetResource()->GetBoneDic();
}

/** The room's collision, or null. */
const CCollisionScene* GetRoomCollision() {
    fld::gmap::Gmap* const room = GetRoomModel();
    if (room == nullptr || room->m_HitShape == nullptr) {
        return nullptr;
    }
    collision::hit::ShapeObj* const part = wld::chr::FindPart(room->m_HitShape, "mesh");
    if (part == nullptr) {
        return nullptr;
    }
    // (the room itself keeps it, so it stays when the lock goes)
    const std::shared_ptr<void> data = part->GetShape<collision::object::ObjRoot::MeshDesc>().data.lock();
    return data != nullptr ? static_cast<const collision::mesh::MeshData*>(data.get())->m_Scene.get() : nullptr;
}

const char* GetPartName(const CCollisionScene& scene, u32 index) {
    const CCollisionScene::PartList& parts = scene.m_Parts;
    return parts.m_NamePool != nullptr && parts.m_NameOffsets != nullptr && index < parts.m_Count
               ? parts.m_NamePool + parts.m_NameOffsets[index]
               : "";
}

const char* GetCollisionName(int number) {
    const CCollisionScene* const scene = GetRoomCollision();
    if (scene == nullptr || number < 0) {
        return nullptr;
    }
    const u32 parts = scene->m_Parts.m_Count;
    if (static_cast<u32>(number) < parts) {
        return GetPartName(*scene, number);
    }
    return number - parts < scene->GetMeshCount() ? scene->GetMesh(number - parts)->m_Name : nullptr;
}

wld::chr::Chr* FindActor(const char* name) {
    if (name == nullptr || name[0] == '\0' || GetField() == nullptr) {
        return nullptr;
    }
    if (fld::mobj::Mobj* const object = fld::mobj::GetHandle(name, fld::mobj::MobjHandle()).get()) {
        return object;
    }
    return fld::npc::GetHandle(name, fld::npc::NpcHandle()).get();
}

/** A place of Paper Cut's in this room, and the other way round. */
math::Vec3 GetRoomPlace(const float at[3]) { return pce::modes::ToRoom(pce::travel::GetRoom(), at[0], at[1], at[2]); }
void PutPaperCutPlace(const math::Vec3& at, float out[3]) {
    const math::Vec3 place = pce::modes::FromRoom(pce::travel::GetRoom(), at);
    out[0] = place.get_x();
    out[1] = place.get_y();
    out[2] = place.get_z();
}

/** Cast into the room by a ray of Paper Cut's units; `dir` may have any length. */
bool Cast(const float origin[3], const float dir[3], float dist, CollisionResult* result) {
    const float length = sqrtf(dir[0] * dir[0] + dir[1] * dir[1] + dir[2] * dir[2]);
    if (GetField() == nullptr || g_CollisionScene == nullptr || !(length > 0.0f)) {
        return false;
    }
    float end[3];
    for (int i = 0; i < 3; i++) {
        end[i] = origin[i] + dir[i] / length * dist;
    }
    const math::Vec3 from = GetRoomPlace(origin), to = GetRoomPlace(end);
    if (g_CollisionScene->checkSegment(result, CollisionSegment(from, to), nullptr, 0)) {
        return true;
    }
    // Over a way as long as the editor's the game's test goes past floors that a shorter one finds: once more, piece by piece.
    const int PIECES = 20;
    for (int i = 0; i < PIECES; i++) {
        const auto at = [&](int piece) { return from + (to - from) * (static_cast<float>(piece) / PIECES); };
        if (g_CollisionScene->checkSegment(result, CollisionSegment(at(i), at(i + 1)), nullptr, 0)) {
            static int s_Told = 0;
            if (pce::testing::IsOn() && s_Told++ < 20) {
                fprintf(stderr, "[map editor] only piece %d of the ray found the floor\n", i);
            }
            return true;
        }
    }
    return false;
}

int PutText(const std::u16string& text, char* out, int size) {
    std::string name = pce::shared::ToUtf8(text);
    while (static_cast<int>(name.size()) >= size) {
        // cut between two letters, never inside one
        do {
            name.pop_back();
        } while (!name.empty() && (name.back() & 0xc0) == 0x80);
    }
    memcpy(out, name.c_str(), name.size() + 1);
    return static_cast<int>(name.size());
}

/** The enemies of the room's own that can be placed, each with its battle. Asked for by many a frame of the editor. */
const std::vector<std::string>& GetEnemies() {
    static std::vector<std::string> s_Enemies;
    static std::string s_Room;
    const std::string room = GetField() != nullptr ? pce::travel::GetRoom() : "";
    if (room != s_Room) {
        s_Room = room;
        s_Enemies = room.empty() ? std::vector<std::string>() : pce::levels::ListEnemies();
    }
    return s_Enemies;
}

/** Who fights with each enemy, by the room and his name: he may be beaten and gone when the editor asks. */
std::map<std::string, std::string> s_Fights;
std::string GetFight(const std::string& name) {
    const std::string key = pce::travel::GetRoom() + "/" + name;
    const auto known = s_Fights.find(key);
    std::string text = known != s_Fights.end() ? known->second : "";
    const fld::npc::Npc* const enemy = text.empty() ? fld::npc::GetHandle(name.c_str(), fld::npc::NpcHandle()).get() : nullptr;
    const wld::btl::BattleSetGroup* const group = enemy != nullptr ? enemy->m_BattleSetData.m_Group : nullptr;
    for (s32 k = 0; group != nullptr && k < group->m_UnitNum; k++) {
        const std::string unit = pce::modes::GetUnitName(group->m_Units[k].m_Kind);
        if (!unit.empty()) {
            text += (text.empty() ? "" : ", ") + unit;
        }
    }
    if (!text.empty()) {
        s_Fights[key] = text;
    }
    return text;
}

// --- the things ------------------------------------------------------------------------------------------------------

/** The flag of the area (the GameCube game's LSWF) that a thing with a number names: it goes when Mario leaves the area. */
std::string GetAreaFlag(const PortMapThing& thing) { return "LSWF_PCE_THING_" + std::to_string(thing.flagId); }

struct Put {
    PortMapThing thing;
    int serial;           // of a level's thing, else 0
    int number;           // in features/levels, 0 for a change of the room
    bool wasThere;        // it was seen in the room
    math::Vec3 before;    // where a moved thing stood
    std::string map, entrance;  // where an exit led
};
std::vector<Put> s_Things;
std::string s_Room;       // the things are in it; "" for none yet
int s_Frames = 0;         // since Mario was first free in a new room
bool s_IsAsked = false;   // to take them away and place them again
int s_Again = 0;          // frames until they are placed again
bool s_IsRestLeft = false;  // the room is new, and what has to wait for Mario isn't placed yet
bool s_IsChangeLeft = false;  // it is new, and its own things aren't changed yet
bool s_IsLeaving = false; // a loading zone was entered
std::vector<PortMapEntry> s_Asked;  // what a mod's script wants in its room, until the room is ready for it
const size_t ASKED_MAX = 256;       // and of those that were put, for a script that never stops
size_t s_AskedCount = 0;            // in this room

bool IsUnlocked(const PortMapThing& thing) {
    // Missing: the changes the GameCube's rooms get from the remake, which are made for a setting; here they are the rooms.
    if (thing.setting >= 0) {
        return false;
    }
    const int story = story_events::GetNow();
    if ((thing.story > 0 && story < thing.story) || (thing.storyBelow > 0 && story >= thing.storyBelow)) {
        return false;
    }
    if ((thing.gswf >= 0 && portSaveFlag(thing.gswf) == 0) || (thing.gswfOff >= 0 && portSaveFlag(thing.gswfOff) != 0)) {
        return false;
    }
    if (thing.gsw >= 0 && (thing.gsw == 0 ? story : portSaveByte(thing.gsw)) < thing.gswMin) {
        return false;
    }
    if (thing.type != PORT_MT_ITEM) {
        return true;
    }
    return thing.flagKind == PORT_MT_FLAG_GSWF   ? portSaveFlag(thing.flagId) == 0
           : thing.flagKind == PORT_MT_FLAG_LSWF ? !pouch::g_Switch->getLswf(sw::LOCAL_GROUP, GetAreaFlag(thing).c_str())
                                                 : true;
}

math::Vec3 GetPlace(const PortMapThing& thing) { return GetRoomPlace(thing.pos); }

fld::maplink::LinkNode* FindExit(const char* name) {
    fld::Manager* const field = GetField();
    return field != nullptr && field->m_MaplinkManager != nullptr ? field->m_MaplinkManager->find(name) : nullptr;
}

/** What the room can have from its first frame on. The rest waits for the room's own scripts and for features/levels. */
bool IsEarly(int type) {
    return map_things::IsOurs(type) || type == PORT_MT_ZONE || type == PORT_MT_EXIT || type == PORT_MT_HIDE_MODEL ||
           type == PORT_MT_SHOW_MODEL || type == PORT_MT_HIDE_COLLISION || type == PORT_MT_SHOW_COLLISION;
}

int TakeNumber() {
    static int s_Count = 0;
    return FIRST_NUMBER + ++s_Count;
}

/** One of the things features/levels can put into a room. False: this room or the game has no such thing. */
bool PutThing(Put* put) {
    const PortMapThing& from = put->thing;
    pce::levels::Thing thing;
    const math::Vec3 at = GetPlace(from);
    thing.x = at.get_x();
    thing.y = at.get_y();
    thing.z = at.get_z();
    thing.angle = from.ry;
    if (from.type == PORT_MT_COIN) {
        thing.type = pce::levels::THING_COIN;
    } else if (from.type == PORT_MT_ITEM) {
        const char* const item = FindItem(from.arg);
        if (item == nullptr) {
            return false;
        }
        thing.type = pce::levels::THING_ITEM;
        thing.name = item;
    } else {
        // By its name first, which stays when the list changes.
        const std::vector<std::string>& enemies = GetEnemies();
        thing.type = pce::levels::THING_ENEMY;
        if (std::find(enemies.begin(), enemies.end(), from.target) != enemies.end()) {
            thing.name = from.target;
        } else if (from.arg >= 0 && from.arg < static_cast<int>(enemies.size())) {
            thing.name = enemies[from.arg];
        } else {
            return false;
        }
    }
    put->number = TakeNumber();
    return pce::levels::Place(thing, put->number, put->serial == 0);
}

/** False: the room has nothing of that name. */
bool ChangeRoom(Put* put) {
    const PortMapThing& thing = put->thing;
    fld::gmap::Gmap* const room = GetRoomModel();
    switch (thing.type) {
    case PORT_MT_HIDE_MODEL:
    case PORT_MT_SHOW_MODEL: {
        const nn::g3d::ResDic* const names = GetModelNames(room);
        if (names == nullptr || names->FindIndex(thing.target) < 0) {
            return false;
        }
        thing.type == PORT_MT_HIDE_MODEL ? room->hideNode(thing.target, true) : room->showNode(thing.target, true);
        return true;
    }
    case PORT_MT_HIDE_COLLISION:
    case PORT_MT_SHOW_COLLISION: {
        const CCollisionScene* const scene = GetRoomCollision();
        if (scene == nullptr || (scene->m_Parts.Find(thing.target) < 0 && scene->FindMesh(thing.target) < 0)) {
            return false;
        }
        room->setDisableMeshCollision(thing.target, thing.type == PORT_MT_HIDE_COLLISION, true);
        return true;
    }
    case PORT_MT_MOVE: {
        wld::chr::Chr* const actor = FindActor(thing.target);
        if (actor == nullptr) {
            return false;
        }
        put->before = actor->m_Position;
        const math::Vec3 at = GetPlace(thing);
        actor->setPos(at.get_x(), at.get_y(), at.get_z());
        return true;
    }
    // Taken away by their own way of ending, as features/mods does it; gone until the room is loaded again.
    case PORT_MT_REMOVE_MOBJ:
        if (fld::mobj::Mobj* const object = fld::mobj::GetHandle(thing.target, fld::mobj::MobjHandle()).get()) {
            object->hide();
            object->m_StateId = fld::mobj::MOBJ_STATE_ZOMBIE;
            object->m_StateManager->change(fld::mobj::MOBJ_STATE_ZOMBIE);
        }
        return true;
    case PORT_MT_REMOVE_NPC:
        if (fld::npc::Npc* const npc = fld::npc::GetHandle(thing.target, fld::npc::NpcHandle()).get()) {
            npc->hide();
            npc->changeState(fld::npc::NPC_STATE_ZOMBIE, true);
        }
        return true;
    case PORT_MT_REMOVE_ITEM:
        if (fld::item::Item* const item = fld::item::GetHandle(thing.target, fld::item::ItemHandle()).get()) {
            item->hide();
            item->m_StateManager->change(fld::item::ITEM_STATE_ZOMBIE);
        }
        return true;
    case PORT_MT_EXIT: {
        fld::maplink::LinkNode* const link = FindExit(thing.target);
        if (link == nullptr || !pce::tools::HasMap(thing.to)) {
            return false;
        }
        put->map = link->m_NextMap;
        put->entrance = link->m_NextName;
        link->m_NextMap = thing.to;
        link->m_NextName = thing.entrance;
        return true;
    }
    case PORT_MT_MUSIC:
        if (portMapEditsMusicFind(thing.target) >= 0) {
            snd::bgm::Play(thing.target, 0.0f, 0.0f, 1.0f, 0);
        }
        return true;
    case PORT_MT_LIGHT:
        map_things::SetLight(thing.arg);
        return true;
    default:
        return false;
    }
}

/** What changes the room's own things. It is done while the picture is still black, as soon as they are there. */
bool IsChange(int type) {
    return type == PORT_MT_MOVE || type == PORT_MT_REMOVE_MOBJ || type == PORT_MT_REMOVE_NPC || type == PORT_MT_REMOVE_ITEM;
}

bool IsTargetThere(const PortMapThing& thing) {
    return thing.type == PORT_MT_REMOVE_ITEM ? fld::item::GetHandle(thing.target, fld::item::ItemHandle()).get() != nullptr
                                             : FindActor(thing.target) != nullptr;
}
bool IsPut(const PortMapThing& thing) {
    return std::any_of(s_Things.begin(), s_Things.end(), [&](const Put& put) {
        return put.thing.type == thing.type && strcmp(put.thing.target, thing.target) == 0;
    });
}

enum Which { WHICH_ALL, WHICH_EARLY, WHICH_CHANGES, WHICH_LATE };
Which GetWhen(int type) { return IsEarly(type) ? WHICH_EARLY : IsChange(type) ? WHICH_CHANGES : WHICH_LATE; }

void PutNow(const PortMapEntry* entry) {
    const PortMapThing& thing = entry->t;
    if (!IsUnlocked(thing) || portMapStoreGone(entry->serial)) {
        return;
    }
    Put put = {};
    put.thing = thing;
    put.serial = entry->serial;
    switch (thing.type) {
    case PORT_MT_START:
    case PORT_MT_GOAL:
    case PORT_MT_ZONE:
        break;  // only places
    case PORT_MT_COIN:
    case PORT_MT_ITEM:
    case PORT_MT_ENEMY:
        if (!PutThing(&put)) {
            portMapStoreFail(entry->source, thing.type == PORT_MT_ENEMY ? "enemy: no such enemy in this room" : "item: no such item");
            return;
        }
        break;
    default:
        if (map_things::IsOurs(thing.type)) {
            put.number = TakeNumber();
            if (const char* const why = map_things::Put(put.number, thing, GetPlace(thing))) {
                portMapStoreFail(entry->source, why);
                return;
            }
        } else if (!ChangeRoom(&put)) {
            portMapStoreFail(entry->source, "the room has nothing of that name");
            return;
        }
        break;
    }
    fprintf(stderr, "[map editor] %s: %s put\n", s_Room.c_str(), portMapThingTypeName(thing.type));
    s_Things.push_back(put);
}

int PutEntry(const PortMapEntry* entry, void* user) {
    const Which which = *static_cast<const Which*>(user);
    const PortMapThing& thing = entry->t;
    // A change whose target the room hasn't made yet waits for the others that wait.
    const bool isLateChange = which == WHICH_LATE && IsChange(thing.type) && !IsPut(thing);
    if (which == WHICH_CHANGES && IsChange(thing.type) && !IsTargetThere(thing)) {
        return 0;
    }
    if (!thing.hidden && (which == WHICH_ALL || which == GetWhen(thing.type) || isLateChange)) {
        PutNow(entry);
    }
    return 0;
}
void PutEntries(Which which) { portMapStoreEach(nullptr, s_Room.c_str(), PutEntry, &which); }

/** The room's scripts may have put a moved thing back, or made one that was to be gone, before Mario could walk. */
void RepeatChanges() {
    for (const Put& put : s_Things) {
        if (IsChange(put.thing.type)) {
            Put again = put;
            ChangeRoom(&again);  // (what stood where at first stays noted in the first one)
        }
    }
}

/** The hidden things with this id, which a switch shows now. */
int ShowEntry(const PortMapEntry* entry, void* id) {
    if (entry->t.hidden && *static_cast<const std::string*>(id) == entry->t.id) {
        PutNow(entry);
    }
    return 0;
}

void TakeAway(const Put& put) {
    const PortMapThing& thing = put.thing;
    fld::gmap::Gmap* const room = GetRoomModel();
    if (put.number != 0) {
        map_things::IsOurs(thing.type) ? map_things::TakeAway(put.number) : pce::levels::TakeAway(put.number);
        return;
    }
    if (room == nullptr) {
        return;  // the room is gone, and its changes with it
    }
    switch (thing.type) {
    case PORT_MT_HIDE_MODEL:
        room->showNode(thing.target, true);
        break;
    case PORT_MT_SHOW_MODEL:
        room->hideNode(thing.target, true);
        break;
    case PORT_MT_HIDE_COLLISION:
    case PORT_MT_SHOW_COLLISION:
        room->setDisableMeshCollision(thing.target, thing.type == PORT_MT_SHOW_COLLISION, true);
        break;
    case PORT_MT_LIGHT:
        map_things::SetLight(PORT_MT_LIGHT_OWN);
        break;
    case PORT_MT_MOVE:
        if (wld::chr::Chr* const actor = FindActor(thing.target)) {
            actor->setPos(put.before.get_x(), put.before.get_y(), put.before.get_z());
        }
        break;
    case PORT_MT_EXIT:
        if (fld::maplink::LinkNode* const link = FindExit(thing.target)) {
            link->m_NextMap = put.map;
            link->m_NextName = put.entrance;
        }
        break;
    default:
        break;
    }
}

/** What was taken or beaten since the last frame. */
void CountGone() {
    for (size_t i = 0; i < s_Things.size();) {
        Put& put = s_Things[i];
        const bool isThere = put.number != 0 && pce::levels::IsThere(put.number);
        if (put.number == 0 || map_things::IsOurs(put.thing.type) || isThere || !put.wasThere) {
            put.wasThere = isThere;
            i++;
            continue;
        }
        portMapStoreTaken(put.thing.type, put.serial);
        if (put.thing.type == PORT_MT_ITEM && put.thing.flagKind == PORT_MT_FLAG_GSWF) {
            portSaveFlagPut(put.thing.flagId, 1);
        } else if (put.thing.type == PORT_MT_ITEM && put.thing.flagKind == PORT_MT_FLAG_LSWF) {
            pouch::g_Switch->setLswf(sw::LOCAL_GROUP, GetAreaFlag(put.thing).c_str(), true);
        }
        s_Things.erase(s_Things.begin() + i);
    }
}

/** A loading zone takes Mario to its room. */
void EnterZones() {
    fld::player::Player* const mario = pce::features::GetPlayer();
    if (s_IsLeaving || mario == nullptr || !pce::features::IsFieldFree()) {
        return;
    }
    for (const Put& put : s_Things) {
        if (put.thing.type != PORT_MT_ZONE) {
            continue;
        }
        const math::Vec3 way = mario->m_Position - GetPlace(put.thing);
        const float radius = (put.thing.radius > 0.0f ? put.thing.radius : ZONE_RADIUS) / UNITS;
        if (way.get_x() * way.get_x() + way.get_z() * way.get_z() > radius * radius || way.get_y() <= -30.0f / UNITS ||
            way.get_y() >= 80.0f / UNITS) {
            continue;
        }
        if (pce::tools::HasMap(put.thing.to) && pce::people::GoTo(put.thing.to, put.thing.entrance)) {
            s_IsLeaving = true;
            if (put.thing.usesGsw >= 0) {
                portSaveBytePut(put.thing.usesGsw, put.thing.usesValue);
            }
            if (put.thing.usesGswf >= 0) {
                portSaveFlagPut(put.thing.usesGswf, 1);
            }
        }
        return;
    }
}

// --- Mario held still ------------------------------------------------------------------------------------------------

bool s_IsHoldWanted = false, s_IsHeld = false;

void UpdateHold() {
    fld::player::Player* const mario = GetField() != nullptr ? pce::features::GetPlayer() : nullptr;
    if (mario == nullptr) {
        s_IsHeld = false;  // the stop went with him
        return;
    }
    // A level's editing first puts the player's game aside, which needs Mario free (fights_levels.cpp). Stopped before, he would play
    // the tests in his own file.
    const bool isAside = portLevelHeld() == 0 || portLevelHoldKept() != 0;
    if (s_IsHoldWanted && !s_IsHeld && isAside && pce::features::IsFieldFree()) {
        s_IsHeld = mario->m_StopWait->requestStop(mario, STOP_NAME, as::ContextHandle(), false, true, 800, false, true, false, true);
    } else if (!s_IsHoldWanted && s_IsHeld) {
        mario->m_StopWait->restart(mario, STOP_NAME, true);
        s_IsHeld = false;
    }
}

pce::features::EachFrame s_Frame([] {
    UpdateHold();
    if (GetField() == nullptr || pce::tools::IsLoadingMap() || pce::features::IsModeOn()) {
        if (!pce::features::IsInGame() || pce::tools::IsLoadingMap() || !fld::g_Manager->m_MapLoaded) {
            // The things went with their room.
            s_Things.clear();
            map_things::Forget();
            s_Room.clear();
            s_Frames = s_Again = 0;
            s_IsLeaving = s_IsRestLeft = false;
        }
        return;
    }
    const bool isQuiet = s_IsHeld || pce::features::IsFieldFree();
    const std::string room = pce::travel::GetRoom();
    if (room != s_Room) {
        // They stand there as Mario comes in.
        s_Things.clear();
        map_things::Forget();
        s_Room = room;
        s_Frames = 0;
        s_IsRestLeft = true;
        s_AskedCount = 0;
        portMapStoreRoomSetClear();
        portMapStoreFail(nullptr, nullptr);
        PutEntries(WHICH_EARLY);
        s_IsChangeLeft = true;
    }
    if (s_IsChangeLeft && fld::g_Manager->m_MaplinkManager != nullptr &&
        fld::g_Manager->m_MaplinkManager->m_Step >= fld::maplink::Manager::STEP_ENTER) {
        s_IsChangeLeft = false;
        PutEntries(WHICH_CHANGES);
    }
    if (s_IsRestLeft && isQuiet && ++s_Frames >= FRAMES_BEFORE_PLACING) {
        s_IsRestLeft = false;
        RepeatChanges();
        PutEntries(WHICH_LATE);
    }
    if (s_IsAsked && isQuiet && !s_IsRestLeft) {
        s_IsAsked = false;
        s_Again = FRAMES_BETWEEN;
        // The last change first, so that each finds what it changed.
        for (size_t i = s_Things.size(); i > 0; i--) {
            TakeAway(s_Things[i - 1]);
        }
        s_Things.clear();
        return;
    }
    if (s_Again > 0) {
        if (--s_Again == 0) {
            portMapStoreFail(nullptr, nullptr);
            PutEntries(WHICH_ALL);
        }
        return;
    }
    if (!s_Asked.empty() && !s_IsRestLeft) {
        std::vector<PortMapEntry> asked;
        asked.swap(s_Asked);
        for (const PortMapEntry& entry : asked) {
            if (s_Room == entry.room) {
                PutNow(&entry);
            }
        }
    }
    for (std::string& id : map_things::Update()) {
        portMapStoreEach(nullptr, s_Room.c_str(), ShowEntry, &id);
    }
    CountGone();
    static std::string s_Noted;
    if (s_Noted != s_Room && pce::features::IsFieldFree()) {
        s_Noted = s_Room;
        for (const wld::chr::Chr& npc : fld::npc::g_Manager->m_ChrList) {
            GetFight(npc.m_Name);
        }
    }
    EnterZones();
});

bool s_IsEditorAsked = false;

}  // namespace

extern "C" {

void portMapEditsRespawn(void) { s_IsAsked = true; }

// Put when the room is ready: a script asks as soon as it hears of the room, before Mario is free in it.
int portMapEditsPlaceNow(const PortMapThing* thing) {
    const std::string room = pce::travel::GetRoom();
    if (thing == nullptr || room.empty() || !pce::features::IsInGame() || pce::features::IsModeOn() || s_AskedCount >= ASKED_MAX) {
        return 0;
    }
    PortMapEntry entry = {};
    snprintf(entry.source, sizeof(entry.source), "a script");
    snprintf(entry.room, sizeof(entry.room), "%s", room.c_str());
    entry.t = *thing;
    s_Asked.push_back(entry);
    s_AskedCount++;
    return 1;
}

int portMapEditsRemoveNow(const char* id) {
    if (id == nullptr || id[0] == '\0') {
        return 0;
    }
    const auto isIt = [id](const PortMapThing& thing) { return strcmp(thing.id, id) == 0; };
    const size_t before = s_Asked.size() + s_Things.size();
    s_Asked.erase(std::remove_if(s_Asked.begin(), s_Asked.end(), [&](const PortMapEntry& entry) { return isIt(entry.t); }), s_Asked.end());
    for (size_t i = s_Things.size(); i > 0; i--) {
        if (isIt(s_Things[i - 1].thing)) {
            TakeAway(s_Things[i - 1]);
            s_Things.erase(s_Things.begin() + static_cast<std::ptrdiff_t>(i - 1));
        }
    }
    return s_Asked.size() + s_Things.size() != before ? 1 : 0;
}

void portMapEditsHold(int on) { s_IsHoldWanted = on != 0; }

const char* portMapEditsEntrance(int i) {
    const fld::Manager* const field = GetField();
    const fld::maplink::Manager* const links = field != nullptr ? field->m_MaplinkManager : nullptr;
    for (s32 k = 0; links != nullptr && k < static_cast<s32>(links->m_Count); k++) {
        const char* const name = links->m_Links[k]->nameOrNull();
        // (without the ways the port has made: a pipe of the editor's, a door that a feature opened)
        if (name != nullptr && strncmp(name, OWN_PREFIX, sizeof(OWN_PREFIX) - 1) != 0 && strcmp(name, "people_exit") != 0 && i-- == 0) {
            return name;
        }
    }
    return nullptr;
}

int portMapEditsCast(const float origin[3], const float dir[3], float dist, float out[3]) {
    CollisionResult result;
    if (!Cast(origin, dir, dist, &result)) {
        return 0;
    }
    PutPaperCutPlace(result.m_Hit.m_Pos, out);
    return 1;
}

int portMapEditsCastName(const float origin[3], const float dir[3], float dist, char* name, int size) {
    CollisionResult result;
    const CCollisionScene* const scene = GetRoomCollision();
    if (name == nullptr || size <= 0 || scene == nullptr || !Cast(origin, dir, dist, &result) || result.m_Shape == nullptr ||
        (scene->m_Parts.Find(result.m_Shape) < 0 && scene->FindMesh(result.m_Shape) < 0)) {
        return 0;  // nothing there, or a thing's collision and not the room's
    }
    snprintf(name, static_cast<size_t>(size), "%s", result.m_Shape);
    return 1;
}

const char* portMapEditsRoomModel(int i) {
    const nn::g3d::ResDic* const names = GetModelNames(GetRoomModel());
    return names != nullptr && i >= 0 && i < names->GetCount() ? names->GetKeyString(i) : nullptr;
}

const char* portMapEditsRoomCollision(int i) { return GetCollisionName(i); }

const char* portMapEditsRoomActor(int i) {
    if (GetField() == nullptr) {
        return nullptr;
    }
    const auto isNext = [&i](const char* name) {
        return name[0] != '\0' && strncmp(name, OWN_PREFIX, sizeof(OWN_PREFIX) - 1) != 0 && i-- == 0;
    };
    for (wld::chr::Chr& object : fld::mobj::g_Manager->m_ChrList) {
        if (isNext(object.m_Name)) {
            return object.m_Name;
        }
    }
    for (wld::chr::Chr& npc : fld::npc::g_Manager->m_ChrList) {
        if (isNext(npc.m_Name)) {
            return npc.m_Name;
        }
    }
    return nullptr;
}

int portMapEditsActorPos(const char* name, float out[3]) {
    const wld::chr::Chr* const actor = FindActor(name);
    if (actor == nullptr) {
        return 0;
    }
    PutPaperCutPlace(actor->m_Position, out);
    return 1;
}

int portMapEditsItemName(int id, char* out, int size) {
    if (out == nullptr || size <= 0 || FindItem(id) == nullptr) {
        return 0;
    }
    const char* const item = FindItem(id);
    PutText(pce::hud::GetGameText(fld::item::GetData(item)->labelName), out, size);
    if (out[0] == '\0') {
        snprintf(out, static_cast<size_t>(size), "%d", id);
    }
    return 1;
}

// This game has no table of an area's battles: each enemy of a room has its own. So the list is the room's enemies.
const char* portMapEditsFormationName(int i) {
    const std::vector<std::string>& enemies = GetEnemies();
    return i >= 0 && i < static_cast<int>(enemies.size()) ? enemies[i].c_str() : nullptr;
}

int portMapEditsFormation(int i, char* out, int size) {
    const char* const name = portMapEditsFormationName(i);
    if (out == nullptr || size <= 0 || name == nullptr) {
        return 0;
    }
    const std::string text = GetFight(name);
    if (text.empty()) {
        // (he hasn't been in the room since the start)
        snprintf(out, static_cast<size_t>(size), "%s", name);
    } else {
        snprintf(out, static_cast<size_t>(size), "%s", text.c_str());
    }
    return 1;
}

const char* portMapEditsModel(int i) { return map_things::GetCharacter(i); }

void portMapEditorRequest(void) { s_IsEditorAsked = true; }

int portMapEditorTakeRequest(void) {
    if (!s_IsEditorAsked || !pce::features::IsFieldFree()) {
        return 0;
    }
    s_IsEditorAsked = false;
    return 1;
}

}  // extern "C"
