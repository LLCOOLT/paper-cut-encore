/* Daily shop specials (core/include/port/postgame.h): the shops, the rare items and the day's draw, the same for both
 * games and for everyone that day (port/date_seed.h, UTC). Putting the special on its shelf, and what an item usually
 * costs, are each game's (port/daily_shop.h; Paper Cut's: port/src/aurora/daily_shop_aurora.c). */
#include "port/daily_shop.h"
#include "port/date_seed.h"
#include "port/postgame.h"

#include <stddef.h>
#include <string.h>

/* the shops' rooms (Rogueport, Petalburg, Glitzville, Twilight Town, Fahr Outpost) */
static const struct {
    const char* map;
} kShops[PORT_DAILY_SHOPS] = {
    {"gor_01"}, {"nok_00"}, {"tou_01"}, {"usu_01"}, {"bom_02"},
};

/* the rare items a special is drawn from: the late game's (the GameCube game's item ids) */
static const short kRare[] = {
    0x96, /* Ultra shroom */
    0x97, /* Life shroom */
    0x9C, /* Jammin jelly */
    0x9B, /* Maple syrup */
    0x82, /* Shooting star */
    0x81, /* Thunder rage */
    0x85, /* Earth quake */
    0x88, /* Repel cape */
    0x86, /* Boos sheet */
    0x8C, /* Stopwatch */
    0x8E, /* Power punch */
    0x8F, /* Courage shell */
    0x93, /* Mr softener */
    0xA1, /* Point swap */
    0xA2, /* Fright mask */
};
#define RARE ((int)(sizeof(kRare) / sizeof(kRare[0])))

int portDailyShopOf(const char* map) {
    int i;
    for (i = 0; map != NULL && i < PORT_DAILY_SHOPS; i++) {
        if (strncmp(map, kShops[i].map, 6) == 0) {
            return i;
        }
    }
    return -1;
}

/* today's special for shop i: the item, the shelf it takes and its price (the
 * same draw on the page as in the shop) */
void portDailyShopDraw(int shop, int* item, int* slot, int* price) {
    PortSeedRand r;
    portSeedRandInit(&r, portDateSeed() + 7919u * (unsigned)(shop + 1));
    *slot = (int)portSeedRandNext(&r, PORT_DAILY_SHELVES);
    *item = kRare[portSeedRandNext(&r, RARE)];
    *price = portDailyShopUsual(*item) * 7 / 10;
    if (*price < 1) {
        *price = 1;
    }
}

int portDailyShopCount(void) {
    return PORT_DAILY_SHOPS;
}

const char* portDailyShopName(int i) {
    return i >= 0 && i < PORT_DAILY_SHOPS ? kShops[i].map : "";
}

int portDailyShopSpecial(int i, int* item, int* price, int* usual) {
    int it, slot;
    if (i < 0 || i >= PORT_DAILY_SHOPS || !portDailyShopIsOn()) {
        return 0;
    }
    portDailyShopDraw(i, &it, &slot, price);
    *item = it;
    *usual = portDailyShopUsual(it);
    return 1;
}
