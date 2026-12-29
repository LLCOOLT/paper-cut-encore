#include "places.h"

#include <stdio.h>
#include <string.h>

#include <algorithm>
#include <map>
#include <memory>

#include "dbg/mobj_key.h"
#include "fs/elf_file.h"
#include "msg/lms.h"
#include "msg/manager.h"
#include "msg/text_writer.h"
#include "nn/fs/fs_File.h"
#include "framework/package.h"
#include "shared/places.h"
#include "tool_kit/tools.h"
#include "wld/fld/data.h"
#include "wld/fld/data/item_data.h"
#include "wld/fld/gmap/gmap.h"
#include "wld/fld/item/data.h"
#include "wld/fld/item/manager.h"
#include "wld/fld/mobj/mobj.h"
#include "wld/manager.h"
#include "wld/res/res.h"
#include "zstd/zstd.h"

namespace dbg {
namespace mobj {
std::string MakeFlagName(const std::string& map, const std::string& name);  // src/wld/fld/mobj/manager.cpp
}
}  // namespace dbg

namespace pce {
namespace randomizer {
namespace {

using wld::fld::data::DisposMobj;
using wld::fld::item::DisposData;
using wld::fld::item::ItemLotData;

/** Areas that are no part of the adventure (tests, the menus' maps), and Bowser's stages, which have items of their own. */
const char* const OTHER_AREAS[] = {"aaa", "dmo", "sys", "tst", "end", "yuu", "kpa"};

/**
 * Items on the ground that a script hands out or takes away: prizes of the crane game, things that are asked back, a
 * help after a lost battle, and one that lies at two ends of the same room.
 */
const char* const SCRIPTED_FLAGS[] = {
    "GSWF_AJI_03_UFO_PRIZE",     "GSWF_AJI_03_UFO_PRIZE2", "GSWF_STARPIECE_98",         "GSWF_AJI_13_ITEM_01",
    "GSWF_AJI_13_$$ITEM_item00_RIGHT", "GSWF_WIN_00_$$ITEM_i",   "GSWF_WIN_03_$$ITEM_i",      "GSWF_MRI_01_SUPER_KINOKO",
    "GSWF_MRI_01_FIRE_FLOWER",
};

/** Scripts keep the items they need later far below the ground. */
const f32 LOWEST = -900.0f;

const char SHINE_BLOCK[] = "シャインブロック";

/** A data module of the game that is read for the table alone; the game's own loading knows nothing of it. */
class Module {
public:
    bool load(const std::string& path) {
        nn::fs::FileHandle file;
        if (nn::fs::OpenFile(&file, path.c_str(), nn::fs::OpenMode_Read).IsFailure()) {
            return false;
        }
        s64 size = 0;
        std::vector<u8> packed;
        bool isGood = nn::fs::GetFileSize(&size, file).IsSuccess() && size > 0;
        if (isGood) {
            packed.resize(size);
            isGood = nn::fs::ReadFile(file, 0, packed.data(), packed.size()).IsSuccess();
        }
        nn::fs::CloseFile(file);
        if (!isGood) {
            return false;
        }
        const unsigned long long whole = ZSTD_getFrameContentSize(packed.data(), packed.size());
        if (whole == 0 || whole > 64 * 1024 * 1024) {  // also the numbers that stand for an error
            return false;
        }
        m_Image.reset(new (std::align_val_t(16)) u8[whole]);
        if (ZSTD_decompress(m_Image.get(), whole, packed.data(), packed.size()) != whole) {
            return false;
        }
        m_Elf.load(m_Image.get());
        return true;
    }

    template <class T>
    const T* get(const char* symbol) const {
        return static_cast<const T*>(m_Elf.getSymbol(symbol));
    }

private:
    struct Free {
        void operator()(u8* image) const { ::operator delete[](image, std::align_val_t(16)); }
    };
    std::unique_ptr<u8[], Free> m_Image;
    fs::Elf m_Elf;
};

template <class T>
const T* GetWorldData(wld::res::ResHandle& handle) {
    const wld::res::ResElf* file = handle.getAs<wld::res::ResElf>();
    return file != nullptr ? static_cast<const T*>(file->getSymbol("wld::fld::data::s_data")) : nullptr;
}

/** The one item an object's list gives, or null when there are several, or none. */
const char* GetOnlyItem(const wld::fld::mobj::MobjItemSet* sets) {
    if (sets[0].id == nullptr || sets[1].id != nullptr) {
        return nullptr;
    }
    const ItemLotData* lot = GetWorldData<ItemLotData>(g_Wld->m_FldData);
    for (; lot != nullptr && lot->name != nullptr; lot++) {
        if (strcmp(lot->name, sets[0].id) == 0) {
            return lot->entryNum == 1 ? lot->entries[0].itemId : nullptr;
        }
    }
    return nullptr;
}

bool Has(const char* text, const char* part) { return strstr(text, part) != nullptr; }

Kind GetKind(const char* object, Spot::Table table) {
    if (table == Spot::TABLE_OBJECTS) {
        return KIND_PLANT;
    }
    if (strcmp(object, SHINE_BLOCK) == 0) {
        return KIND_SHINE_BLOCK;
    }
    if (Has(object, "宝箱")) {
        return KIND_CHEST;
    }
    if (Has(object, "クルリン床")) {
        return KIND_PANEL;
    }
    return Has(object, "隠→") ? KIND_HIDDEN_BLOCK : KIND_BLOCK;
}

struct Builder {
    struct Found {
        Place place;
        Kind kind;
        std::vector<Spot> spots;
    };
    std::map<std::string, Found> found;  // by the flag
    std::vector<AnySpot> all;

