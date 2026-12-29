#include "brothers/brothers.h"
#include "directors_cut/directors_cut.h"
#include "items.h"

#include <stdio.h>
#include <string.h>

#include <algorithm>
#include <deque>
#include <unordered_map>

#include "encore/items.h"
#include "fs/elf_file.h"
#include "mods/patches.h"
#include "msg/manager.h"
#include "paper_cut/world_open.h"
#include "pouch/pouch.h"
#include "star_finder/star_finder.h"
#include "star_haven/haven.h"
#include "wld/btl/battle.h"
#include "wld/fld/data/item_data.h"

namespace pce {
namespace new_items {
namespace {

typedef wld::fld::data::ItemData ItemData;

const char TABLE[] = "wld::fld::data::s_Data";
// The index of items (item_data.cpp) has room for 0x400, and the game's own table fills 342.
const size_t EXTRA = 600;

/** What a new row points to. It stays where it is while the program runs: windows keep the pointers. */
struct Entry {
    std::string id, label, about, menu;
    std::vector<std::string> grants;
    std::vector<const char*> grantIds;
    ItemData* row;
};

fs::ElfFile* s_File = nullptr;
std::vector<ItemData> s_Table;  // the game's rows, the new ones, an empty one
size_t s_GameCount = 0;
size_t s_Count = 0;
std::deque<Entry> s_Entries;
std::unordered_map<std::string, Entry*> s_Finder;

/** Makes the symbol of the item table lead to `table`, so that every place that asks for it gets the longer one. */
bool RedirectTable(fs::ElfFile* file, const void* old, const void* table) {
    for (s32 i = file->m_GlobalBegin; i < file->m_GlobalEnd; i++) {
        Elf64_Sym& symbol = const_cast<Elf64_Sym&>(file->m_Symbols[i]);
        if (symbol.st_name == 0 || symbol.st_size == 0 || ELF64_ST_BIND(symbol.st_info) != STB_GLOBAL) {
            continue;
        }
        const uintptr_t section = file->m_Base + file->m_Sections[symbol.st_shndx].sh_offset;
        if (section + symbol.st_value == reinterpret_cast<uintptr_t>(old)) {
            symbol.st_value = reinterpret_cast<uintptr_t>(table) - section;
            return file->getSymbol(TABLE) == table;
        }
    }
    return false;
}

Entry* FindEntry(const std::string& id) {
    const auto found = s_Finder.find(id);
    return found != s_Finder.end() ? found->second : nullptr;
}

/** The entry with a row like that of the item `look`, whose id and texts are changed; null when there is no room. */
Entry* PutRow(const std::string& id, const std::string& look, const std::string& label) {
    const s32 like = GetGameIndex(look);
    if (like < 0) {
        return nullptr;
    }
    Entry* entry = FindEntry(id);
    if (entry == nullptr) {
        if (s_Count + 1 >= s_Table.size()) {
            return nullptr;
        }
        s_Entries.push_back(Entry());
        entry = &s_Entries.back();
        entry->id = id;
        entry->row = &s_Table[s_Count++];
        s_Finder[id] = entry;
    }
    entry->label = label;
    entry->about = label + "_ABOUT";
    *entry->row = s_Table[like];
    entry->row->id = entry->id.c_str();
    entry->row->labelName = entry->label.c_str();
    entry->row->contentsLabel = entry->about.c_str();
    entry->row->monosiriLabel = entry->about.c_str();
    // Below 0 the Journal's lists of badges and recipes leave it out, so they can be complete without the new ones.
    entry->row->kindOrder = -1;
    return entry;
}

/** Calls `use` with each badge of the game that the new badges Mario wears stand for. */
template <class Use>
void ForEachGrant(const Use& use) {
    const pouch::PouchData* pouch = pouch::g_PouchData;
    for (s32 i = 0; i < pouch::BADGE_COUNT; i++) {
        if (pouch->equipBadges[i].compare(0, sizeof(PREFIX) - 1, PREFIX) != 0) {
            continue;
        }
        if (const Entry* entry = FindEntry(pouch->equipBadges[i])) {
            for (const std::string& grant : entry->grants) {
                use(grant);
            }
        }
    }
}

}  // namespace

bool PutBadge(const Badge& badge) {
    Entry* entry = PutRow(badge.id, badge.look, badge.label);
    if (entry == nullptr) {
        return false;
    }
    entry->grants = badge.grants;
    entry->grantIds.clear();
    for (const std::string& grant : entry->grants) {
        entry->grantIds.push_back(grant.c_str());
    }
    ItemData* row = entry->row;
    if (badge.hasMenuText) {
        entry->menu = badge.label + "_MENU";
        row->monosiriLabel = entry->menu.c_str();
    }
    // Its attacks are those of the badges it stands for, found by them and not by this row.
    row->kind = wld::fld::item::ITEM_KIND_BADGE_OTHER;
    row->weapon = nullptr;
    row->needBp = static_cast<s8>(badge.bp);
    row->price = row->bargainPrice = static_cast<u16>(badge.price);
    row->tradePrice = static_cast<u16>(badge.price / 2);
    return true;
}

bool PutDish(const char* id, const char* look, const std::string& label, s32 hp, s32 fp, s32 price) {
    Entry* entry = PutRow(id, look, label);
    if (entry == nullptr) {
        return false;
    }
    ItemData* row = entry->row;
    // The recipe list is only complete with every item of the kind ITEM_KIND_USE_COOK.
    row->kind = wld::fld::item::ITEM_KIND_USE_RECOVERY;
    row->hpGain = static_cast<u8>(hp);
    row->fpGain = static_cast<u8>(fp);
    row->spGain = 0;
    row->statField = hp > 0 || fp > 0;
    row->statBattle = true;
    row->consumable = true;
    row->weapon = entry->id.c_str();
    row->price = static_cast<u16>(price);
    row->tradePrice = static_cast<u16>(price / 2 + 2);
    return true;
}

bool PutThing(const char* id, const char* look, const std::string& label, const std::string& about) {
    Entry* entry = PutRow(id, look, label);
    if (entry == nullptr) {
        return false;
    }
    entry->about = about;
    entry->row->contentsLabel = entry->row->monosiriLabel = entry->about.c_str();
    entry->row->price = entry->row->bargainPrice = 0;
    return true;
}

bool PutPartner(const char* id, const std::string& label, const std::string& about) { return PutThing(id, "ITEM_KEY_PRESENT", label, about); }

// The name is all there is to say: no text of the game explains a partner as a thing.
bool PutPartner(const char* id, const std::string& label) { return PutPartner(id, label, label); }

void Refresh() {
    if (s_File != nullptr) {
        s_File->buildLookup<ItemData>(TABLE);
        wld::fld::data::SetupData();
    }
}

s32 GetGameIndex(const std::string& id) {
    for (size_t i = 0; i < s_GameCount; i++) {
        if (id == s_Table[i].id) {
            return static_cast<s32>(i);
        }
    }
    return -1;
}

std::string GetGameId(s32 index) { return index >= 0 && static_cast<size_t>(index) < s_GameCount ? s_Table[index].id : ""; }

const ItemData* GetRow(const std::string& id) {
    if (const Entry* entry = FindEntry(id)) {
        return entry->row;
    }
    const s32 index = GetGameIndex(id);
    return index >= 0 ? &s_Table[index] : nullptr;
}

std::u16string GetName(const std::string& id) {
    const ItemData* row = GetRow(id);
    if (row == nullptr || row->labelName == nullptr) {
        return u"";
    }
    // Without the tags that a name of the game can begin with.
    u16 name[0x100] = {};
    msg::g_Manager->copyLabelText(name, sizeof(name), row->labelName, false, false, false);
    return msg::AsChar16(name);
}

std::u16string GetNames(const std::vector<std::string>& ids, const char16_t* between) {
    std::u16string names;
    for (const std::string& id : ids) {
        names += (names.empty() ? u"" : between) + GetName(id);
    }
    return names;
}

bool IsUsable(const std::string& id) {
    const ItemData* row = GetGameIndex(id) >= 0 ? GetRow(id) : nullptr;
    // Triple Dip can't be got, and the emblems and Nostalgic Tunes change what is seen and heard by their own names.
    return row != nullptr && row->kind >= wld::fld::item::ITEM_KIND_BADGE_JUMP && row->kind <= wld::fld::item::ITEM_KIND_BADGE_OTHER &&
           id != "ITEM_BADGE_3KAI_ITEM" && id != "ITEM_BADGE_MUSIC_CHANGE" && id.compare(0, 24, "ITEM_BADGE_SUPER_EMBLEM_") != 0;
}

s32 GetBp(const std::vector<std::string>& grants) {
    s32 bp = 1 - static_cast<s32>(grants.size());
    for (const std::string& grant : grants) {
        const ItemData* row = GetRow(grant);
        bp += row != nullptr ? row->needBp : 0;
    }
    return std::max(bp, 1);
}

s32 GetPrice(s32 bp) { return std::min(20 + 15 * bp, 990); }

}  // namespace new_items
}  // namespace pce

