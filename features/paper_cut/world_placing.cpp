// Puts the items of Paper Cut's randomizer into this game. The items on the ground and in objects are written into the data
// of each map after it is loaded and before anything is made from it, so that the game's own code does all the rest: it
// loads the right models, opens the chests and keeps the flags. The data stays in memory between two visits, so each time
// everything is written anew, the game's own items included.
#include <float.h>
#include <stdio.h>
#include <string.h>

#include <chrono>
#include <map>
#include <memory>
#include <string>
#include <vector>

#include "../archipelago/open_world_file.h"
#include "../archipelago/rando_gen.h"
#include "../archipelago/ttyd_ap.h"
#include "../archipelago/ttyd_rando.h"
#include "encore/features.h"
#include "encore/randomizer.h"
#include "framework/kit.h"
#include "framework/package.h"
#include "fs/elf_file.h"
#include "port/open_world.h"
#include "port/rando_seeds.h"
#include "port/discover.h"
#include "port/labs.h"
#include "port/settings.h"
#include "port/tr.h"
#include "pouch/pouch.h"
#include "pouch/switch.h"
#include "shop/shop.h"
#include "wld/fld/data.h"
#include "wld/fld/data/item_data.h"
#include "wld/fld/item/data.h"
#include "wld/fld/item/item.h"
#include "wld/fld/item/manager.h"
#include "wld/fld/manager.h"
#include "wld/fld/mobj/mobj.h"
#include "wld/manager.h"
#include "wld/res/res.h"
#include "world_gifts.h"
#include "world_open.h"
#include "world_places.h"

extern "C" int portRandoRunMystery(void);  // archipelago/ttyd_rando.cpp

