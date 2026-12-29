/* Place names (core/include/port/place_names.h, GitHub #84), what is the same in both games: the places' own English
 * names, the rooms that are a place of their own, Paper Cut's own rooms, and the English name turned into the one to
 * show. Which places the game now calls something else, and how, each game answers (port/place_names_core.h; Paper
 * Cut's: port/src/common/place_names_pc.c, from a linked remake). */
#include "port/place_names.h"
#include "port/place_names_core.h"

#include <stddef.h>
#include <string.h>

/* The game's own English names of the areas whose names the Journal gives (menu_monosiri_<code>), the GameCube
 * game's words: the remake's English for the same area is compared with them, so the areas it renamed are found
 * when a remake is linked, not listed here. */
const PortPlaceName portPlaceNames[PORT_PLACE_NAMES] = {
    {"aji", "X-Naut Fortress"},  {"bom", "Fahr Outpost"},        {"dou", "Pirate's Grotto"},
    {"eki", "Riverside Station"}, {"gon", "Hooktail Castle"},     {"gor", "Rogueport"},
    {"gra", "Twilight Trail"},   {"hei", "Petal Meadows"},       {"hom", "Riverside Station"},
    {"hou", "Flurrie's House"},  {"jin", "Creepy Steeple"},      {"las", "Palace of Shadow"},
    {"moo", "The Moon"},         {"mri", "The Great Tree"},      {"muj", "Keelhaul Key"},
    {"nok", "Petalburg"},        {"pik", "Poshley Heights"},     {"rsh", "Excess Express"},
    {"sin", "Poshley Sanctum"},  {"stn", "Shhwonk Fortress"},    {"tik", "Rogueport Sewers"},
    {"tou", "Glitzville"},       {"usu", "Twilight Town"},       {"win", "Boggly Woods"},
};

/* The one name kept here, by the project owner's decision (2026-12-24): the sewers are "Rogueport Underground" without
 * a linked remake too, as 0.6.0 and 0.7.0 showed them. No other name of the remake's goes here. Only English says
 * "Sewers": the Japanese and European texts' own names already say underground, and stay (portPlaceNameMsg). */
const char portPlaceSewers[] = "Rogueport Sewers", portPlaceUnderground[] = "Rogueport Underground";

int portPlaceNameIndex(const char* area) {
    int i;
    for (i = 0; area != NULL && i < PORT_PLACE_NAMES; i++) {
        if (strncmp(area, portPlaceNames[i].code, 3) == 0 && (area[3] == '\0' || area[3] == '_')) {
            return i;
        }
    }
    return -1;
}

const char* portPlaceNameEnglish(const char* english) {
    int i;
    for (i = 0; english != NULL && i < PORT_PLACE_NAMES; i++) {
        if (strcmp(english, portPlaceNames[i].english) == 0) {
            const char* name = portPlaceNameRenamed(i);
            if (name != NULL) {
                return name;
            }
        }
    }
    if (english != NULL && strcmp(english, portPlaceSewers) == 0 && portPlaceNameUnderground()) {
        return portPlaceUnderground;
    }
    return english;
}

typedef struct RoomPlace {
    const char* map;     /* one room */
    const char* code;    /* the place it is (menu_monosiri_<code> where the game names it) */
    const char* english; /* its English name, as the US release's text has it (Paper Cut's for Bowser's Castle) */
} RoomPlace;

/* the rooms that are a place of their own inside an area (port/src/aurora/place_names_aurora.c's banner rows for
 * them, and explore_aids_pc.c's exit signs, go by these) */
static const RoomPlace kRoomPlaces[] = {
    {"hei_07", "stn", "Shhwonk Fortress"}, {"hei_08", "stn", "Shhwonk Fortress"},
    {"hei_09", "stn", "Shhwonk Fortress"}, {"hei_10", "stn", "Shhwonk Fortress"},
    {"hei_11", "stn", "Shhwonk Fortress"}, {"hei_12", "stn", "Shhwonk Fortress"},
    {"win_04", "hou", "Flurrie's House"},  {"win_05", "hou", "Flurrie's House"},
    {"pik_02", "sin", "Poshley Sanctum"},  {"pik_03", "sin", "Poshley Sanctum"},
    {"kpa_00", "kpa", "Bowser's Castle"},  {"kpa_01", "kpa", "Bowser's Castle"},
};
#define ROOM_PLACES ((int)(sizeof(kRoomPlaces) / sizeof(kRoomPlaces[0])))

const char* portPlaceRoomPlace(const char* map, const char** english) {
    int i;
    for (i = 0; map != NULL && i < ROOM_PLACES; i++) {
        if (strncmp(map, kRoomPlaces[i].map, 6) == 0 && (map[6] == '\0' || map[6] == '_')) {
            if (english != NULL) {
                *english = kRoomPlaces[i].english;
            }
            return kRoomPlaces[i].code;
        }
    }
    return NULL;
}

/* Paper Cut's own rooms stand on sewer maps ("tik_..."): their own names, never the area's */
const char* portPlaceNameOwnRoom(const char* map) {
    static const char* const kOwn[][2] = {
        {"tik_hv", "Star Haven"}, {"tik_t0", "Trophy room"}, {"tik_t1", "Screening room"}};
    int i;
    for (i = 0; map != NULL && i < (int)(sizeof(kOwn) / sizeof(kOwn[0])); i++) {
        if (strcmp(map, kOwn[i][0]) == 0) {
            return kOwn[i][1];
        }
    }
    return NULL;
}
