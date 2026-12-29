/* The turn order's setting (port/include/port/battle_order.h). Nothing of the game: cut out of
 * port/src/common/battle_order_pc.c, unchanged. */
#include "port/battle_order.h"
#include "port/settings.h"

#include <stddef.h>

int* portBattleOrderSetting(void) {
    static int* sValue;
    if (sValue == NULL) {
        sValue = portSettingsFind("battle_order");
        if (sValue == NULL) {
            sValue = portSettingsDeclare("battle_order", 0, 0, 2);
        }
    }
    return sValue;
}