namespace {

using namespace pce::paper_cut;
using pce::randomizer::AnySpot;
using pce::randomizer::GetPool;
using pce::randomizer::Spot;
using wld::fld::data::DisposMobj;
using wld::fld::item::DisposData;
using wld::fld::item::ItemData;
using wld::fld::item::ItemLotData;

const char LIST_PREFIX[] = "PCE_";
const char LIST_SYMBOL[] = "wld::fld::data::s_data";

/** A copy of `text` that stays where it is, since the game's data points at it. */
const char* Keep(const std::string& text) {
    static std::map<std::string, std::unique_ptr<std::string>> s_Texts;
    std::unique_ptr<std::string>& kept = s_Texts[text];
    if (kept == nullptr) {
        kept.reset(new std::string(text));
    }
    return kept->c_str();
}

/**
 * An object names a list of items, not an item. Gives the game a longer table of lists: its own, then one for each item
 * that can be placed. Every reader finds the table by its symbol, so the symbol is led to the new one.
 */
bool AddItemLists() {
    static std::vector<ItemLotData> s_Lists;
    const wld::res::ResElf* resource = g_Wld->m_FldData.getAs<wld::res::ResElf>();
    if (resource == nullptr) {
        return false;
    }
    const fs::ElfFile* file = resource->m_File;
    const ItemLotData* table = static_cast<const ItemLotData*>(file->getSymbol(LIST_SYMBOL));
    if (table == nullptr) {
        return false;
    }
    if (table == s_Lists.data()) {
        return true;
    }
    s_Lists.clear();
    ItemLotData single = {};
    for (; table->name != nullptr; table++) {
        s_Lists.push_back(*table);
        if (single.name == nullptr && table->entryNum == 1 && table->totalWeight != 0) {
            single = *table;
        }
    }
    const ItemLotData end = *table;
    if (single.name == nullptr) {
        s_Lists.clear();
        return false;
    }
    std::map<std::string, bool> items;
    for (const ItemData* item = wld::fld::data::GetItemTable(); item != nullptr && item->id != nullptr; item++) {
        items[item->id] = true;
    }
    for (const auto& item : items) {
        single.name = Keep(LIST_PREFIX + item.first);
        single.entries[0].itemId = Keep(item.first);
        s_Lists.push_back(single);
    }
    s_Lists.push_back(end);

    const uintptr_t old = reinterpret_cast<uintptr_t>(file->getSymbol(LIST_SYMBOL));
    for (s32 i = file->m_GlobalBegin; i < file->m_GlobalEnd; i++) {
        Elf64_Sym& symbol = const_cast<Elf64_Sym&>(file->m_Symbols[i]);
        // Numbers from 0xff00 on name no section.
        if (symbol.st_size != 0 && symbol.st_shndx < 0xff00 &&
            file->m_Base + symbol.st_value + file->m_Sections[symbol.st_shndx].sh_offset == old) {
            symbol.st_value += reinterpret_cast<uintptr_t>(s_Lists.data()) - old;
        }
    }
    return file->getSymbol(LIST_SYMBOL) == s_Lists.data();
}

/** What the game's own data has in a record, by its room and name: from the first look at it, before anything was written. */
struct Own {
    const char *item, *flag, *kind;
};
const Own& GetOwn(const AnySpot& spot, const char* item, const char* flag, const char* kind) {
    static std::map<const AnySpot*, Own> s_Own;
    const auto keep = [](const char* text) { return text != nullptr ? Keep(text) : nullptr; };
    const auto found = s_Own.find(&spot);
    return found != s_Own.end() ? found->second : s_Own.insert({&spot, {keep(item), keep(flag), keep(kind)}}).first->second;
}

/** A block of ten coins gives one thing like the block beside it. */
const char* GetPlainBlock(const char* kind) {
    static const char* const KINDS[][2] = {
        {"１０カウントブロック_即時", "ハテナブロック"},
        {"１０カウントブロック", "ハテナブロック"},
        {"隠→10カウント_床", "隠→ハテナ_床"},
        {"隠→10カウント", "隠→ハテナ"},
    };
    for (const auto& pair : KINDS) {
        if (strcmp(kind, pair[0]) == 0) {
            return pair[1];
        }
    }
    return kind;
}

/** By the map a record itself names: the rooms of the Pit share the data of one. */
const AnySpot* FindSpot(const char* map, const char* name, Spot::Table table) {
    static std::map<std::string, const AnySpot*> s_Spots;
    if (s_Spots.empty()) {
        for (const AnySpot* spot : GetSeedSpots()) {
            s_Spots[std::to_string(spot->spot.table) + spot->spot.map + "/" + spot->spot.name] = spot;
        }
    }
    const auto found = map != nullptr && name != nullptr ? s_Spots.find(std::to_string(table) + map + "/" + name) : s_Spots.end();
    return found != s_Spots.end() ? found->second : nullptr;
}

const char* GetNewItem(const AnySpot& spot) {
    const char* const item = GetSeedItem(spot.spot.map, spot.spot.name, spot.spot.table);
    static const bool s_IsListed = getenv("PCE_LIST_PLACES") != nullptr;  // for a test
    if (s_IsListed) {
        fprintf(stderr, "[placed] %s/%s\t%s\t%s\n", spot.spot.map.c_str(), spot.spot.name.c_str(), spot.spot.own.c_str(), item != nullptr ? item : "-");
    }
    return item;
}

void WriteItems(const wld::res::ResElf& file) {
    const s32* count = static_cast<const s32*>(file.getSymbol("wld::fld::data::disposItem_num"));
    DisposData* records = static_cast<DisposData*>(file.getSymbol("wld::fld::data::s_disposItem"));
    for (s32 i = 0; count != nullptr && records != nullptr && i < *count; i++) {
        if (const AnySpot* spot = FindSpot(records[i].map, records[i].name, Spot::TABLE_ITEMS)) {
            const Own& own = GetOwn(*spot, records[i].item, nullptr, nullptr);
            const char* item = GetNewItem(*spot);
            records[i].item = item != nullptr ? Keep(item) : own.item;
        }
    }
}

void WriteObjects(const wld::res::ResElf& file, Spot::Table table) {
    const s32* count = static_cast<const s32*>(file.getSymbol("wld::fld::data::disposMobj_num"));
    DisposMobj* records = static_cast<DisposMobj*>(file.getSymbol("wld::fld::data::s_disposMobj"));
    for (s32 i = 0; count != nullptr && records != nullptr && i < *count; i++) {
        if (const AnySpot* spot = FindSpot(records[i].mapId, records[i].disposId, table)) {
            // A shine block's script doesn't look at the list, but the models of the items in it are loaded.
            const Own& own = GetOwn(*spot, records[i].itemSets[0].id, records[i].flagGroupId, records[i].kind);
            const char* item = GetNewItem(*spot);
            records[i].itemSets[0].id = item != nullptr ? Keep(LIST_PREFIX + std::string(item)) : own.item;
            records[i].kind = item != nullptr ? GetPlainBlock(own.kind) : own.kind;
            if (table == Spot::TABLE_OBJECTS && own.flag == nullptr) {
                // A bush gives its thing again and again; what the seed put there, once. The flag also tells that it was taken.
                records[i].flagGroupId = pouch::g_Switch->getGswf(spot->flag.c_str()) ? nullptr : Keep(spot->flag);
            }
        }
    }
}

void PlaceItems() {
    if (!pce::features::IsInGame() || pouch::g_PouchData == nullptr) {
        return;
    }
    pce::paper_cut::PrepareNewFile();
    pce::paper_cut::PrepareGuide();
    ReadArea(std::string(pouch::g_PouchData->mapName.c_str()).substr(0, 3));
    if (!HasSeed()) {
        return;
    }
    if (!AddItemLists()) {
        fprintf(stderr, "[randomizer] the game's item lists are not as expected; nothing is placed\n");
        return;
    }
    const wld::fld::Manager* field = wld::fld::g_Manager;
    if (field->m_ItemElf != nullptr) {
        WriteItems(*field->m_ItemElf);
    }
    if (!field->m_MobjElfs.empty()) {
        WriteObjects(*field->m_MobjElfs.front(), Spot::TABLE_OBJECTS);
    }
    if (field->m_AobjElf != nullptr) {
        WriteObjects(*field->m_AobjElf, Spot::TABLE_ANIMATED);
    }
}

/** The shine block of this map whose item comes out here, just above its middle (mobj_BlockShine), or null. */
const AnySpot* FindShineBlock(const math::Vec3& position) {
    const char* map = pouch::g_PouchData->mapName.c_str();
    const AnySpot* nearest = nullptr;
    f32 least = 3.0f * 3.0f;
    for (const AnySpot* spot : GetSeedSpots()) {
        if (spot->spot.isShineBlock && spot->spot.map == map) {
            const wld::fld::mobj::Mobj* const block = wld::fld::mobj::Find(spot->spot.name.c_str());
            const f32 distance = block != nullptr ? (block->m_Position - position).LengthSquared() : least;
            if (distance < least) {
                least = distance;
                nearest = spot;
            }
        }
    }
    return nearest;
}

// ---- what didn't fit into the bag ----

const char OWED[] = "PCE_RANDO_OWED";

void AddOwed(const std::string& item, s32 change) {
    for (const std::string& name : {std::string(OWED), OWED + ("_" + item)}) {
        pouch::g_Switch->setGsw(name.c_str(), pouch::g_Switch->getGsw(name.c_str()) + change);
    }
}

// With a full bag the game asks what to use or toss for the thing, and lets it lie there when nothing is. It is owed all the
// same, as it would be gone with the room, but not once Mario has taken it after all.
struct Due {
    std::string item, room;
    s32 had;  // of it, before
};
std::vector<Due> s_Dues;

void AddDue(const std::string& item, s32 had) {
    AddOwed(item, 1);
    s_Dues.push_back({item, pouch::g_PouchData->mapName, had});
}

bool IsLying(const std::string& item) {
    for (wld::chr::Chr& chr : wld::fld::item::g_Manager->m_ChrList) {
        const auto& lying = static_cast<const wld::fld::item::Item&>(chr);
        if (lying.m_Data != nullptr && item == lying.m_Data->id && chr.isVisible() && chr.m_Position.get_y() > -300.0f) {
            return true;
        }
    }
    return false;
}

void WatchDues() {
    for (size_t i = 0; i < s_Dues.size();) {
        Due& due = s_Dues[i];
        const bool isHere = due.room == pouch::g_PouchData->mapName;
        const s32 has = isHere ? pouch::g_PouchData->checkItem(due.item.c_str()) : 0;
        const bool isTaken = isHere && has > due.had && !IsLying(due.item);
        if (isTaken) {
            AddOwed(due.item, -1);
        }
        if (isTaken || !isHere) {
            s_Dues.erase(s_Dues.begin() + static_cast<long>(i));
            continue;
        }
        due.had = has < due.had ? has : due.had;
        i++;
    }
}

bool IsDue(const std::string& item) {
    for (const Due& due : s_Dues) {
        if (due.item == item) {
            return true;
        }
    }
    return false;
}

pce::features::EachFrame s_Frame([] {
    if (!pce::features::IsInGame()) {
        s_Dues.clear();  // (another file)
        return;
    }
    if (!pce::features::IsFieldFree()) {
        return;
    }
    WatchDues();
    if (pouch::g_Switch->getGsw(OWED) <= 0) {
        return;
    }
    for (const ItemData* item = wld::fld::data::GetItemTable(); item != nullptr && item->id != nullptr; item++) {
        const std::string name = std::string(OWED) + "_" + item->id;
        if (pouch::g_Switch->getGsw(name.c_str()) > 0 && !(IsDue(item->id) && IsLying(item->id)) &&
            pouch::g_PouchData->canGetItem(item->id) && pouch::g_PouchData->getItem(item->id)) {
            wld::fld::item::SetCollected(as::string(item->id));
            AddOwed(item->id, -1);
            const std::string given = item->id;
            for (size_t i = 0; i < s_Dues.size(); i++) {
                if (s_Dues[i].item == given) {
                    s_Dues.erase(s_Dues.begin() + static_cast<long>(i));
                    break;
                }
            }
            return;
        }
    }
});

void PrepareItem(wld::fld::item::SetupParam* param) {
    if (param->itemId == nullptr || param->name == nullptr) {
        return;
    }
    if (param->mobj != nullptr) {
        // Out of a block. The game lets only consumable items lie there and vanish after a while.
        if (GetPool(param->itemId) != pce::randomizer::POOL_ITEMS && GetPool(param->itemId) != 0) {
            param->vanishType = wld::fld::item::VANISH_TYPE_NONE;
        }
        return;
    }
    std::string flag;
    if (param->dispos == nullptr) {
        bool isSold = false;
        if (const char* item = GetSceneItem(pouch::g_PouchData->mapName.c_str(), param->itemId, &flag, &isSold)) {
            if (strcmp(param->itemId, "ITEM_USE_COIN_EVT") == 0 || strcmp(param->itemId, "ITEM_USE_MONTE") == 0) {
                SetGift(strcmp(item, param->itemId) == 0 ? "" : item, flag);
            }
            param->itemId = item;
            param->getFlag = param->getFlag != nullptr ? param->getFlag : Keep(flag);
            return;
        }
    }
    // A shine block's script makes its Shine Sprite without a name, and puts into the bag what it has got here.
    if (param->name[0] == '\0' && strcmp(param->itemId, "ITEM_KEY_POWERUP") == 0) {
        const AnySpot* block = FindShineBlock(param->pos);
        const char* item = block != nullptr ? GetNewItem(*block) : nullptr;
        if (item != nullptr) {
            param->itemId = item;
            if (!pouch::g_PouchData->canGetItem(item)) {
                AddDue(item, pouch::g_PouchData->checkItem(item));
            }
        }
    }
}

}  // namespace

