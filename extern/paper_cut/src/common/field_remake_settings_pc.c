/* The remake's field changes, their settings (core/include/port/field_remake.h): declared for every game that shows the
 * rows. What each does is the game's own (port/src/common/field_remake_pc.c for the GameCube's). */
#include "port/field_remake.h"
#include "port/settings.h"

#include <stddef.h>

/* the field settings: key, default, range */
static const struct {
    const char* key;
    int def, min, max;
} kSettings[] = {
    {"remake_notice_range", 0, 0, 1},
    {"remake_projectile_hurt", 0, 0, 1},
    {"remake_pipe_a", 0, 0, 1},
    {"remake_field_hammer", 0, 0, 1},
    {"remake_koops_aim", 0, 0, 1},
    {"remake_plane_steady", 0, 0, 1},
    {"remake_yoshi", 0, 0, 1},
    {"remake_guard_stance", 0, 0, 1},
};

void portFieldRemakeDeclare(void) {
    static int declared;
    size_t i;
    if (declared) {
        return;
    }
    declared = 1;
    for (i = 0; i < sizeof(kSettings) / sizeof(kSettings[0]); i++) {
        portSettingsDeclare(kSettings[i].key, kSettings[i].def, kSettings[i].min, kSettings[i].max);
    }
}
