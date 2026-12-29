// Several items at once in a shop, a count beside items to sell, and storage for what doesn't fit in the bag.

#include <algorithm>
#include <cstring>
#include <string>
#include <vector>

#include "encore/gifts.h"
#include "as/context.h"
#include "as/script.h"
#include "dbg/mobj_key.h"
#include "framework/kit.h"
#include "game_ui/game_ui.h"
#include "hud/hud.h"
#include "paper_cut/text_tags.h"
#include "port/discover.h"
#include "port/labs.h"
#include "port/settings.h"
#include "port/tr.h"
#include "pouch/pouch.h"
#include "shared/shared.h"
#include "shop/constants.h"
#include "shop/shop.h"
#include "sys/system.h"
#include "ui/hud/select_window.h"
#include "ui/manager.h"
#include "wld/fld/data/item_data.h"
#include "wld/fld/item/data.h"
#include "wld/fld/item/item.h"
#include "wld/fld/item/manager.h"
#include "wld/fld/item/state.h"

void pce_NoteBought(const char* id);  // specials.cpp

namespace {

using namespace pce;
using wld::fld::item::Item;
using wld::fld::item::ItemData;
using wld::fld::item::ItemHandle;

const s32 COIN_LIMIT = pouch::COIN_MAX;

/** Paper Cut's row with this key. */
bool IsOn(const char* key) {
    const int* const value = portSettingsFind(key);
    return value != nullptr && *value != 0 && portLabOn(key);
}

bool IsUseItem(const char* id) { return strncmp(id, "ITEM_USE_", 9) == 0; }

std::u16string GetName(const char* id) {
    const ItemData* data = wld::fld::data::GetItemData(id);
    return data != nullptr ? hud::GetGameText(data->labelName) : std::u16string();
}

// ---- choosing a number ----

struct Amount {
    bool isOpen = false;
    s32 price = 0;
    s32 number = 1;
};
Amount s_Amount;

/** Asks for a number from 1 to `most` in the game's list; the shop waits. Never mind and going back are 0: called off. */
void OpenAmount(const char* label, s32 most, s32 price) {
    s_Amount = Amount{true, price, 0};
    game_ui::ListPage page;
    page.isInEvent = true;
    page.title = [label] { return hud::GetText(label); };
    page.rows = [most, price] {
        std::vector<game_ui::ListRow> rows;
        for (s32 number = 1; number <= most; number++) {
            game_ui::ListRow row = {hud::ToText(number), hud::GetText("SHOPPING_COINS", {hud::ToText(number * price)})};
            row.choose = [number] {
                s_Amount.number = number;
                game_ui::CloseList();
            };
            rows.push_back(row);
        }
        game_ui::ListRow never = {paper_cut::ToGameText(portTrGame("Never mind"))};
        never.choose = [] { game_ui::CloseList(); };
        rows.push_back(never);
        return rows;
    };
    page.closed = [] { s_Amount.isOpen = false; };
    game_ui::OpenList(page);
}

s32 CountRows(const ui::hud::SelectWork& work, s32 itemId) {
    s32 count = 0;
    for (s32 i = 0; i < work.itemCount; i++) {
        count += work.items[i].itemId == itemId && (work.items[i].flags & ui::hud::ITEM_EQUIPPED) == 0;
    }
    return count;
}

// The shopkeeper's lines, by their numbers in every shop's list.
enum ShopLine { LINE_BUY = 0, LINE_SELL = 8, LINE_YES_NO = 24 };

/**
 * The deal he has offered. After a Yes to it the player says how many, before the shop's script hears of the answer: called off, it
 * hears a No, and all goes on as after that, with nothing taken or paid.
 */
struct Deal {
    s32 line = -1;           // the offer, or none
    bool isOffered = false;  // Yes and No are up
    bool isAsked = false;    // how many
    s32 number = 1;          // the answer
};
Deal s_Deal;

/** How many the deal can be for at most, and the price of one. */
s32 GetMost(s32* price) {
    pouch::PouchData& pouch = *pouch::g_PouchData;
    if (s_Deal.line == LINE_BUY) {
        const shop::ShopWork& work = shop::g_ShopWork;
        if (work.m_CurrentGoods < 0 || work.m_CurrentGoods >= static_cast<s32>(work.m_Goods.size())) {
            return 0;
        }
        const shop::GoodsInfo& goods = work.m_Goods[work.m_CurrentGoods];
        *price = goods.m_SellPrice;
        // As in Paper Cut each one gets its point, so no more than the shop has points left for.
        return goods.m_SoldOut || !IsUseItem(goods.m_ItemNo.c_str()) || pce_IsSoldOnce(goods.m_ItemNo.c_str())
                   ? 0
                   : std::min({static_cast<s32>(pouch.getEmptyHaveItemCount()), *price > 0 ? pouch.coin / *price : 99,
                               static_cast<s32>(shop::SHOP_POINT_MAX - pouch.shopPoint)});
    }
    const ui::hud::SelectWindow* const window = ui::g_Manager->m_SelectWindow;
    if (window == nullptr || window->m_Work == nullptr || window->m_Work->getKindIndex() != ui::hud::WINMGR_SELECT_SHOP_SELL) {
        return 0;
    }
    const ui::hud::SelectWork& work = *window->m_Work;
    const s32 item = work.cursor >= 0 && work.cursor < work.itemCount ? work.items[work.cursor].itemId : 0;
    const ItemData* data = item > 0 ? wld::fld::data::GetItemData(item) : nullptr;
    if (data == nullptr) {
        return 0;
    }
    *price = data->tradePrice;
    const s32 count = CountRows(work, item);
    return *price > 0 ? std::min<s32>(count, (COIN_LIMIT - pouch.coin) / *price) : count;  // (no more than the purse takes)
}

s32 s_MorePoints = 0;  // the shop's points for the items beyond the first

// ---- selling ----

enum SellStep { SELL_NONE, SELL_ERASE };
SellStep s_SellStep = SELL_NONE;
s32 s_SellItem = 0;
s32 s_SellLeft = 0;  // rows that still have to go

void StartErase(s32 row) {
    ui::g_Manager->m_SelectWindow->m_EraseIndex = row;
    ui::g_Manager->m_SelectWindow->m_EraseRequest = ui::hud::SELECT_ERASE_START;
}

// ---- storage ----

ItemHandle s_Leaving;  // the item on the ground that is in storage already

features::EachFrame s_Frame([] {
    if (s_Leaving.get() != nullptr && (sys::GetActiveSystemFlags() & sys::SYSTEM_FLAG_ITEMGET) == 0) {
        s_Leaving.get()->m_StateManager->change(wld::fld::item::ITEM_STATE_ZOMBIE);
        s_Leaving = ItemHandle();
    }
});

}  // namespace

