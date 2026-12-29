/* The colours that tell the players apart, in every game (port/players.h). */
#include "port/players.h"
#include "port/settings.h"
#include <stddef.h>

/* --- the players' colours (core/include/port/players.h) ---
 * Standard keeps 1P's red and moves 2P to 4P apart. The first palette (2P 6CC8FF, 3P 7CE06C, 4P FFD850)
 * had 3P and 4P 4.5 apart (CIEDE2000) for protanopia, 9.3 for deuteranopia (1P and 3P 8.0) and 2P and 3P
 * 9.6 for tritanopia (Machado 2009's simulations, full strength). Standard now: its closest pair 17.6
 * (deuteranopia, 1P-4P); High contrast: every pair 24 or more for all three. */
static const unsigned kColourSets[2][PORT_PLAYERS_MAX] = {
    {0xFF7060FFu, 0x54A5FFFFu, 0x97FDC8FFu, 0xFADA11FFu}, /* Standard */
    {0xED4E12FFu, 0x1388E8FFu, 0x47FAD6FFu, 0xFCF31DFFu}, /* High contrast */
};

unsigned portPlayerColour(int player) {
    static int* sSet;
    if (sSet == NULL) {
        sSet = portSettingsDeclare("player_colours", 0, 0, 1);
    }
    return kColourSets[sSet != NULL && *sSet == 1 ? 1 : 0][player & 3];
}
