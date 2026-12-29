// Daily shop specials: five shops each put one rare item on a shelf, a new one each day by the date in Greenwich, so that it
// is the same for everyone (Paper Cut's own page says which when Mario comes to the shop). The shelf's own item is back the next day.

#include <algorithm>
#include <cstring>
#include <ctime>
#include <iterator>
#include <string>

#include "encore/gifts.h"
#include "as/context.h"
#include "as/script.h"
#include "encore/features.h"
#include "framework/kit.h"
#include "hud/hud.h"
#include "paper_cut/world_numbers.h"
#include "port/daily_shop.h"
#include "port/postgame.h"
#include "shared/shared.h"
#include "shop/shop.h"
#include "wld/fld/data/item_data.h"
#include "wld/fld/item/data.h"

namespace {

using namespace pce;

const u32 SHELVES = 6;

const char* const SHOPS[] = {"gor_01", "nok_00", "tou_01", "usu_01", "bom_02"};

struct Special {
    const char* item;
    u32 shelf;
    s32 price, usual;
};

/** False when the item is unknown. */
bool GetSpecial(size_t shop, Special* special) {
    int item = 0, slot = 0, price = 0;
    portDailyShopDraw(static_cast<int>(shop), &item, &slot, &price);
    special->item = paper_cut::FindItem(item);
    if (special->item == nullptr) {
        return false;
    }
    special->shelf = slot;
    special->usual = portDailyShopUsual(item);
    special->price = price;
    return true;
}

std::string s_Here;       // today's special on a shelf of the shop Mario is in
int s_Bought = 0;

}  // namespace

void PutSeedGoods(shop::ShopWork* work, const char* map);  // paper_cut/world_placing.cpp

/** The shop of the map `map` has its goods, which are the first six of its list; one of them becomes the day's special. */
void pce_NoteShelves(const shop::ShopWork* work, const char* map);  // features/adventure_book/additions.cpp

void pce_PutSpecial(shop::ShopWork* work, const char* map) {
    s_Here.clear();
    PutSeedGoods(work, map);
    pce_NoteShelves(work, map);  // (as the shop has them itself: a special is for the day alone)
    if (pce_GetOption("shopping.specials") == 0) {
        return;
    }
    for (size_t i = 0; i < std::size(SHOPS); i++) {
        Special special;
        if (strcmp(map, SHOPS[i]) != 0 || !GetSpecial(i, &special)) {
            continue;
        }
        for (u32 k = 0; k < SHELVES; k++) {
            const u32 shelf = (special.shelf + k) % SHELVES;
            if (shelf >= work->m_Goods.size()) {
                continue;
            }
            shop::GoodsInfo& goods = work->m_Goods[shelf];
            // Never in the place of what the story or a collection needs, nor of something that is sold once.
            if (goods.m_SoldOut || pce_IsSoldOnce(goods.m_ItemNo.c_str()) || strncmp(goods.m_ItemNo.c_str(), "ITEM_USE_", 9) != 0) {
                continue;
            }
            goods.m_ItemNo = special.item;
            goods.m_SellPrice = special.price;
            s_Here = special.item;
            return;
        }
    }
}

/** Mario bought `id` in the shop he is in. */
void pce_NoteBought(const char* id) { s_Bought += !s_Here.empty() && s_Here == id; }

/** The specials bought since the program began (port/postgame.h). */
extern "C" int portDailySpecialsBought(void) { return s_Bought; }
