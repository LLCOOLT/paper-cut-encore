#ifndef PORT_BATTLEX_ITEMS_H
#define PORT_BATTLEX_ITEMS_H

/* What Paper Cut's own badges and dishes (core/src/common/battlex_items_pc.c) and the game's side of them (Paper Cut's
 * port/src/common/battlex_pc.c, another game's own) need of each other. */
#include "port/battlex.h"

#ifdef __cplusplus
extern "C" {
#endif

/* (icon: the badge whose icon it wears) */
typedef struct PortPcBadge {
    const char* name;
    const char* description;
    short grants[PORT_BADGE_GRANTS];
    short icon; /* the badge whose icon it wears */
} PortPcBadge;

extern const PortPcBadge gPortBadgeSet[PORT_BADGE_SET_COUNT];

typedef struct PortPcDish {
    const char* name;
    const char* description;
    short a, b;  /* the ingredients (either order) */
    short looks; /* the dish whose icon it has */
    unsigned char hp, fp;
    signed char atk, atkTurns, def, defTurns;
    signed char regenHp, regenFp, regenTurns;
    signed char charge, dodgyTurns, fastTurns, invisibleTurns, paybackTurns;
} PortPcDish;

extern const PortPcDish gPortDishes[PORT_DISH_COUNT];

/* the game's side: what portBadgeGrants answers for a badge that is not of the set (*grants NULL and 0: none) */
int portBadgeGrantsOther(int id, const short** grants);
/* and portItemName's and portItemDescription's for an item that is neither here nor a dish ("": none) */
const char* portItemNameOther(int id);
const char* portItemDescriptionOther(int id);

#ifdef __cplusplus
}
#endif

#endif