using namespace pce::new_items;

void pce_AddItems(fs::ElfFile* file) {
    const ItemData* old = static_cast<const ItemData*>(file->getSymbol(TABLE));
    if (old == nullptr || (!s_Table.empty() && old == s_Table.data())) {
        return;
    }
    s_File = file;
    s_Finder.clear();
    s_GameCount = 0;
    while (old[s_GameCount].id != nullptr) {
        s_GameCount++;
    }
    s_Count = s_GameCount;
    // Rows of an earlier table may still be shown somewhere: it is never freed.
    static std::deque<std::vector<ItemData>> s_OldTables;
    s_OldTables.push_back(std::move(s_Table));
    s_Table.assign(s_GameCount + EXTRA + 1, ItemData());
    std::copy(old, old + s_GameCount, s_Table.begin());
    if (!RedirectTable(file, old, s_Table.data())) {
        fprintf(stderr, "[new_items] the item table can't be made longer\n");
        s_Table.clear();
        s_File = nullptr;
        s_Count = s_GameCount = 0;
        return;
    }
    pce::mods::MoveTable(old, s_GameCount * sizeof(ItemData), s_Table.data());
    AddBadges();
    pce::directors_cut::AddBadges();
    AddDishes();
    pce::star_finder::AddBadge();
    pce::paper_cut::AddPartnerItems();
}