/** For the shop's script: the shopkeeper is about to say his line `kind`. */
void pce_NoteShopLine(s32 kind) {
    if (kind == LINE_BUY || kind == LINE_SELL) {
        s_Deal = Deal();
        s_Deal.line = kind;
    } else if (kind == LINE_YES_NO) {
        s_Deal.isOffered = s_Deal.line >= 0;
    } else {
        s_Deal.line = -1;
        s_Deal.isOffered = false;
    }
}

/** For a choice that has been made, `*result`: true while the player says how many the Yes to a deal is for. Called off, `*result` becomes the No. */
bool pce_AsksHowMany(s32* result) {
    if (!s_Deal.isOffered || pouch::g_PouchData == nullptr) {
        return false;
    }
    if (!s_Deal.isAsked) {
        s32 price = 0;
        const s32 most = *result == 0 && IsOn("shop_qty") ? GetMost(&price) : 0;
        if (most < 2) {
            s_Deal.isOffered = s_Deal.isOffered && *result < 0;  // (nothing is chosen yet)
            return false;
        }
        OpenAmount(s_Deal.line == LINE_BUY ? "SHOPPING_BUY" : "SHOPPING_SELL", most, price);
        portDiscoverUsed("shop_qty");
        s_Deal.isAsked = true;
        return true;
    }
    if (s_Amount.isOpen || game_ui::IsListOpen()) {
        return true;
    }
    s_Deal.isOffered = s_Deal.isAsked = false;
    s_Deal.number = s_Amount.number;
    *result = s_Amount.number > 0 ? 0 : 1;
    return false;
}

