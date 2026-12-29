/* A placed thing with nothing set, and the names of the kinds (port/include/port/map_edits.h). Nothing of the game: cut
 * out of port/src/common/map_edits_pc.c, unchanged. */
#include "port/map_edits.h"

#include <string.h>

static const char* const kTypeNames[PORT_MT_COUNT] = {
    "pipe",       "save_block", "heart_block", "jump_stand",     "block",      "badge_block", "brick",
    "hidden_block", "switch",   "sign",        "item",           "npc",        "zone",        "hide_collision",
    "hide_model", "remove_mobj", "remove_npc", "remove_item",    "exit",       "coin",        "enemy",
    "start",      "goal",       "show_collision", "show_model",  "move",       "music",       "light",
};

void portMapThingInit(PortMapThing* t, int type) {
    memset(t, 0, sizeof(*t));
    t->type = type;
    t->gswf = t->gswfOff = t->gsw = -1;
    t->setting = -1;
    t->usesGsw = -1;
    t->usesGswf = -1;
}

int portMapThingType(const char* name) {
    int i;
    for (i = 0; name != NULL && i < PORT_MT_COUNT; i++) {
        if (strcmp(kTypeNames[i], name) == 0) {
            return i;
        }
    }
    return -1;
}

const char* portMapThingTypeName(int type) {
    return type >= 0 && type < PORT_MT_COUNT ? kTypeNames[type] : "";
}

int portMapThingPlaced(int type) {
    return (type >= PORT_MT_PIPE && type <= PORT_MT_ZONE) || type == PORT_MT_COIN || type == PORT_MT_ENEMY ||
           type == PORT_MT_START || type == PORT_MT_GOAL;
}
int portMapThingHasPos(int type) {
    return portMapThingPlaced(type) || type == PORT_MT_MOVE;
}
