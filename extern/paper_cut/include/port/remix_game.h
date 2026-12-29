#ifndef PORT_REMIX_GAME_H
#define PORT_REMIX_GAME_H

/* What Remix's shared half (port/remix2.h; core/src/common/remix2_core_pc.c, core/src/aurora/remix2_text_aurora.c) asks
 * of the game it runs in, and the remix settings both halves read. */

#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

/* The settings portRemixDeclare (port/playmodes.h) declares; declared by the first call of this too */
typedef struct PortRemixSettings {
    int* enemies;      /* remix_enemies */
    int* seed;         /* remix_seed */
    int* draft;        /* remix_badge_draft */
    int* hardcoreNext; /* hardcore_next */
} PortRemixSettings;
const PortRemixSettings* portRemixSettings(void);

/* item i of the seed check's sixteen (portRemix2CheckAt) by the game's own name for it, or NULL */
enum {
    PORT_RX_MUSHROOM,
    PORT_RX_SUPER_SHROOM,
    PORT_RX_ULTRA_SHROOM,
    PORT_RX_HONEY_SYRUP,
    PORT_RX_MAPLE_SYRUP,
    PORT_RX_FIRE_FLOWER,
    PORT_RX_ICE_STORM,
    PORT_RX_THUNDER_RAGE,
    PORT_RX_BOOS_SHEET,
    PORT_RX_VOLT_SHROOM,
    PORT_RX_POW_BLOCK,
    PORT_RX_DIZZY_DIAL,
    PORT_RX_SLOW_SHROOM,
    PORT_RX_STAR_PIECE,
    PORT_RX_SHINE_SPRITE,
    PORT_RX_COIN,
    PORT_RX_CHECK_ITEMS
};
const char* portRemix2GameItemName(int i);
/* the area's foes by the game's own names, "(Goomba, Koopa Troopa)", "" none */
void portRemix2GameFoes(const char* area, char* out, size_t size);

/* the seed check's four, each one of the sixteen above */
void portRemix2CheckAt(int items[4]);
/* the card's text for area (the game's text: its title's line, then the note), 0 when it has nothing to say; page: the
 * page's line instead */
int portRemix2CardText(const char* area, char* out, size_t size, int page);
/* Remix is switched on (its Lab) */
int portRemix2Lab(void);

#ifdef __cplusplus
}
#endif

#endif
