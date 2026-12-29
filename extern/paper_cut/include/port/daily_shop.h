#ifndef PORT_DAILY_SHOP_H
#define PORT_DAILY_SHOP_H

/* The day's specials under port/postgame.h's page (core/src/aurora/daily_shop_pick_aurora.c): the draw, for the game's own shop
 * to put on its shelf, and what each game answers. Items by the GameCube game's ids. */

#ifdef __cplusplus
extern "C" {
#endif

enum { PORT_DAILY_SHOPS = 5, PORT_DAILY_SHELVES = 6 };

/* the shop of a room (by its first six letters), -1 none */
int portDailyShopOf(const char* map);
/* today's special of a shop: the item, the shelf it takes and its price */
void portDailyShopDraw(int shop, int* item, int* slot, int* price);

/* --- each game's --- */

/* the setting "daily_specials" is on */
int portDailyShopIsOn(void);
/* what the item costs elsewhere, in coins */
int portDailyShopUsual(int item);

#ifdef __cplusplus
}
#endif

#endif
