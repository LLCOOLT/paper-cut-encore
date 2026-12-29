// More in the game's own texts: how often an enemy was defeated in the Tattle Log, and where an item is sold in its
// explanation.
#include <string.h>

#include <set>

#include "book.h"
#include "encore/features.h"
#include "encore/tools.h"
#include "tool_kit/tools.h"
#include "mode_kit/kit.h"
#include "paper_cut/linked_enemies.h"
#include "pouch/pouch.h"
#include "pouch/switch.h"
#include "shop/shop.h"
#include "ui/hud/monosiri.h"
#include "wld/btl/battle.h"
#include "wld/btl/constants.h"
#include "wld/btl/data/unit_data.h"
#include "wld/btl/unit/btlunit.h"
#include "wld/fld/data/item_data.h"
#include "wld/fld/data/ui_data.h"
#include "wld/fld/item/data.h"
#include "wld/manager.h"
#include "wld/res/res.h"

namespace pce {
namespace adventure_book {
namespace {

using modes::FormatLabel;
using modes::GetText;

// ---- Defeat counts ----

/** The word of the save with the number of defeated enemies of a kind. */
std::string GetDefeatWord(const std::string& kind) { return "GSW_PCE_DEFEATED_" + kind; }

/** Each foe as it falls: also one that came during the fight, and in a fight that Mario flees or loses. */
void CountDefeats() {
    static std::string s_Standing[wld::btl::UNIT_MAX];  // the kinds of those that stood in the last frame
    const bool isCounting = pce_GetOption("adventure_book.defeats") != 0 && IsOwnFile() && tools::IsInBattle() && pouch::g_Switch != nullptr;
    for (s32 i = 0; i < wld::btl::UNIT_MAX; i++) {
        const wld::btl::unit::BTLUNIT* const unit = isCounting ? wld::btl::g_BattleWork->m_Units[i] : nullptr;
        const bool isFoe = unit != nullptr && unit->m_Belong == wld::btl::unit::BTL_BELONG_MONSTER;
        if (isFoe && unit->m_Hp <= 0 && s_Standing[i] == unit->m_Kind) {
            // (one of a linked game's counts for its page there, not for the enemy whose place it has)
            const std::string page = linked::GetPageOf(unit);
            const std::string word = GetDefeatWord(page.empty() ? unit->m_Kind : page);
            pouch::g_Switch->setGsw(word.c_str(), pouch::g_Switch->getGsw(word.c_str()) + 1);
        }
        s_Standing[i] = isFoe && unit->m_Hp > 0 ? unit->m_Kind : "";
    }
}
features::EachFrame s_CountDefeats(CountDefeats);

const int LOG_LINES = 6;  // the window under the log's page; the longest of the game's texts fill it

void UpdateDefeats() {
    static Additions s_Additions;
    static bool s_IsOn = false;
    const bool isOn = pce_GetOption("adventure_book.defeats") != 0 && IsOwnFile();
    if (!isOn) {
        if (s_IsOn) {
            s_Additions.clear();
        }
        s_IsOn = false;
        return;
    }
    const wld::res::ResElf* data = wld::btl::data::g_EnemyDataRes.getAs<wld::res::ResElf>();
    if (data == nullptr || data->m_File == nullptr) {
        return;
    }
    s_IsOn = true;
    const auto* enemies = static_cast<const ui::hud::MonosiriData*>(data->getSymbol("wld::btl::data::s_Data"));
    const s32* countPtr = static_cast<const s32*>(data->getSymbol("wld::btl::data::s_DataNum"));
    if (enemies == nullptr || countPtr == nullptr || pouch::g_Switch == nullptr) {
        return;
    }
    const s32 count = *countPtr;
    for (s32 i = 0; i < count; i++) {
        if (enemies[i].logText != nullptr && enemies[i].kind != nullptr) {
            const s32 defeated = pouch::g_Switch->getGsw(GetDefeatWord(enemies[i].kind).c_str());
            s_Additions.put(enemies[i].logText, "\n" + FormatLabel("ADVENTURE_BOOK_DEFEATED", {std::to_string(defeated)}), LOG_LINES);
        }
    }
}

// ---- Where sold ----

/** The game's shop lists: how their names begin, the map of the shop, and how our texts call it. */
const struct Shop {
    const char* start;
    const char* map;
    const char* label;
} SHOPS[] = {
    {"gor_01_goods", "gor_01", "ADVENTURE_BOOK_SHOP_ROGUEPORT"}, {"gor_03_goods", "gor_03", "ADVENTURE_BOOK_SHOP_WEST"},
    {"tik_00_goods", "tik_00", "ADVENTURE_BOOK_SHOP_SEWERS"},    {"nok_00_goods", "nok_00", "ADVENTURE_BOOK_SHOP_PETALBURG"},
    {"mri_07_goods", "mri_07", "ADVENTURE_BOOK_SHOP_TREE"},      {"tou_01_goods", "tou_01", "ADVENTURE_BOOK_SHOP_GLITZVILLE"},
    {"usu_01_goods", "usu_01", "ADVENTURE_BOOK_SHOP_TWILIGHT"},  {"muj_01_goods", "muj_01", "ADVENTURE_BOOK_SHOP_KEELHAUL"},
    {"rsh_03_goods", "rsh_03", "ADVENTURE_BOOK_SHOP_EXPRESS"},   {"bom_02_goods", "bom_02", "ADVENTURE_BOOK_SHOP_FAHR"},
    {"badge_special", "gor_01", "ADVENTURE_BOOK_SHOP_HOWZ"},     {"badge_starmaniac", "tik_00", "ADVENTURE_BOOK_SHOP_DAZZLE"},
    {"badge_bottakuru", "gor_01", "ADVENTURE_BOOK_SHOP_CHARLIETON"}, {"badge_bteresa", "gor_03", "ADVENTURE_BOOK_SHOP_PARLOR"},
};
enum Sold { SOLD_OFF, SOLD_VISITED, SOLD_EVERY };

/** The flag of the save that says that Mario has been on the shop's map. */
std::string GetVisitFlag(const char* map) { return std::string("GSWF_PCE_SHOP_") + map; }

/** The word of the save for a place on a shop's shelves as Mario last saw them: the item's number in the game's list, then its price. */
std::string GetShelfWord(const char* map, size_t place) { return std::string("GSW_PCE_SHELF_") + map + "_" + std::to_string(place); }
const s32 PRICES = 10000;
const size_t SHELVES = 12;

/** The number of an item in the game's list, from 1 on; 0: there is none of that name. */
s32 GetItemNumber(const char* id) {
    s32 number = 1;
    for (const auto* item = wld::fld::data::GetItemTable(); item != nullptr && item->id != nullptr; item++, number++) {
        if (strcmp(item->id, id) == 0) {
            return number;
        }
    }
    return 0;
}

/** What the item cost in the shop when Mario last saw it, -1: it wasn't there. */
s32 GetPriceSeen(const char* map, const char* item) {
    const s32 number = GetItemNumber(item);
    for (size_t i = 0; i < SHELVES; i++) {
        const s32 shelf = pouch::g_Switch->getGsw(GetShelfWord(map, i).c_str());
        if (shelf > 0 && shelf / PRICES == number) {
            return shelf % PRICES;
        }
    }
    return -1;
}

/** Whether it is known what stood there: the shelves change with the story and a seed, and the game's list has all of them. */
bool IsShelfSeen(const char* map) { return pouch::g_Switch->getGsw(GetShelfWord(map, 0).c_str()) > 0; }

/** The shops that have the item, with their prices; three at most, or the explanation gets too long. */
std::string GetSellers(const char* item, bool isEvery) {
    wld::res::ResElf* uiElf = g_Wld != nullptr ? g_Wld->m_UiData.getAs<wld::res::ResElf>() : nullptr;
    const auto* row = uiElf != nullptr ? static_cast<const wld::fld::data::UIShopData*>(
                                             uiElf->getSymbol("wld::fld::data::s_UIShopData"))
                                       : nullptr;
    if (pouch::g_Switch == nullptr) {
        return "";
    }
    const size_t MOST = 3;
    std::set<const Shop*> found;
    std::string sellers;
    for (const Shop& shop : SHOPS) {
        if (strstr(shop.start, "_goods") == nullptr || !IsShelfSeen(shop.map)) {
            continue;
        }
        const s32 price = GetPriceSeen(shop.map, item);
        if (price >= 0 && sellers.size() < 90) {
            sellers += (sellers.empty() ? "" : ", ") + GetText(shop.label) + (price > 0 ? " " + std::to_string(price) : "");
        }
        found.insert(&shop);  // (what its lists say doesn't count any more)
    }
    const size_t limit = found.size() + (sellers.empty() ? MOST : 1);
    for (; row != nullptr && (row->shop == nullptr || strcmp(row->shop, "END") != 0) && found.size() < limit; row++) {
        if (row->shop == nullptr || row->item == nullptr || strcmp(row->item, item) != 0) {
            continue;
        }
        for (const Shop& shop : SHOPS) {
            if (strncmp(row->shop, shop.start, strlen(shop.start)) == 0 &&
                (isEvery || pouch::g_Switch->getGswf(GetVisitFlag(shop.map).c_str())) && found.insert(&shop).second) {
                sellers += (sellers.empty() ? "" : ", ") + GetText(shop.label);
                sellers += row->price > 0 ? " " + std::to_string(row->price) : "";
            }
        }
    }
    return sellers;
}

void UpdateSold() {
    static Additions s_Additions;
    static s32 s_Shown = SOLD_OFF;
    static std::string s_Map;
    // Taken away outside of a game too: the next file may have been in other shops.
    const s32 choice = features::IsInGame() && IsOwnFile() ? pce_GetOption("adventure_book.sold") : static_cast<s32>(SOLD_OFF);
    const std::string map = pouch::g_PouchData != nullptr ? pouch::g_PouchData->mapName : "";
    if (choice == s_Shown && (choice == SOLD_OFF || map == s_Map)) {
        return;
    }
    if (choice != s_Shown) {
        s_Additions.clear();
    }
    s_Shown = choice;
    s_Map = map;
    if (choice == SOLD_OFF || g_Wld == nullptr || g_Wld->m_UiData.getAs<wld::res::ResElf>() == nullptr ||
        pouch::g_Switch == nullptr) {
        return;
    }
    for (const Shop& shop : SHOPS) {
        if (map == shop.map) {
            pouch::g_Switch->setGswf(GetVisitFlag(shop.map).c_str(), true);
        }
    }
    for (const auto* item = wld::fld::data::GetItemTable(); item != nullptr && item->id != nullptr; item++) {
        if (item->contentsLabel == nullptr || (item->labelName != nullptr && strcmp(item->contentsLabel, item->labelName) == 0)) {
            continue;  // (also a thing that is described by its name alone: the line would stand in its name)
        }
        const std::string sellers = GetSellers(item->id, choice == SOLD_EVERY);
        if (!sellers.empty()) {
            s_Additions.put(item->contentsLabel, "\n" + FormatLabel("ADVENTURE_BOOK_SOLD_AT", {sellers}));
        }
    }
}

void Update() {
    static int s_Frames = 0;
    if (++s_Frames % 30 == 0) {
        if (features::IsInGame()) {
            UpdateDefeats();
        }
        UpdateSold();
    }
}
features::EachFrame s_Update(Update);

}  // namespace
}  // namespace adventure_book
}  // namespace pce

/** Mario comes to a shop: what stands on its shelves now is what the item's explanation tells from here on. */
void pce_NoteShelves(const shop::ShopWork* work, const char* map) {
    using namespace pce::adventure_book;
    if (pouch::g_Switch == nullptr || map == nullptr || !IsOwnFile()) {
        return;
    }
    size_t place = 0;
    for (u32 i = 0; i < work->m_Goods.size() && place < SHELVES; i++) {
        const auto& goods = work->m_Goods[i];
        const s32 number = GetItemNumber(goods.m_ItemNo.c_str());
        if (number > 0 && !goods.m_SoldOut) {
            pouch::g_Switch->setGsw(GetShelfWord(map, place++).c_str(), number * PRICES + goods.m_SellPrice);
        }
    }
    for (; place < SHELVES; place++) {
        const std::string word = GetShelfWord(map, place);
        if (pouch::g_Switch->getGsw(word.c_str()) != 0) {
            pouch::g_Switch->setGsw(word.c_str(), 0);
        }
    }
}
