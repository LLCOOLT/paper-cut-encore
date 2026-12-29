#include "placer.h"

#include <ctype.h>
#include <stdio.h>
#include <string.h>

#include <algorithm>
#include <deque>
#include <map>

#include "battle_kit/battle_kit.h"
#include "encore/battle_kit.h"
#include "framework/package.h"
#include "fs/elf_file.h"
#include "wld/btl/battle_set_data.h"
#include "wld/fld/data.h"
#include "wld/fld/gmap/gmap.h"
#include "wld/fld/gmap/manager.h"
#include "wld/fld/item/data.h"
#include "wld/fld/item/item.h"
#include "wld/fld/item/manager.h"
#include "wld/fld/manager.h"
#include "wld/fld/mobj/manager.h"
#include "wld/fld/mobj/mobj.h"
#include "wld/fld/npc/manager.h"
#include "wld/fld/npc/npc.h"
#include "wld/res/res.h"

namespace pce {
namespace levels {
namespace {

namespace fld = wld::fld;

/** One thing in the map; which handle is in use says its type. */
struct Placed {
    ThingType type;
    fld::mobj::MobjHandle object;
    fld::npc::NpcHandle enemy;
    fld::item::ItemHandle item;
};
std::map<int, Placed> s_Placed;

/** An object keeps a pointer to the record it was placed by, so the records stay until the map is gone. */
struct Record {
    std::string name;
    fld::data::DisposMobj data;
};
std::deque<Record> s_Records;

const char COIN[] = "ITEM_USE_COIN";

/** The records of a table in one of the map's data modules. */
template <class T>
std::vector<const T*> GetRecords(wld::res::ResElf* module, const char* table, const char* count) {
    std::vector<const T*> records;
    if (module != nullptr && module->m_File != nullptr) {
        const s32* number = static_cast<const s32*>(module->m_File->getSymbol(count));
        const T* first = static_cast<const T*>(module->m_File->getSymbol(table));
        for (s32 i = 0; number != nullptr && first != nullptr && i < *number; i++) {
            records.push_back(&first[i]);
        }
    }
    return records;
}

std::vector<const fld::data::DisposMobj*> GetObjects() {
    const std::vector<std::unique_ptr<wld::res::ResElf>>& modules = fld::g_Manager->m_MobjElfs;
    return GetRecords<fld::data::DisposMobj>(modules.empty() ? nullptr : modules.front().get(), "wld::fld::data::s_disposMobj",
                                             "wld::fld::data::disposMobj_num");
}

std::vector<const fld::npc::DisposNpc*> GetEnemies() {
    std::vector<const fld::npc::DisposNpc*> enemies;
    for (const fld::npc::DisposNpc* record :
         GetRecords<fld::npc::DisposNpc>(fld::g_Manager->m_NpcElf.get(), "wld::fld::data::s_disposNpc", "wld::fld::data::disposNpc_num")) {
        // Without a battle of its own it would begin none.
        if (record->enemy && record->name != nullptr && record->npcId != nullptr && record->btlSetId != nullptr) {
            enemies.push_back(record);
        }
    }
    return enemies;
}

void AddOnce(std::vector<std::string>* names, const char* name) {
    if (name != nullptr && std::find(names->begin(), names->end(), name) == names->end()) {
        names->push_back(name);
    }
}

/**
 * The thing's name on the map. The game keeps flags under it. In a level, whose flags are gone with it, nothing else on
 * the map may have the name, not even what was taken away a moment ago: the game looks enemies up by theirs. A lasting
 * thing has the same name at each visit, made of what it is and where: a new one each time would fill the player's file.
 */
std::string MakeName(const Thing& thing, bool isLasting) {
    static unsigned s_Count = 0;
    if (!isLasting) {
        return "pce_level_" + std::to_string(++s_Count);
    }
    char text[160];
    snprintf(text, sizeof(text), "%d %.2f %.2f %.2f %s", thing.type, thing.x, thing.y, thing.z, thing.name.c_str());
    u32 hash = 0x811c9dc5;
    for (const char* c = text; *c != '\0'; c++) {
        hash = (hash ^ static_cast<u8>(*c)) * 0x01000193;
    }
    snprintf(text, sizeof(text), "pce_map_%08x", hash);
    return text;
}

bool PlaceObject(const Thing& thing, bool isLasting, Placed* placed) {
    const fld::data::DisposMobj* original = nullptr;
    for (const fld::data::DisposMobj* record : GetObjects()) {
        if (record->kind != nullptr && thing.name == record->kind) {
            original = record;
            break;
        }
    }
    if (original == nullptr || fld::data::FindMobjData(thing.name.c_str()) == nullptr) {
        return false;
    }
    // A copy of the map's own record, for what is in it: a block's items, the shadow. It stands alone and is to be seen.
    s_Records.push_back({MakeName(thing, isLasting), *original});
    Record& record = s_Records.back();
    record.data.disposId = record.name.c_str();
    // The map's own object may note under a flag of the story that it was opened or used; the copy has one of its own.
    record.data.flagGroupId = nullptr;
    // The map's script has these for the one object it knows, and they may move the story on.
    record.data.funcInit = record.data.funcMain = record.data.funcAction = nullptr;
    for (const char*& callBack : record.data.callBacks) {
        callBack = nullptr;
    }
    record.data.hidden = false;
    record.data.houseId = nullptr;
    record.data.followName = nullptr;
    record.data.followLocator = nullptr;
    record.data.distErase = false;
    record.data.pos[0] = thing.x;
    record.data.pos[1] = thing.y;
    record.data.pos[2] = thing.z;
    record.data.rot[0] = record.data.rot[2] = 0.0f;
    record.data.rot[1] = thing.angle;

    // As the game places the objects of a map (wld::fld::Manager::disposMap).
    fld::mobj::EntryParam param = {};
    param.name = record.data.disposId;
    param.kind = original->kind;
    memcpy(param.pos, record.data.pos, sizeof(param.pos));
    memcpy(param.rot, record.data.rot, sizeof(param.rot));
    param.index = -1;
    param.dispos = &record.data;
    fld::mobj::Manager* manager = fld::g_Manager->m_MobjManager;
    fld::mobj::Mobj* object = new (manager->m_MobjAlloc.Alloc()) fld::mobj::Mobj(manager);
    object->init(param);
    manager->m_ChrList.push_back(*object);
    object->m_Position = math::Vec3(thing.x, thing.y, thing.z);
    object->m_Rot = math::Vec3(0.0f, thing.angle, 0.0f);
    placed->object = fld::mobj::MobjHandle(object);
    return true;
}

bool PlaceEnemy(const Thing& thing, bool isLasting, Placed* placed) {
    for (const fld::npc::DisposNpc* original : GetEnemies()) {
        if (thing.name != original->name) {
            continue;
        }
        // The enemy keeps a copy of the record and of its strings.
        const std::string name = MakeName(thing, isLasting);
        fld::npc::DisposNpc record = *original;
        record.name = name.c_str();
        record.notPlaced = false;
        record.invisible = false;
        record.defeatFlagKind = nullptr;
        record.houseId = nullptr;
        record.distEraseParent = nullptr;
        // The map's script has these for the one enemy it knows.
        record.funcInit = record.funcEntry = record.funcMain = record.funcTalk = nullptr;
        record.funcAction = record.funcExit = record.funcEscape = nullptr;
        // Where it walks about and follows Mario to moves along with it.
        for (fld::npc::NpcArea* area : {&record.prowlArea, &record.traceArea}) {
            area->center.x += thing.x - original->pos.x;
            area->center.y += thing.y - original->pos.y;
            area->center.z += thing.z - original->pos.z;
        }
        record.pos.x = thing.x;
        record.pos.y = thing.y;
        record.pos.z = thing.z;
        record.rot = thing.angle;
        fld::npc::EntryData data = {};
        data.dispos = &record;
        data.name = record.name;
        data.script = fld::g_Manager->m_GmapManager->getGmap();
        placed->enemy = fld::g_Manager->m_NpcManager->entry(&data);
        // Enemies with the same battle leave together when one is beaten; a level counts each by itself.
        if (fld::npc::Npc* enemy = placed->enemy.get()) {
            enemy->m_AreaEncountDisabled = true;
        }
        return true;
    }
    return false;
}

bool PlaceItem(const Thing& thing, bool isLasting, Placed* placed) {
    const std::string id = thing.type == THING_COIN ? COIN : thing.name;
    if (fld::item::GetData(id.c_str()) == nullptr) {
        return false;
    }
    const std::string name = MakeName(thing, isLasting);
    fld::item::SetupParam param;
    param.name = name.c_str();
    param.itemId = id.c_str();
    param.pos = math::Vec3(thing.x, thing.y, thing.z);
    param.dir = thing.angle;
    param.fromType = fld::item::FROM_TYPE_STAY;  // else it jumps out as from a block
    placed->item = fld::g_Manager->m_ItemManager->entry(&param);
    return placed->item.get() != nullptr;
}

/** Off the map at the next update, as the scripts' own functions "Delete" do it. */
void Remove(wld::chr::Chr* chr) {
    if (chr->m_ModelLoads.m_Model.get() != nullptr) {
        chr->m_ModelLoads.m_Model.get()->m_Visible = false;
    }
    chr->m_StatusFlags |= wld::chr::STATUS_REMOVABLE;
}

}  // namespace

std::vector<std::string> ListObjects() {
    std::vector<std::string> names;
    for (const fld::data::DisposMobj* record : GetObjects()) {
        AddOnce(&names, record->kind);
    }
    return names;
}

std::vector<std::string> ListEnemies() {
    std::vector<std::string> names;
    for (const fld::npc::DisposNpc* record : GetEnemies()) {
        AddOnce(&names, record->name);
    }
    return names;
}

std::u16string GetShownName(ThingType type, const std::string& name) {
    if (type == THING_ENEMY) {
        for (const fld::npc::DisposNpc* record : GetEnemies()) {
            const wld::btl::data::BattleGroupData* const group = name == record->name ? pce_FindBattleGroup(record->btlSetId) : nullptr;
            if (group != nullptr && group->unitNum > 0) {
                const std::u16string shown = kit::GetKindName(group->units[0].kindName);
                if (!shown.empty() && shown != u"?") {
                    return shown;
                }
            }
        }
        return features::ToWide(name);
    }
    // "Mobj_BushB1" is "Bush B1".
    const std::string own = name.compare(0, 5, "Mobj_") == 0 ? name.substr(5) : name;
    std::string words;
    for (size_t i = 0; i < own.size(); i++) {
        const bool isBegin = i > 0 && isupper(static_cast<unsigned char>(own[i])) && islower(static_cast<unsigned char>(own[i - 1]));
        words += isBegin ? " " : "";
        words += own[i] == '_' ? ' ' : own[i];
    }
    return features::ToWide(words);
}

bool Place(const Thing& thing, int number, bool isLasting) {
    TakeAway(number);
    Placed placed;
    placed.type = thing.type;
    bool isPlaced = true;
    switch (thing.type) {
    case THING_OBJECT:
        isPlaced = PlaceObject(thing, isLasting, &placed);
        break;
    case THING_ENEMY:
        isPlaced = PlaceEnemy(thing, isLasting, &placed);
        break;
    case THING_ITEM:
    case THING_COIN:
        isPlaced = PlaceItem(thing, isLasting, &placed);
        break;
    default:
        return true;
    }
    if (!isPlaced) {
        fprintf(stderr, "[level] this map has no %s\n", thing.name.c_str());
        return false;
    }
    s_Placed[number] = placed;
    return true;
}

bool IsThere(int number) {
    const auto found = s_Placed.find(number);
    if (found == s_Placed.end()) {
        return false;
    }
    const Placed& placed = found->second;
    switch (placed.type) {
    case THING_OBJECT:
        return placed.object.get() != nullptr;
    case THING_ENEMY: {
        // As the script function npc::IsAlive tells it.
        const fld::npc::Npc* enemy = placed.enemy.get();
        return enemy != nullptr && !enemy->m_Dead && (enemy->m_Undead || enemy->m_ExitReason == 0);
    }
    default:
        // Not proven in play: that a taken item's character goes at once, and not only after the notice about it.
        return placed.item.get() != nullptr;
    }
}

void TakeAway(int number) {
    const auto found = s_Placed.find(number);
    if (found == s_Placed.end()) {
        return;
    }
    if (fld::mobj::Mobj* object = found->second.object.get()) {
        Remove(object);
    }
    if (fld::npc::Npc* enemy = found->second.enemy.get()) {
        enemy->hide();
        Remove(enemy);
        enemy->m_ExistState = wld::chr::EXIST_STATE_REMOVED;
    }
    if (fld::item::Item* item = found->second.item.get()) {
        Remove(item);
    }
    s_Placed.erase(found);
}

void BeginMap() {
    s_Placed.clear();
    s_Records.clear();
}

}  // namespace levels
}  // namespace pce
