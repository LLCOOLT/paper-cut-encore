// What Paper Cut's page of the daily shop specials asks of the game (port/daily_shop.h, port/postgame.h). The shops, the
// items and the day's draw are Paper Cut's own (daily_shop_pc.c); this says what an item costs here, whether the
// specials are on and at which shop Mario is.
#include <algorithm>
#include <string>

#include "encore/features.h"
#include "framework/kit.h"
#include "port/daily_shop.h"
#include "port/postgame.h"
#include "travel/travel.h"
#include "wld/fld/item/data.h"
#include "world_numbers.h"

namespace {

const int NO_PRICE = 10;  // what Paper Cut takes for an item that costs nothing anywhere

/** Asked before the program has begun, an option would read the settings too early (practice.cpp). */
bool s_HasOptions = false;
pce::features::EachFrame s_Frame([] { s_HasOptions = true; });

}  // namespace

extern "C" {

int portDailyShopIsOn(void) { return s_HasOptions && pce_GetOption("shopping.specials") != 0 ? 1 : 0; }

int portDailyShopUsual(int item) {
    const char* const name = pce::paper_cut::FindItem(item);
    const wld::fld::item::ItemData* const data = name != nullptr ? wld::fld::item::GetData(name) : nullptr;
    // (what Mario gets for one, twice, where the game has no price)
    const int price = data == nullptr ? 0 : data->price > 0 ? data->price : data->tradePrice * 2;
    return price > 0 ? price : NO_PRICE;
}

int portDailyShopHere(void) {
    if (!pce::features::IsInGame() || !portDailyShopIsOn()) {
        return -1;
    }
    return portDailyShopOf(pce::travel::GetRoom().c_str());
}

}  // extern "C"