/** For the shop, once Mario has got the first item and before he pays for it: what is beyond the first is given and paid for here. */
void pce_BuysSeveral(const char* id) {
    pouch::PouchData& pouch = *pouch::g_PouchData;
    pce_NoteBought(id);
    s_MorePoints = 0;
    for (s32 i = 1; i < s_Deal.number && pouch.coin >= 2 * s_Amount.price && pouch.getItem(id); i++) {
        pouch.coin -= s_Amount.price;
        s_MorePoints++;
    }
    s_Deal = Deal();
    pce_SoldOnce(id);
}

/** The shop's points for them; once. */
s32 pce_TakeMorePoints() {
    const s32 points = s_MorePoints;
    s_MorePoints = 0;
    return points;
}

/**
 * For the list of items to sell, as the one in row `row` is about to leave it. False: nothing special. Otherwise
 * `*isDone` says whether it is over; all rows are gone then, and all but the first are sold.
 */
bool pce_SellsSeveral(s32 row, bool isFirst, bool* isDone) {
    if (isFirst) {
        s_SellStep = SELL_NONE;
    }
    ui::hud::SelectWindow* window = ui::g_Manager->m_SelectWindow;
    const ui::hud::SelectWork& work = *window->m_Work;
    *isDone = false;
    switch (s_SellStep) {
    case SELL_NONE:
        if (s_Deal.number < 2 || work.getKindIndex() != ui::hud::WINMGR_SELECT_SHOP_SELL || row < 0 ||
            row >= work.itemCount) {
            return false;
        }
        s_SellItem = work.items[row].itemId;
        s_SellLeft = s_Deal.number - 1;
        s_Deal = Deal();
        StartErase(row);
        s_SellStep = SELL_ERASE;
        return true;
    case SELL_ERASE:
        if (window->m_EraseRequest != ui::hud::SELECT_ERASE_NONE) {
            return true;
        }
        if (s_SellLeft > 0) {
            s_SellLeft--;
            for (s32 i = 0; i < work.itemCount; i++) {
                const ItemData* data = wld::fld::data::GetItemData(s_SellItem);
                pouch::PouchData& pouch = *pouch::g_PouchData;
                if (work.items[i].itemId == s_SellItem && pouch.removeItem(data->id)) {
                    pouch.coin = static_cast<s16>(std::min<s32>(pouch.coin + data->tradePrice, COIN_LIMIT));
                    StartErase(i);
                    return true;
                }
            }
        }
        s_SellStep = SELL_NONE;
        *isDone = true;
        return true;
    }
    return false;
}

/** The name in a row of the lists of things to sell gets " x2" behind it if Mario has two. The new length is returned. */
s32 pce_AddCount(const ui::hud::SelectWindow* window, s32 row, char16_t* text, s32 length, s32 size) {
    const ui::hud::SelectWork& work = *window->m_Work;
    const s32 kind = work.getKindIndex();
    if (!IsOn("sell_helper") ||
        (kind != ui::hud::WINMGR_SELECT_SHOP_SELL && kind != ui::hud::WINMGR_SELECT_MODE_BADGESELL) ||
        (work.items[row].flags & ui::hud::ITEM_EQUIPPED) != 0) {
        return length;
    }
    const s32 count = CountRows(work, work.items[row].itemId);
    const std::u16string added = u" x" + hud::ToText(count);
    if (count < 2 || length < 0 || length + static_cast<s32>(added.size()) >= size) {
        return length;
    }
    std::copy(added.begin(), added.end(), text + length);
    text[length + added.size()] = 0;
    return length + static_cast<s32>(added.size());
}

/**
 * Mario had no room, and `dropped` is what he leaves on the ground. `source`, if there is one, is the item he came to take
 * and leaves in its place; it counts as taken then, or it would be there again the next time.
 */
void pce_StoreDropped(Item* dropped, Item* source) {
    pouch::PouchData& pouch = *pouch::g_PouchData;
    if (!IsOn("full_bag_store") || dropped == nullptr || !IsUseItem(dropped->m_Data->id) ||
        !pouch.addKeepItem(dropped->m_Data->id)) {
        return;
    }
    if (source != nullptr) {
        if (source->m_Dispos != nullptr) {
            dbg::mobj::g_CollectedManager->collect(static_cast<const dbg::mobj::CollectKey*>(source->m_Dispos));
        }
        source->runGetFuncForMobj();
    }
    s_Leaving = ItemHandle(dropped);
    portDiscoverUsed("full_bag_store");
    shared::ShowNotice(hud::GetText("SHOPPING_STORED", {GetName(dropped->m_Data->id)}));
}
