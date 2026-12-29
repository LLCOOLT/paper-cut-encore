/* The areas a battle theme can be chosen for (core/include/port/postgame_extra.h). */
#include "port/postgame_areas.h"

const PortPgArea portPgAreas[PORT_PG_THEME_AREAS] = {
    {"Rogueport and its underground", {"gor", "tik", "aaa"}},
    {"Petal Meadows and Hooktail Castle", {"hei", "nok", "gon"}},
    {"Boggly Woods and the Great Tree", {"win", "mri"}},
    {"Glitzville", {"tou"}},
    {"Twilight Town and Creepy Steeple", {"usu", "gra", "jin"}},
    {"Keelhaul Key and Pirate's Grotto", {"muj", "dou"}},
    {"The Excess Express, Riverside and Poshley Heights", {"rsh", "eki", "hom", "pik"}},
    {"Fahr Outpost, the moon and the X-Naut Fortress", {"bom", "moo", "aji"}},
    {"The Palace of Shadow", {"las"}},
    {"The Pit of 100 Trials", {"jon"}},
};

const char* portPgThemeAreaName(int area) {
    return area >= 0 && area < PORT_PG_THEME_AREAS ? portPgAreas[area].name : "";
}
