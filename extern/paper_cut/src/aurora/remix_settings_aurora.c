/* The remix settings and hardcore's (core/include/port/playmodes.h): declared once, by whoever asks first, the page or
 * the game. */
#include "port/playmodes.h"
#include "port/remix_game.h"
#include "port/settings.h"

static PortRemixSettings sSettings;

void portRemixDeclare(void) {
    if (sSettings.enemies != NULL) {
        return;
    }
    sSettings.enemies = portSettingsDeclare("remix_enemies", 0, 0, 1);
    sSettings.seed = portSettingsDeclare("remix_seed", 1, 0, 99999);
    sSettings.draft = portSettingsDeclare("remix_badge_draft", 0, 0, 1);
    sSettings.hardcoreNext = portSettingsDeclare("hardcore_next", 0, 0, 1);
}

const PortRemixSettings* portRemixSettings(void) {
    portRemixDeclare();
    return &sSettings;
}