namespace pce {
namespace paper_cut {

void GiveOrOwe(const char* item, int had) {
    if (pouch::g_PouchData->checkItem(item) > had) {
        return;  // (taken as it was shown, for another thing of a full bag)
    }
    if (pouch::g_PouchData->canGetItem(item) && pouch::g_PouchData->getItem(item)) {
        wld::fld::item::SetCollected(as::string(item));
    } else {
        AddDue(item, had);
    }
}

}  // namespace paper_cut
}  // namespace pce

namespace {

/** The seed that is played: the program's, or an open-world file's own. */
bool GetSeed(ttyd_rando::Options* options, std::vector<ttyd_rando::Placement>* placements) {
    int number = 0;
    const std::vector<ttyd_rando::Placement>* const own = portOpenOn() && !portOpenApFile() ? portOpenFilePlacements(number) : nullptr;
    if (own == nullptr) {
        return portRandoRunSeed(*options, *placements);
    }
    *placements = *own;
    return portOpenFileOptions(*options);
}

/** Where a thing of the kind `item` still lies in this seed, in the fortune teller's words; "" none. */
std::string MakeReading(const char* item, s32 number) {
    ttyd_rando::Options options;
    std::vector<ttyd_rando::Placement> placements;
    GetSeed(&options, &placements);
    std::vector<int> places;
    for (const ttyd_rando::Placement& placement : placements) {
        const int thing = portRandoGameItem(placement.item);
        const char* const name = thing > 0 ? FindSeedItemName(thing) : nullptr;
        if (name != nullptr && strcmp(name, item) == 0 && !IsPlaceFound(placement.location)) {
            places.push_back(placement.location);
        }
    }
    if (places.empty()) {
        return portTr("None is left to be found.");
    }
    // Two fortunes in a row are to be about places far from each other.
    const std::string place = GetPlaceName(places[static_cast<size_t>(number) * 37 % places.size()]);
    return portTrf("One lies here: %s", place.substr(0, place.find(": ")).c_str());
}

}  // namespace