    void add(const std::string& flag, const char* item, Kind kind, Spot spot, bool isHidden = false) {
        if (std::find(std::begin(SCRIPTED_FLAGS), std::end(SCRIPTED_FLAGS), flag) == std::end(SCRIPTED_FLAGS)) {
            all.push_back({spot, item, flag, isHidden});
        }
        if (isHidden) {
            return;
        }
        const unsigned pool = GetPool(item);
        if (pool == 0 || std::find(std::begin(SCRIPTED_FLAGS), std::end(SCRIPTED_FLAGS), flag) != std::end(SCRIPTED_FLAGS)) {
            return;
        }
        Found& entry = found[flag];
        if (entry.spots.empty()) {
            const bool isPit = spot.map.compare(0, 3, "jon") == 0;
            entry.place = {flag, spot.map, item, pool | (isPit ? POOL_PIT : 0)};
            entry.kind = kind;
        } else if (entry.place.item != item) {
            return;  // two things with one flag
        }
        entry.spots.push_back(spot);
    }

    void addItems(const std::string& map, const Module& module) {
        const s32* count = module.get<s32>("wld::fld::data::disposItem_num");
        const DisposData* records = module.get<DisposData>("wld::fld::data::s_disposItem");
        for (s32 i = 0; count != nullptr && records != nullptr && i < *count; i++) {
            const DisposData& record = records[i];
            if (record.item == nullptr || record.name == nullptr) {
                continue;
            }
            const std::string flag = record.getFlag != nullptr ? record.getFlag : wld::fld::item::MakeDisposGetFlag(map, record.name);
            if (flag.compare(0, 5, "GSWF_") == 0) {
                add(flag, record.item, KIND_GROUND, {map, record.name, Spot::TABLE_ITEMS, 0, false, math::Vec3(record.pos[0], record.pos[1], record.pos[2]), record.item, true},
                    record.firstInvisible || record.pos[1] < LOWEST);
            }
        }
    }

