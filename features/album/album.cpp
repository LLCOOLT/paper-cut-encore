// The album, a row of the adventure book as Paper Cut has it in the Journal: a list of every badge, item and important thing, with a hint for those that are still out there.
#include "album.h"

#include <string.h>

#include <memory>
#include <string>
#include <vector>

#include "as/string.h"
#include "explore_aids/ways.h"
#include "finds/rooms.h"
#include "framework/package.h"
#include "game_ui/game_ui.h"
#include "msg/manager.h"
#include "pages/pages.h"
#include "paper_cut/comfort_setting.h"
#include "port/qol.h"
#include "port/discover.h"
#include "pouch/pouch.h"
#include "pouch/switch.h"
#include "shared/places.h"
#include "snd/fade.h"
#include "snd/snd.h"
#include "wld/btl/data/unit_data.h"
#include "wld/fld/data/item_data.h"
#include "wld/fld/data/ui_data.h"
#include "wld/fld/item/data.h"
#include "wld/manager.h"
#include "wld/res/res.h"

namespace pce {
namespace {

using pages::Format;
using pages::GetText;
typedef wld::fld::data::ItemData ItemData;

/** A list of the album: the kinds of the items in it, from `first` to `last`. */
struct List {
    const char* label;
    s32 first, last;
};
const List LISTS[] = {
    {"ALBUM_BADGES", wld::fld::item::ITEM_KIND_BADGE_JUMP, wld::fld::item::ITEM_KIND_BADGE_OTHER},
    {"ALBUM_ITEMS", wld::fld::item::ITEM_KIND_USE_NORMAL, wld::fld::item::ITEM_KIND_USE_COOK},
    {"ALBUM_KEYS", wld::fld::item::ITEM_KIND_KEY_NORMAL, wld::fld::item::ITEM_KIND_KEY_STARSTONE},
};

/** The items of the list. Coins and the like, and items that can't be got, have no place in the game's own order. */
std::vector<const ItemData*> GetItems(const List& list) {
    std::vector<const ItemData*> items;
    for (const ItemData* item = wld::fld::data::GetItemTable(); item != nullptr && item->id != nullptr; item++) {
        if (item->kind >= list.first && item->kind <= list.last && item->kindOrder >= 0 && item->labelName != nullptr) {
            items.push_back(item);
        }
    }
    return items;
}

/** Whether the player has had the item. The game's save notes it for each. */
bool IsKnown(const ItemData* item) {
    return wld::fld::item::IsCollected(as::string(item->id)) || pouch::g_PouchData->checkItem(item->id) > 0;
}

std::u16string GetName(const ItemData* item) {
    u16 name[0x100] = {};
    msg::g_Manager->copyLabelText(name, sizeof(name), item->labelName, false, false, false);
    return msg::AsChar16(name);
}

// The game's shop lists begin with the map of the shop, the badge sellers' with a name of their own.
const struct {
    const char* start;
    const char* label;
} SHOPS[] = {
    {"gor_01_goods", "ALBUM_SHOP_ROGUEPORT"},
    {"gor_03_goods", "ALBUM_SHOP_WEST"},
    {"tik_00_goods", "ALBUM_SHOP_SEWERS"},
    {"nok_00_goods", "ALBUM_SHOP_PETALBURG"},
    {"mri_07_goods", "ALBUM_SHOP_TREE"},
    {"tou_01_goods", "ALBUM_SHOP_GLITZVILLE"},
    {"usu_01_goods", "ALBUM_SHOP_TWILIGHT"},
    {"muj_01_goods", "ALBUM_SHOP_KEELHAUL"},
    {"rsh_03_goods", "ALBUM_SHOP_EXPRESS"},
    {"bom_02_goods", "ALBUM_SHOP_FAHR"},
    {"badge_special", "ALBUM_SHOP_HOWZ"},
    {"badge_starmaniac", "ALBUM_SHOP_DAZZLE"},
    {"badge_bottakuru", "ALBUM_SHOP_CHARLIETON"},
    {"badge_bteresa", "ALBUM_SHOP_PARLOR"},
};

/** The label of the text that says who sells the item, or null. */
const char* FindShop(const char* id) {
    const auto* row = static_cast<const wld::fld::data::UIShopData*>(
        g_Wld->m_UiData.getAs<wld::res::ResElf>()->getSymbol("wld::fld::data::s_UIShopData"));
    for (; row != nullptr && (row->shop == nullptr || strcmp(row->shop, "END") != 0); row++) {
        if (row->shop == nullptr || row->item == nullptr || strcmp(row->item, id) != 0) {
            continue;
        }
        for (const auto& shop : SHOPS) {
            if (strncmp(row->shop, shop.start, strlen(shop.start)) == 0) {
                return shop.label;
            }
        }
    }
    return nullptr;
}

/** Whether an enemy may have the item with it. */
bool IsCarried(const char* id) {
    const auto& table = wld::btl::data::g_UnitItemListTable;
    for (s32 i = 0; i < table.m_Count; i++) {
        // A list ends with "nothing" that is never dropped.
        const wld::btl::data::BtlUnitItemList* item = table.m_SearchData[i].m_Data;
        for (; item != nullptr && item->itemName != nullptr && (item->dropWeight > 0 || strcmp(item->itemName, "ITEM_NULL") != 0); item++) {
            if (strcmp(item->itemName, id) == 0) {
                return true;
            }
        }
    }
    return false;
}

// Ours, in the save, with the item's id after it: the player has paid for the room it is in.
const char BOUGHT[] = "GSWF_PCE_ALBUM_HINT_";
bool IsBought(const ItemData* item) { return pouch::g_Switch->getGswf((std::string(BOUGHT) + item->id).c_str()); }

/** The room, for coins. */
void Buy(const ItemData* item) {
    const s32 price = portCoinHintPrice();
    if (pouch::g_PouchData->coin < price) {
        snd::se::Play("", "SE_SYS_Menu_NG", snd::Fade(0.0f), 0.0f, 1.0f);
        return;
    }
    pouch::g_PouchData->coin = static_cast<decltype(pouch::g_PouchData->coin)>(pouch::g_PouchData->coin - price);
    pouch::g_Switch->setGswf((std::string(BOUGHT) + item->id).c_str(), true);
}

std::u16string GetHint(const ItemData* item) {
    if (item->kind == wld::fld::item::ITEM_KIND_USE_COOK) {
        return GetText("ALBUM_HINT_COOK");
    }
    if (const char* shop = FindShop(item->id)) {
        return Format("ALBUM_HINT_SHOP", {GetText(shop)});
    }
    const std::string room = finds::FindItem(item->id);
    if (!room.empty()) {
        const std::u16string area = shared::GetGameAreaName(room);
        if (IsBought(item)) {
            const std::u16string name = explore_aids::GetRoomName(room);
            // A room without a name of its own goes by its number, as the area map has it.
            return Format("ALBUM_HINT_ROOM", {area, name.empty() || name == area ? area + features::ToWide(" " + room.substr(room.find('_') + 1)) : name});
        }
        return Format("ALBUM_HINT_AREA", {area, features::ToWide(std::to_string(portCoinHintPrice()))});
    }
    if (IsCarried(item->id)) {
        return GetText("ALBUM_HINT_ENEMY");
    }
    return GetText(item->kind <= wld::fld::item::ITEM_KIND_KEY_STARSTONE ? "ALBUM_HINT_KEY" : "ALBUM_HINT_WORLD");
}

int CountKnown(const std::vector<const ItemData*>& items) {
    int known = 0;
    for (const ItemData* item : items) {
        known += IsKnown(item);
    }
    return known;
}
std::u16string GetCount(const std::vector<const ItemData*>& items) {
    return features::ToWide(std::to_string(CountKnown(items)) + " / " + std::to_string(items.size()));
}

/** The things of one kind: a tick and its own text for one the player has had, "???" and a hint for one he hasn't. */
void OpenItems(const List& list) {
    static bool s_IsMissing;
    s_IsMissing = false;
    game_ui::ListPage page;
    page.title = [list] { return GetText(list.label); };
    // (nothing is found while the page is open, only hints are bought)
    struct Rows {
        std::vector<game_ui::ListRow> all, missing;
    };
    const auto shown = std::make_shared<Rows>();
    std::vector<game_ui::ListRow>&all = shown->all, &missing = shown->missing;
    const auto turn = [] { s_IsMissing = !s_IsMissing; };
    const std::vector<const ItemData*> items = GetItems(list);
    for (std::vector<game_ui::ListRow>* rows : {&all, &missing}) {
        rows->push_back({GetText("ALBUM_SHOW"), GetText(rows == &all ? "ALBUM_ALL" : "ALBUM_MISSING"), GetText("ALBUM_SHOW_HELP"), turn, [turn](int) { turn(); }});
    }
    for (const ItemData* item : items) {
        game_ui::ListRow row;
        if (IsKnown(item)) {
            row.name = GetName(item);
            row.help = item->contentsLabel != nullptr ? GetText(item->contentsLabel) : u"";
            row.isChecked = true;
        } else {
            row.name = GetText("ALBUM_UNKNOWN");
            row.help = GetHint(item);
            if (!finds::FindItem(item->id).empty() && FindShop(item->id) == nullptr && !IsBought(item)) {
                const size_t atAll = all.size(), atMissing = missing.size();
                row.choose = [rows = std::weak_ptr<Rows>(shown), item, atAll, atMissing] {
                    const auto open = rows.lock();
                    if (open == nullptr || IsBought(item)) {
                        return;
                    }
                    Buy(item);
                    open->all[atAll].help = open->missing[atMissing].help = GetHint(item);
                };
            }
            missing.push_back(row);
        }
        all.push_back(row);
    }
    page.rows = [shown] { return s_IsMissing ? shown->missing : shown->all; };
    game_ui::OpenList(page);
}

}  // namespace

namespace album {

bool IsOn() {
    static const paper_cut::Setting s_IsOn("album");
    return s_IsOn.IsOn();
}

void Open() {
    portDiscoverUsed("album");
    game_ui::ListPage page;
    page.title = [] { return GetText("ALBUM_TITLE"); };
    finds::FindItem("");  // so that the rooms are read by the time a list is opened
    std::vector<game_ui::ListRow> rows;
    for (const List& list : LISTS) {
        rows.push_back({GetText(list.label), GetCount(GetItems(list)), GetText("ALBUM_HELP"), [list] { OpenItems(list); }});
    }
    page.rows = [rows] { return rows; };
    game_ui::OpenList(page);
}

}  // namespace album
}  // namespace pce
