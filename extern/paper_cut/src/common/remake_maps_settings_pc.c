/* The settings of the remake's map changes (port/include/port/remake_maps.h): their keys and values. Nothing of the
 * game: cut out of port/src/common/remake_maps_pc.c, unchanged. */
#include "port/remake_maps.h"
#include "port/settings.h"

#include <stddef.h>

static const char* const kKeys[PORT_RM_COUNT] = {
    "remake_warp_pipes", "remake_shortcut_pipes", "remake_express_skip", "remake_chapter_shortcuts",
    "remake_keelhaul",   "remake_steeple_stairs", "remake_twilight",     "remake_blocks",
    "remake_ambushes",   "remake_merchants",      "remake_pipe_room",
};
static int* sOn[PORT_RM_COUNT];

int portRemakeMap(int which) {
    if (which < 0 || which >= PORT_RM_COUNT) {
        return 0;
    }
    if (sOn[which] == NULL) {
        int i;
        for (i = 0; i < PORT_RM_COUNT; i++) {
            sOn[i] = portSettingsDeclare(kKeys[i], 0, 0, i == PORT_RM_BLOCKS || i == PORT_RM_AMBUSHES ? 2 : 1);
        }
    }
    return *sOn[which];
}

const char* portRemakeMapKey(int which) {
    return which >= 0 && which < PORT_RM_COUNT ? kKeys[which] : "";
}
