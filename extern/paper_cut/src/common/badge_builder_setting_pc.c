/* The badge builder's switch (core/include/port/badge_builder.h). The badges themselves:
 * port/src/common/badge_builder_pc.c. */
#include "port/badge_builder.h"
#include "port/labs.h"
#include "port/settings.h"

#include <stddef.h>

static int* setting(void) {
    static int* sOn;
    if (sOn == NULL) {
        sOn = portSettingsDeclare("badge_builder", 0, 0, 1);
    }
    return sOn;
}

static int settingOn(void) {
    const int* v = setting();
    return v != NULL && *v != 0 && portLabOn("badge_builder");
}

int portBadgeComboSettingOn(void) {
    return settingOn();
}