void pce_PlaceItems() { PlaceItems(); }

void pce_PrepareItem(wld::fld::item::SetupParam* param) {
    if (HasSeed()) {
        PrepareItem(param);
    }
}

const char* pce_TakeSceneItem(const char* id) {
    static std::string s_Last;
    static std::chrono::steady_clock::time_point s_When;
    if (!HasSeed()) {
        return id;
    }
    const std::string map = pouch::g_PouchData->mapName.c_str(), key = map + "/" + id;
    std::string flag;
    const auto now = std::chrono::steady_clock::now();
    bool isSold = false;
    if (const char* item = GetSceneItem(map, id, &flag, &isSold)) {
        pouch::g_Switch->setGswf(flag.c_str(), true);
        s_Last = isSold ? "" : key;
        s_When = now;
        fprintf(stderr, "[randomizer] the scene in %s gives %s instead of %s\n", map.c_str(), item, id);
        if (!pouch::g_PouchData->canGetItem(item)) {
            AddOwed(item, 1);
            return nullptr;
        }
        return item;
    }
    // The scene showed the thing, which was the find, and now puts it into the bag as well.
    return key == s_Last && now - s_When < std::chrono::seconds(8) ? nullptr : id;
}

const char* pce_GetStarLine(const char* label) { return HasSeed() ? GetStarLine(label) : label; }

