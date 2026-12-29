#ifndef PORT_POSTGAME_AREAS_H
#define PORT_POSTGAME_AREAS_H
/* The areas a battle theme can be chosen for, by their rooms (core/src/common/postgame_areas_pc.c). */
#include "port/postgame_extra.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef struct PortPgArea {
    const char* name;     /* English */
    const char* areas[5]; /* the first letters of their rooms' names */
} PortPgArea;
extern const PortPgArea portPgAreas[PORT_PG_THEME_AREAS];

#ifdef __cplusplus
}
#endif
#endif