    void addObjects(const std::string& map, const Module& module, Spot::Table table) {
        const s32* count = module.get<s32>("wld::fld::data::disposMobj_num");
        const DisposMobj* records = module.get<DisposMobj>("wld::fld::data::s_disposMobj");
        for (s32 i = 0; count != nullptr && records != nullptr && i < *count; i++) {
            const DisposMobj& record = records[i];
            if (record.kind == nullptr || record.disposId == nullptr) {
                continue;
            }
            // Bushes and trees without a flag of their own give their item again and again.
            if (record.flagGroupId == nullptr ? table == Spot::TABLE_OBJECTS : strncmp(record.flagGroupId, "GSWF_", 5) != 0) {
                continue;
            }
            const bool isShineBlock = strcmp(record.kind, SHINE_BLOCK) == 0;
            const char* item = isShineBlock ? "ITEM_KEY_POWERUP" : GetOnlyItem(record.itemSets);
            if (item == nullptr) {
                continue;
            }
            const char* own = record.itemSets[0].id;
            const std::string flag = record.flagGroupId != nullptr ? record.flagGroupId : dbg::mobj::MakeFlagName(map, record.disposId);
            add(flag, item, GetKind(record.kind, table), {map, record.disposId, table, 0, isShineBlock, math::Vec3(record.pos[0], record.pos[1], record.pos[2]), own != nullptr ? own : "", own != nullptr});
        }
    }
};

Table Build() {
    Builder builder;
    std::string last;
    // Several entries of the list can stand for one map.
    std::vector<std::string> maps;
    for (const wld::fld::gmap::MapData* map = GetWorldData<wld::fld::gmap::MapData>(g_Wld->m_MapIdData); map != nullptr && map->m_Name != nullptr; map++) {
        if (map->m_MapId != nullptr) {
            maps.push_back(map->m_MapId);
        }
    }
    std::sort(maps.begin(), maps.end());
    maps.erase(std::unique(maps.begin(), maps.end()), maps.end());
    for (const std::string& map : maps) {
        if (std::any_of(std::begin(OTHER_AREAS), std::end(OTHER_AREAS), [&map](const char* area) { return map.compare(0, 3, area) == 0; })) {
            continue;
        }
        const std::string folder = "contents:/data/map/" + map + "/";
        Module items, objects, animated;
        if (items.load(folder + "data_Item.elf.zst")) {
            builder.addItems(map, items);
        }
        if (objects.load(folder + "data_Mobj.elf.zst")) {
            builder.addObjects(map, objects, Spot::TABLE_OBJECTS);
        }
        if (animated.load(folder + "data_Aobj.elf.zst")) {
            builder.addObjects(map, animated, Spot::TABLE_ANIMATED);
        }
    }

    Table table;
    table.all = std::move(builder.all);
    std::map<std::pair<std::string, Kind>, std::vector<size_t>> alike;
    for (auto& entry : builder.found) {
        const size_t place = table.places.size();
        table.places.push_back(entry.second.place);
        table.kinds.push_back(entry.second.kind);
        table.numbers.push_back(0);
        alike[{entry.second.place.map, entry.second.kind}].push_back(place);
        for (Spot& spot : entry.second.spots) {
            spot.place = place;
            table.spots.push_back(spot);
        }
    }
    for (const auto& group : alike) {
        for (size_t i = 0; group.second.size() > 1 && i < group.second.size(); i++) {
            table.numbers[group.second[i]] = static_cast<int>(i + 1);
        }
    }
    fprintf(stderr, "[randomizer] %d places in %d maps\n", static_cast<int>(table.places.size()), static_cast<int>(maps.size()));
    return table;
}

}  // namespace

const Table& GetTable() {
    static Table s_Table;
    static bool s_IsRead = false;
    // Once, also if nothing was found: it takes a while.
    if (!s_IsRead && g_Wld != nullptr && g_Wld->m_MapIdData.getAs<wld::res::ResElf>() != nullptr) {
        s_IsRead = true;
        s_Table = Build();
    }
    return s_Table;
}

unsigned GetPool(const std::string& item) {
    if (item == "ITEM_USE_STARPIECE") {
        return POOL_STAR_PIECES;
    }
    if (item == "ITEM_KEY_POWERUP") {
        return POOL_SHINE_SPRITES;
    }
    // Coins, hearts and flowers are used up as they are touched. What Bowser's stages have is of no use to Mario.
    for (const char* part : {"COIN", "MONTE", "ITEM_IMM_", "ITEM_USE_HEART", "ITEM_USE_FLOWER"}) {
        if (item.find(part) != std::string::npos && item.compare(0, 11, "ITEM_BADGE_") != 0) {
            return 0;
        }
    }
    const wld::fld::item::ItemData* data = wld::fld::item::GetData(item.c_str());
    switch (data != nullptr ? wld::fld::item::GetItemType(data) : wld::fld::item::ITEM_TYPE_NONE) {
    case wld::fld::item::ITEM_TYPE_BADGE:
        return POOL_BADGES;
    case wld::fld::item::ITEM_TYPE_POUCH:
        return POOL_ITEMS;
    default:
        return 0;
    }
}

std::string GetArea(const Place& place) { return place.map.substr(0, 3); }

std::u16string GetAreaName(const std::string& area) {
    const std::u16string own = shared::GetGameAreaName(area);
    if (!own.empty()) {
        return own;
    }
    const std::string label = "RANDOMIZER_AREA_" + features::ToCapitals(area);
    const std::u16string* text = features::FindText(label.c_str());
    return text != nullptr ? *text : features::ToWide(area);
}

std::u16string GetPlaceName(size_t place) {
    static const char* const s_Kinds[KIND_COUNT] = {"GROUND", "CHEST", "BLOCK", "HIDDEN_BLOCK", "PANEL", "PLANT", "SHINE_BLOCK"};
    const Table& table = GetTable();
    const std::string& map = table.places[place].map;
    std::u16string name = GetAreaName(map.substr(0, 3)) + features::ToWide(" " + map.substr(std::min<size_t>(4, map.size())) + ": ");
    name += tools::GetText((std::string("RANDOMIZER_KIND_") + s_Kinds[table.kinds[place]]).c_str());
    if (table.numbers[place] != 0) {
        name += features::ToWide(" " + std::to_string(table.numbers[place]));
    }
    return name;
}

std::u16string GetItemName(const std::string& item) {
    const wld::fld::item::ItemData* data = wld::fld::item::GetData(item.c_str());
    const u16* text = data != nullptr && data->labelName != nullptr ? msg::g_Manager->getText(data->labelName) : nullptr;
    if (text == nullptr) {
        return features::ToWide(item);
    }
    // In some languages a name begins with a tag for its grammar, and the tag's numbers can be 0, as the end of a text is.
    const char16_t* from = msg::AsChar16(text);
    std::u16string name;
    while (*from != u'\0') {
        if (*from == LMS_CHAR_TAG) {
            from += 4 + from[3] / sizeof(char16_t);
        } else if (*from == LMS_CHAR_TAG_END) {
            from += 3;
        } else {
            name += *from++;
        }
    }
    return name;
}

std::u16string CleanText(const std::u16string& text) {
    std::u16string clean;
    for (char16_t c : text) {
        clean += c < u' ' || c == 0x7f ? u' ' : c;
    }
    return clean;
}

}  // namespace randomizer
}  // namespace pce
