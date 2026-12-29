/* The second screen's snapshot as text, for a presenter that has its own drawing (Android's panels, TtydCompanion.java):
 * one line for each thing, its fields apart by tabs (core/include/port/companion.h). Each game fills the snapshot. */
#include "port/companion.h"
#include <stdio.h>
#include <string.h>

/* a text field without the separators (tabs, line ends; a line end in the
 * Tattle text becomes 0x1F) */
static int field(char* out, int size, const char* text) {
    int n = 0;
    for (; *text != '\0' && n < size - 1; text++) {
        const char c = *text;
        out[n++] = c == '\t' ? ' ' : c == '\n' ? '\x1F' : c;
    }
    out[n] = '\0';
    return n;
}

int portCompanionText(char* out, int size) {
    static PortCompanionSnapshot s;
    char a[PORT_COMPANION_TEXT], b[PORT_COMPANION_TEXT];
    int n = 0, i;
#define PUT(...)                                                                \
    do {                                                                        \
        if (n < size) {                                                         \
            const int k = snprintf(out + n, (size_t)(size - n), __VA_ARGS__); \
            n += k > 0 ? k : 0;                                                 \
        }                                                                       \
    } while (0)
    portCompanionCopy(&s);
    PUT("scene\t%d\t%d\t%u\n", s.scene, s.fieldReady, s.serial);
    PUT("stats\t%d\t%d\t%d\t%d\t%d\t%d\t%d\t%d\t%d\t%d\t%d\t%d\n", s.level, s.starPoints, s.coins, s.starPieces,
        s.shineSprites, s.fp, s.maxFp, s.bp, s.maxBp, s.sp, s.maxSp, s.crystalStars);
    field(a, sizeof(a), s.coinName);
    field(b, sizeof(b), s.pieceName);
    PUT("names\t%s\t%s\t", a, b);
    field(a, sizeof(a), s.spriteName);
    PUT("%s\n", a);
    for (i = 0; i < 7; i++) {
        field(a, sizeof(a), s.crystalNames[i]);
        PUT("crystal\t%s\n", a);
    }
    for (i = 0; i < s.memberCount; i++) {
        const PortCompanionMember* m = &s.members[i];
        field(a, sizeof(a), m->name);
        PUT("member\t%d\t%d\t%d\t%d\t%d\t%s\n", m->id, m->hp, m->maxHp, m->rank, m->out, a);
    }
    for (i = 0; i < s.itemCount; i++) {
        const PortCompanionItem* it = &s.items[i];
        field(a, sizeof(a), it->name);
        PUT("item\t%d\t%d\t%d\t%d\t%d\t%s\n", i, it->id, it->hp, it->fp, it->usable, a);
    }
    PUT("badges\t%d\n", s.badgeTotal);
    for (i = 0; i < s.badgeCount; i++) {
        field(a, sizeof(a), s.badges[i].name);
        PUT("badge\t%d\t%d\t%s\n", s.badges[i].count, s.badges[i].bp, a);
    }
    field(a, sizeof(a), s.area);
    field(b, sizeof(b), s.hint);
    PUT("map\t%s\t%s\t%s\n", s.map, a, b);
    PUT("collect\t%d\t%d\t%d\t%d\n", s.pieces, s.piecesTotal, s.sprites, s.spritesTotal);
    PUT("box\t%.1f\t%.1f\t%.1f\t%.1f\n", s.boxMin[0], s.boxMin[1], s.boxMax[0], s.boxMax[1]);
    for (i = 0; i < s.dotCount; i++) {
        PUT("dot\t%d\t%.1f\t%.1f\n", s.dots[i].kind, s.dots[i].x, s.dots[i].z);
    }
    /* the area's map: its grid, then each room and each way */
    PUT("areamap\t%d\t%d\t%d\t%d\t%d\n", s.areaMap.width, s.areaMap.height, s.areaMap.visited, s.areaMap.pieces,
        s.areaMap.sprites);
    for (i = 0; i < s.areaMap.roomCount; i++) {
        const PortAreaViewRoom* r = &s.areaMap.rooms[i];
        PUT("room\t%s\t%d\t%d\t%d\t%d\t%d\t%d\t%d\n", r->map, r->x, r->y, r->visited, r->here, r->pieces, r->sprites,
            r->waysUntaken);
    }
    for (i = 0; i < s.areaMap.linkCount; i++) {
        const PortAreaViewLink* l = &s.areaMap.links[i];
        PUT("link\t%d\t%d\t%d\t%d\t%s\n", l->a, l->b, l->dir, l->taken, l->to[0] != '\0' ? l->to : "-");
    }
    PUT("turn\t%d\n", s.turn);
    for (i = 0; i < s.enemyCount; i++) {
        const PortCompanionEnemy* e = &s.enemies[i];
        field(a, sizeof(a), e->name);
        field(b, sizeof(b), e->text);
        PUT("enemy\t%d\t%d\t%d\t%d\t%d\t%d\t%s\t%s\n", e->known, e->hpShown, e->hp, e->maxHp, e->defense, e->acting, a,
            b);
    }
    for (i = 0; i < s.orderCount; i++) {
        field(a, sizeof(a), s.order[i]);
        PUT("order\t%d\t%s\n", i == s.orderActive, a);
    }
    for (i = 0; i < s.watchCount; i++) { /* (a watcher's: whom it can watch, the one it does marked) */
        field(a, sizeof(a), s.watchNames[i]);
        PUT("watch\t%d\t%d\t%s\n", i, i == s.watchPick, a);
    }
#undef PUT
    return n < size ? n : size - 1;
}