bool pce_KeepsStarStone(s32 chapter) { return pouch::g_PouchData != nullptr && chapter >= 1 && chapter <= 7 && KeepsStar(chapter); }

const char* pce_GetSceneItem(const char* id) {
    std::string flag;
    bool isSold = false;
    const char* const item = HasSeed() ? GetSceneItem(pouch::g_PouchData->mapName.c_str(), id, &flag, &isSold) : nullptr;
    return item != nullptr ? item : id;
}

bool pce_IsPlacedList(const char* name) { return strncmp(name, LIST_PREFIX, sizeof(LIST_PREFIX) - 1) == 0; }

const char* pce_GetReading(const char* item, s32 number) {
    ttyd_rando::Options options;
    std::vector<ttyd_rando::Placement> placements;
    const unsigned pool = strcmp(item, "ITEM_USE_STARPIECE") == 0 ? ttyd_rando::kStarPieces : ttyd_rando::kShineSprites;
    if (!HasSeed() || !GetSeed(&options, &placements) || (options.pools & pool) == 0) {
        return nullptr;  // they lie where the game has them
    }
    static const int* const s_Setting = portSettingsDeclare("rando_readings", 1, 0, 1);
    if (*s_Setting == 0 || !portLabOn("rando_readings")) {
        return nullptr;
    }
    portDiscoverUsed("rando_readings");
    static const char LABEL[] = "PAPER_CUT_READING";
    pce::features::SetText(LABEL, pce::features::ToWide(MakeReading(item, number)));
    return LABEL;
}

const wld::fld::item::ItemData* pce_GetShownItem(const wld::fld::item::ItemData* item, const void* dispos) {
    // Paper Cut's mystery items: a place's item shows as a Mystery until it is taken. What a script brings out stays as it is.
    const DisposData* const record = static_cast<const DisposData*>(dispos);
    const ItemData* const mystery = pce_GetMysteryItem();
    return mystery != nullptr && record != nullptr && !record->firstInvisible ? mystery : item;
}

const wld::fld::item::ItemData* pce_GetMysteryItem() {
    return HasSeed() && (portOpenOn() != 0 ? portOpenMystery() : portRandoRunMystery()) != 0 ? wld::fld::item::GetData("ITEM_USE_NANIGA_OKORUKANA") : nullptr;
}

/** The shop of the map `map` has its goods: a seed that moves the shops' stock has other items on the shelves. */
void PutSeedGoods(shop::ShopWork* work, const char* map) {
    ForgetShelves();
    for (shop::GoodsInfo& goods : work->m_Goods) {
        std::string item, flag;
        int price = 0;
        bool isSoldOut = false;
        if (!goods.m_SoldOut && GetSeedShelf(map, goods.m_ItemNo.c_str(), &item, &price, &flag, &isSoldOut)) {
            NoteShelfOwn(static_cast<int>(&goods - &work->m_Goods[0]), item, goods.m_ItemNo.c_str());
            goods.m_SellPrice = item != goods.m_ItemNo.c_str() ? price : goods.m_SellPrice;
            goods.m_ItemNo = item.c_str();
            if (!flag.empty()) {
                AddShelf(item, flag, isSoldOut);
            }
        }
    }
}
