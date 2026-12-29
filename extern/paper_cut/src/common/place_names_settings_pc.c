/* The settings of the place names (port/include/port/place_names.h). Nothing of the game: cut out of
 * port/src/common/place_names_pc.c, unchanged. */
#include "port/labs.h"
#include "port/place_names.h"
#include "port/settings.h"

#include <stddef.h>

/* "area_banner_every": Off, Banner, Small sign (PORT_PLACE_ENTRY_*), PORT_PLACE_ENTRY_AUTO until the player picks
 * (never written to settings.txt: a file from before 0.7.1, where it was off, reads so too). Off while the
 * Experimental feature place_names is. */
int portAreaBannerChoice(void) {
    static int* sOn;
    if (sOn == NULL) {
        sOn = portSettingsDeclare("area_banner_every", PORT_PLACE_ENTRY_AUTO, PORT_PLACE_ENTRY_AUTO,
                                  PORT_PLACE_ENTRY_SIGN);
    }
    return sOn != NULL && portLabOn("place_names") ? *sOn : PORT_PLACE_ENTRY_OFF;
}

int portAreaBannerEvery(void) {
    return portAreaBannerChoice() == PORT_PLACE_ENTRY_BANNER;
}

int portAreaBannerMore(void) {
    static int* sOn;
    if (sOn == NULL) {
        sOn = portSettingsDeclare("area_banner_more", 1, 0, 1);
    }
    return sOn != NULL && *sOn != 0 && portLabOn("place_names");
}

/* Remake rules > Scenes and text > Remake place names (key remake_place_names, on by default): the places the remake
 * renamed go by its names, in the language played, from the player's own linked remake. Its names are read from its text
 * when asked (portRemakePlaceText), which areas it renamed found by comparing its English with the game's (kDisc).
 * Without the remake linked the game's own names stay, but for the one below. */
int portRemakePlaceNames(void) {
    static int* sOn;
    if (sOn == NULL) {
        sOn = portSettingsDeclare("remake_place_names", 1, 0, 1);
    }
    return sOn != NULL && *sOn != 0;
}
