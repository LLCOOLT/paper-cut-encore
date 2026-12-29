/* An area's map built from the generated tables (port/include/port/area_maps.h, area_maps_gen.c), for whichever game keeps
 * the record of what a file has seen. Cut out of port/src/common/area_maps_pc.c, which keeps that record and answers the
 * header's questions for the GameCube game. */
#include "port/area_maps.h"
#include "port/gameplus.h"
#include "port/remake_maps.h"

#include <stdio.h>
#include <string.h>

#define ROOMS_MAX 256
#define EXITS_MAX 1024

/* (a game whose portAreaMapNow is "" whenever none is played needs no answer of its own) */
__attribute__((weak)) int portAreaMapPlaying(void) {
    return portAreaMapNow()[0] != '\0';
}

int portAreaRoomFind(const char* map) {
    int i;
    if (map == NULL || map[0] == '\0') {
        return -1;
    }
    for (i = 0; i < portAreaRoomCount && i < ROOMS_MAX; i++) {
        if (strncmp(portAreaRooms[i].map, map, 6) == 0) {
            return i;
        }
    }
    return -1;
}

const char* portAreaExitTo(const PortAreaExit* e, int* toRoom) {
    const char* to = portRemakePipeLeads(portAreaRooms[e->room].map, e->hit);
    if (to != NULL) {
        *toRoom = portAreaRoomFind(to);
        return to;
    }
    *toRoom = e->toRoom >= 0 ? e->toRoom : portAreaRoomFind(e->to);
    return e->to;
}

int portAreaCount(void) {
    int i, n = 0;
    for (i = 0; i < portAreaRoomCount; i++) {
        n += i == 0 || strcmp(portAreaRooms[i].area, portAreaRooms[i - 1].area) != 0;
    }
    return n;
}

const char* portAreaAt(int i) {
    int k, n = -1;
    for (k = 0; k < portAreaRoomCount; k++) {
        if (k == 0 || strcmp(portAreaRooms[k].area, portAreaRooms[k - 1].area) != 0) {
            if (++n == i) {
                return portAreaRooms[k].area;
            }
        }
    }
    return "";
}

const char* portAreaHere(void) {
    const int r = portAreaRoomFind(portAreaMapNow());
    return r >= 0 ? portAreaRooms[r].area : "";
}

int portAreaMapsVisited(int* total) {
    int i, n = 0;
    *total = 0;
    for (i = 0; i < portAreaRoomCount && i < ROOMS_MAX; i++) {
        if (portAreaRoomShown(i)) {
            (*total)++;
            n += portAreaRoomSeen(i);
        }
    }
    return n;
}

int portAreaMapBuild(const char* area, PortAreaView* out) {
    int i, here, inGame;
    int index[ROOMS_MAX];
    memset(out, 0, sizeof(*out));
    if (area == NULL || area[0] == '\0') {
        area = portAreaHere();
    }
    if (area[0] == '\0') {
        return 0;
    }
    snprintf(out->area, sizeof(out->area), "%.3s", area);
    inGame = portAreaMapPlaying();
    here = inGame ? portAreaRoomFind(portAreaMapNow()) : -1;
    for (i = 0; i < portAreaRoomCount && i < ROOMS_MAX; i++) {
        const PortAreaRoom* r = &portAreaRooms[i];
        index[i] = -1;
        if (strcmp(r->area, out->area) != 0 || out->roomCount >= PORT_AREA_VIEW_ROOMS || !portAreaRoomShown(i)) {
            continue;
        }
        {
            PortAreaViewRoom* v = &out->rooms[out->roomCount];
            int pieces = 0, piecesTotal = 0, sprites = 0, spritesTotal = 0;
            index[i] = out->roomCount++;
            snprintf(v->map, sizeof(v->map), "%s", r->map);
            v->x = r->x;
            v->y = r->y;
            v->visited = portAreaRoomSeen(i);
            v->here = i == here;
            if (inGame) {
                portCollectiblesForMap(r->map, &pieces, &piecesTotal, &sprites, &spritesTotal);
            }
            v->pieces = piecesTotal - pieces;
            v->sprites = spritesTotal - sprites;
            out->pieces += v->pieces;
            out->sprites += v->sprites;
            out->visited += v->visited;
            out->width = r->x + 1 > out->width ? r->x + 1 : out->width;
            out->height = r->y + 1 > out->height ? r->y + 1 : out->height;
        }
    }
    for (i = 0; i < portAreaExitCount && i < EXITS_MAX && out->linkCount < PORT_AREA_VIEW_LINKS; i++) {
        const PortAreaExit* e = &portAreaExits[i];
        const int a = e->room < ROOMS_MAX ? index[e->room] : -1;
        int toRoom;
        const char* to = portAreaExitTo(e, &toRoom);
        int b, k, dup = -1;
        if (a < 0 || (toRoom >= 0 && !portAreaRoomShown(toRoom)) || portRemakePipeGone(portAreaRooms[e->room].map, e->hit)) {
            continue; /* (and a way into a room not shown: tik_06's pipe with Director's Cut off) */
        }
        if (!portAreaExitTaken(i)) {
            out->rooms[a].waysUntaken++;
        }
        b = toRoom >= 0 && toRoom < ROOMS_MAX ? index[toRoom] : -1;
        if (b == a) {
            continue;
        }
        /* one line per pair of rooms (the two ends' exits are one way through) */
        for (k = 0; k < out->linkCount; k++) {
            const PortAreaViewLink* l = &out->links[k];
            if (b >= 0 && ((l->a == a && l->b == b) || (l->a == b && l->b == a))) {
                dup = k;
                break;
            }
            if (b < 0 && l->b < 0 && l->a == a && strncmp(l->to, to, 6) == 0) {
                dup = k;
                break;
            }
        }
        if (dup >= 0) {
            out->links[dup].taken |= portAreaExitTaken(i);
            continue;
        }
        {
            PortAreaViewLink* l = &out->links[out->linkCount++];
            l->a = a;
            l->b = b;
            l->dir = e->dir;
            l->taken = portAreaExitTaken(i);
            snprintf(l->to, sizeof(l->to), "%.6s", to);
        }
    }
    {
        /* the remake's pipe room's own pipes, the open ones (port/remake_maps.h): each to another area */
        const char *from, *to;
        for (i = 0; out->linkCount < PORT_AREA_VIEW_LINKS && portRemakePipeLink(i, &from, &to); i++) {
            const int a = portAreaRoomFind(from), b = portAreaRoomFind(to);
            if (a >= 0 && index[a] >= 0) {
                PortAreaViewLink* l = &out->links[out->linkCount++];
                l->a = index[a];
                l->b = -1;
                l->dir = 0;
                l->taken = b >= 0 && portAreaRoomSeen(a) && portAreaRoomSeen(b);
                snprintf(l->to, sizeof(l->to), "%.6s", to);
            }
        }
    }
    return 1;
}
