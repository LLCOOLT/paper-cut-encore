/* Exploring the world (core/include/port/explore_aids.h): the seven helpers' settings. What they do is the game's half
 * (Paper Cut's: port/src/common/explore_aids_pc.c). */
#include "port/explore_aids.h"
#include "port/explore_aids_switches.h"
#include "port/settings.h"
#include <stddef.h>

static int *sLanding, *sCorner, *sSigns, *sAids, *sBeaten, *sQuick, *sQuickPart[4], *sWheel;

static void declare(void) {
    if (sLanding != NULL) {
        return;
    }
    sLanding = portSettingsDeclare("landing_marker", 1, 0, 1);
    sCorner = portSettingsDeclare("corner_map", 0, 0, 2);
    sSigns = portSettingsDeclare("signposts", 1, 0, 1);
    sAids = portSettingsDeclare("partner_aids", 1, 0, 1);
    sBeaten = portSettingsDeclare("stay_beaten", 0, 0, 1);
    sQuick = portSettingsDeclare("quick_moments", 0, 0, 1);
    sQuickPart[0] = portSettingsDeclare("quick_itemget", 1, 0, 1);
    sQuickPart[1] = portSettingsDeclare("quick_chest", 1, 0, 1);
    sQuickPart[2] = portSettingsDeclare("quick_saveblock", 1, 0, 1);
    sQuickPart[3] = portSettingsDeclare("quick_pipe", 1, 0, 1);
    sWheel = portSettingsDeclare("wheel_abilities", 1, 0, 1);
}

int portLandingMarkerOn(void) {
    declare();
    return *sLanding != 0;
}

int portCornerMapCorner(void) {
    declare();
    return *sCorner;
}

int portSignpostsOn(void) {
    declare();
    return *sSigns != 0;
}

int portPartnerAidsOn(void) {
    declare();
    return *sAids != 0;
}

int portStayBeatenOn(void) {
    declare();
    return *sBeaten != 0;
}

int portWheelAbilitiesOn(void) {
    declare();
    return *sWheel != 0;
}

int portQuickMomentOn(int moment) {
    declare();
    return *sQuick != 0 && moment >= 0 && moment < 4 && *sQuickPart[moment] != 0;
}

int portQuickMomentsOn(void) {
    declare();
    return *sQuick != 0;
}

void portExploreAidsDeclare(void) {
    declare();
}
