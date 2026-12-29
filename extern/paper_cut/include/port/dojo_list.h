#ifndef PORT_DOJO_LIST_H
#define PORT_DOJO_LIST_H

/* The dojo's fighters and bosses (core/src/aurora/dojo_list_aurora.c) for the game's side, which has them fight (Paper
 * Cut's port/src/aurora/dojo_aurora.c, another game's own). */
#include "port/dojo.h"
#include "port/guard_notes.h"

#ifdef __cplusplus
extern "C" {
#endif

#define PORT_DOJO_DUMMIES 34
#define PORT_DOJO_BOSSES 16
#define PORT_DOJO_BOSS_MOVES 24

typedef struct PortDojoDummy {
    const char* tag; /* "btl_un_kuriboo" */
    const char* english;
} PortDojoDummy;
const PortDojoDummy* portDojoDummyAt(int i); /* 0 to PORT_DOJO_DUMMIES - 1 */

typedef struct PortDojoBossInfo {
    const char* english;
    short ownName; /* the game's own name for it: the names of the first so many kinds, joined; 0 it has none */
    short kinds[7]; /* the GameCube game's unit kinds, 0 ends */
} PortDojoBossInfo;
const PortDojoBossInfo* portDojoBossAt(int b); /* 0 to PORT_DOJO_BOSSES - 1 */
int portDojoBossHasKind(int b, int kind);
/* boss b's attacks seen, each once by name; their count */
int portDojoBossMoves(int b, PortGuardNote* out, int max);

/* the game's side: a name as the game's text has it (UTF-8), "" when it can't say (yet): the English is shown then */
enum {
    PORT_DOJO_NAME_DUMMY,   /* i: portDojoDummyName's */
    PORT_DOJO_NAME_PARTNER, /* i: 1 to 7 */
    PORT_DOJO_NAME_TYPE,    /* i: PORT_DOJO_* */
    PORT_DOJO_NAME_BOSS     /* i: portDojoBossName's */
};
const char* portDojoGameName(int what, int i);

#ifdef __cplusplus
}
#endif

#endif