bool pce_IsNewItem(s32 index) { return s_GameCount != 0 && static_cast<size_t>(index) >= s_GameCount; }

void pce_PouchLoaded() {
    RestoreFolded();
    pce::star_haven::CheckFile();
}

s32 pce_GetBadgeGrants(const char* id, const char* const** grants) {
    const Entry* entry = strncmp(id, PREFIX, sizeof(PREFIX) - 1) == 0 ? FindEntry(id) : nullptr;
    *grants = entry != nullptr ? entry->grantIds.data() : nullptr;
    return entry != nullptr ? static_cast<s32>(entry->grantIds.size()) : 0;
}

s32 pce_CountGrantedBadges(const char* id) {
    s32 count = 0;
    ForEachGrant([&](const std::string& grant) { count += grant == id; });
    return pce::brothers::CountMoveBadge(id, count);
}

bool pce_HasGrantedKind(s32 kind) {
    bool found = false;
    ForEachGrant([&](const std::string& grant) {
        const ItemData* row = GetRow(grant);
        found = found || (row != nullptr && row->kind == kind);
    });
    return found;
}

u32 pce_GetGrantedBattleFlags() {
    static const struct {
        const char* id;
        u32 flag;
    } FLAGS[] = {
        {"ITEM_BADGE_QUICK_CHANGE", wld::btl::BATTLE_BADGE_QUICK_CHANGE},
        {"ITEM_BADGE_HP_MIERU", wld::btl::BATTLE_BADGE_HP_MIERU},
        {"ITEM_BADGE_TIMING_OSHIEERU", wld::btl::BATTLE_BADGE_TIMING_OSHIEERU},
        {"ITEM_BADGE_HEART_DERU", wld::btl::BATTLE_BADGE_HEART_DERU},
        {"ITEM_BADGE_FLOWER_DERU", wld::btl::BATTLE_BADGE_FLOWER_DERU},
        {"ITEM_BADGE_COIN_COIN", wld::btl::BATTLE_BADGE_COIN_COIN},
        {"ITEM_BADGE_PIKKYORO_R", wld::btl::BATTLE_BADGE_PIKKYORO_R},
        {"ITEM_BADGE_PIKKYORO_B", wld::btl::BATTLE_BADGE_PIKKYORO_B},
        {"ITEM_BADGE_PIKKYORO_G", wld::btl::BATTLE_BADGE_PIKKYORO_G},
        {"ITEM_BADGE_PIKKYORO_Y", wld::btl::BATTLE_BADGE_PIKKYORO_Y},
        {"ITEM_BADGE_PIKKYORO_P", wld::btl::BATTLE_BADGE_PIKKYORO_P},
    };
    u32 flags = 0;
    ForEachGrant([&](const std::string& grant) {
        for (const auto& entry : FLAGS) {
            flags |= grant == entry.id ? entry.flag : 0;
        }
    });
    return flags;
}

bool pce_CanWearBadge(const char* id) { return CanWearFolded(id); }
