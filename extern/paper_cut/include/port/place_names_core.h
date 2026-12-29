#ifndef PORT_PLACE_NAMES_CORE_H
#define PORT_PLACE_NAMES_CORE_H

/* The tables under port/place_names.h (core/src/common/place_names_core_pc.c), and what each game answers for them. */

#ifdef __cplusplus
extern "C" {
#endif

typedef struct PortPlaceName {
    const char* code;    /* the area's: menu_monosiri_<code> is its name in the game's text */
    const char* english; /* the GameCube game's */
} PortPlaceName;
enum { PORT_PLACE_NAMES = 24 };
extern const PortPlaceName portPlaceNames[PORT_PLACE_NAMES];
extern const char portPlaceSewers[], portPlaceUnderground[];

/* the row of an area ("gor", "gor_01"); -1 none */
int portPlaceNameIndex(const char* area);

/* --- each game's --- */

/* The name to show for the row's place in the menu's language (UTF-8) where the game calls it something else than the
 * GameCube game's English; NULL: it doesn't. */
const char* portPlaceNameRenamed(int place);
/* The sewers go by the later name, "Rogueport Underground", even with no other name known. */
int portPlaceNameUnderground(void);

#ifdef __cplusplus
}
#endif

#endif
