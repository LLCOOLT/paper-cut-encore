#ifndef PORT_MAP_EDITS_STORE_H
#define PORT_MAP_EDITS_STORE_H

/* The store of the map edits (core/src/common/map_edits_store_pc.c) for the runtime of each game, which places what a
 * room has of it (Paper Cut's: port/src/common/map_edits_pc.c). Everybody else asks port/map_edits.h. */

#include "port/map_edits.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef struct PortMapEntry {
    char source[64];
    char room[16];
    PortMapThing t;
    int serial; /* a level's thing: its index in the level's set + 1 (0: another set's) */
} PortMapEntry;

/* fn for each entry of the room (every source with NULL, or one), in order: the built-in, the mods', the editor's, the
 * room's own; a level's room while the level is on: the level's only. 1 from fn ends the walk, and is given back. */
typedef int (*PortMapEntryFn)(const PortMapEntry* e, void* user);
int portMapStoreEach(const char* source, const char* room, PortMapEntryFn fn, void* user);

/* The set of the room now (portMapEditsRoomSet's), emptied with every new room. */
void portMapStoreRoomSetClear(void);
void portMapStoreRoomSetAdd(const char* source, const char* room, const PortMapThing* thing);

/* An item or a coin of type was taken, or an enemy (PORT_MT_ENEMY) beaten: counted, and a level's (serial) stays gone
 * until the level's reset. */
void portMapStoreTaken(int type, int serial);
int portMapStoreGone(int serial);

/* What portMapEditsLastError says from now on; what NULL: nothing. */
void portMapStoreFail(const char* source, const char* what);

#ifdef __cplusplus
}
#endif

#endif
