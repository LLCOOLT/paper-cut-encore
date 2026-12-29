/* A remake room's collision file read as triangles, and its ceilings (port/include/port/remake_collision_ceilings.h).
 * Nothing of the game: cut out of port/src/common/remake_collision_pc.c, unchanged but for the two readers it still
 * calls being no longer static. */
#include "remake_csb_tris.h"

#include "port/remake_collision_ceilings.h"
#include "port/remake_csb.h"
#include "port/remake_names.h" // the skip words below may be keys: rtNameOf at each use

#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static u32 rd32(const u8* p) {
    u32 v;
    memcpy(&v, p, 4);
    return v;
}
static f32 rdf(const u8* p) {
    f32 v;
    memcpy(&v, p, 4);
    return v;
}

/* a remake node Mario never stands on or bumps into, or whose state we do not know. A placed object's (placed) are
 * nearly all "Sync_" (each follows a bone of the object's model; its rest pose is what is drawn), so Sync stays
 * there, and its doors are left to the GameCube's */
static int rcolSkipNode(const char* n, int placed) {
    static const char* const kSkip[] = {"_Enemy", "Enemy_", "#h2664d1be327ed529", "#hade01267b7b295af", "#hb337c7d22f3d753a", "Camera", "#h7f27343de3b0ea47",
                                        "Outline", "Evt_", "_Before", "_After", "#hbd8cbc569c2add91", "Emergency", "Water", NULL};
    s32 i;
    for (i = 0; kSkip[i] != NULL; i++) {
        if (strstr(n, rtNameOf(kSkip[i])) != NULL) {
            return 1;
        }
    }
    return placed ? strstr(n, "Door") != NULL || strstr(n, "Party") != NULL || strstr(n, "Enemy") != NULL
                  : strstr(n, "Sync") != NULL;
}

/* a ceiling part: the last piece of its name (after ':') holds the word the remake's ceilings do, in one of the ways
 * the files spell it */
static int rcolCeilingNode(const char* n) {
    static const struct {
        const char* key;
        size_t len;
    } kWord[] = {{"#pe71cb84e88541da0", 7}, {"#pbd8c4c4fa90cab4b", 7}, {"#p7955e56c5f43b37d", 6},
                 {"#p2a6ffd891aa1f92c", 8}, {"#ped4a797195f87505", 8}};
    const char* last = strrchr(n, ':');
    size_t i;
    for (n = last != NULL ? last + 1 : n; *n != '\0'; n++) {
        for (i = 0; i < sizeof(kWord) / sizeof(kWord[0]); i++) {
            if (rtNamePrefixIs(n, kWord[i].key, kWord[i].len)) {
                return 1;
            }
        }
    }
    return 0;
}

/* one .csb face (3 vertex indices, then its normal) placed by m (3x4: the GameCube room's place of the remake's
 * units); 0 when it is broken or has no area */
static int rcolTri(RcolTri* r, const u8* verts, u32 vcount, const u8* f, const f32 m[3][4]) {
    Vec e0, e1, fn, rn, fv;
    f32 len;
    s32 k;
    for (k = 0; k < 3; k++) {
        const u32 vi = rd32(f + 4 * k);
        f32 x, y, z;
        if (vi >= vcount) {
            return 0;
        }
        x = rdf(verts + vi * 12);
        y = rdf(verts + vi * 12 + 4);
        z = rdf(verts + vi * 12 + 8);
        r->v[k].x = m[0][0] * x + m[0][1] * y + m[0][2] * z + m[0][3];
        r->v[k].y = m[1][0] * x + m[1][1] * y + m[1][2] * z + m[1][3];
        r->v[k].z = m[2][0] * x + m[2][1] * y + m[2][2] * z + m[2][3];
    }
    PSVECSubtract(&r->v[1], &r->v[0], &e0);
    PSVECSubtract(&r->v[2], &r->v[0], &e1);
    PSVECCrossProduct(&e0, &e1, &fn);
    len = PSVECMag(&fn);
    if (len < 1e-6f) {
        return 0;
    }
    /* the file's normal says which side is the front: the hit driver's normal is (v1 - v0) x (v2 - v0) (the
       places are a turn and one scale for all three axes, so the normal turns as a point does) */
    fv.x = rdf(f + 12);
    fv.y = rdf(f + 16);
    fv.z = rdf(f + 20);
    rn.x = m[0][0] * fv.x + m[0][1] * fv.y + m[0][2] * fv.z;
    rn.y = m[1][0] * fv.x + m[1][1] * fv.y + m[1][2] * fv.z;
    rn.z = m[2][0] * fv.x + m[2][1] * fv.y + m[2][2] * fv.z;
    if (PSVECDotProduct(&fn, &rn) < 0.0f) {
        Vec s = r->v[1];
        r->v[1] = r->v[2];
        r->v[2] = s;
        PSVECScale(&fn, &fn, -1.0f);
    }
    PSVECScale(&fn, &r->n, 1.0f / len);
    r->c.x = (r->v[0].x + r->v[1].x + r->v[2].x) / 3.0f;
    r->c.y = (r->v[0].y + r->v[1].y + r->v[2].y) / 3.0f;
    r->c.z = (r->v[0].z + r->v[1].z + r->v[2].z) / 3.0f;
    r->attr = 0;
    r->cut = 0;
    r->kind = fabsf(r->n.y) < 0.5f ? 1 : 0;
    return 1;
}

/* a placed object's .csb (Mobj_*.csb): an empty "Collision" record, then a list of sub-scenes, one per bone, each
 * (u32 3, its number, flags, flags2, kind, 0) + a record: name[64] .. +0x44 vertex count, +0x48 face count, +0x70
 * box, +0x88 vertices (3 floats), then faces (3 indices, normal). Checked against every Mobj .csb of the remake
 * (1066 files, every byte accounted for). Flags (Mobj files only; the field's flag words differ): 0x80000000
 * water, 0x8 enemies only, 0x10 partners only, 0x100 slits, 0x200 tube mode, 0x400 outlines, 0x8000 emergency
 * (a fall net), 0x400000 a scene's; kinds 10/99 water and 84 needles, as the field's. A "Sync_<N>_*" sub-scene
 * follows the model's bone Sync_<N>: one whose bit is set in moving (the model's moves take that bone off its rest
 * pose; bit 63: N >= 63) is left out and counted in *movedOut. only (not NULL): just the sub-scenes whose names
 * start with it. The faces kept are appended to *t (count *n, room *cap) */
#define RCOL_MOBJ_SKIP (0x80000000u | 0x8u | 0x10u | 0x100u | 0x200u | 0x400u | 0x8000u | 0x400000u)
s32 rcolParsePlaced(const u8* d, size_t size, const f32 m[3][4], unsigned long long moving, const char* only,
                           RcolTri** t, s32* n, s32* cap, s32* movedOut) {
    static const char kMark[] = "DEADBEEF";
    size_t o = 0, p;
    u32 subs, s, vcount, fcount, i;
    s32 added = 0;
    while (o + 8 <= size && memcmp(d + o, kMark, 8) != 0) {
        o++;
    }
    if (o + 0x88 > size) {
        return 0;
    }
    vcount = rd32(d + o + 0x44);
    fcount = rd32(d + o + 0x48);
    p = o + 0x88 + (size_t)vcount * 12 + (size_t)fcount * 24;
    if (p + 36 > size) {
        return 0;
    }
    subs = rd32(d + p + 8);
    p += 36;
    for (s = 0; s < subs; s++) {
        const u8 *rec, *verts, *faces;
        u32 flags, kind;
        char name[65];
        if (p + 24 + 0x88 > size) {
            break;
        }
        flags = rd32(d + p + 8);
        kind = rd32(d + p + 16);
        rec = d + p + 24;
        vcount = rd32(rec + 0x44);
        fcount = rd32(rec + 0x48);
        if ((uint64_t)vcount * 12ULL > size - (p + 24 + 0x88) ||
            (uint64_t)fcount * 24ULL > size - (p + 24 + 0x88) - (uint64_t)vcount * 12ULL) {
            break;
        }
        verts = rec + 0x88;
        faces = verts + (size_t)vcount * 12;
        p = (size_t)(faces - d) + (size_t)fcount * 24;
        memcpy(name, rec, 64);
        name[64] = '\0';
        if ((flags & RCOL_MOBJ_SKIP) != 0 || kind == 10 || kind == 99 || kind == 84 || rcolSkipNode(name, 1)) {
            continue;
        }
        if (only != NULL && strncmp(name, only, strlen(only)) != 0) {
            continue;
        }
        if (moving != 0 && strncmp(name, "Sync_", 5) == 0) {
            unsigned int num = 0;
            if (sscanf(name + 5, "%u", &num) == 1 && ((moving >> (num < 63 ? num : 63)) & 1) != 0) {
                (*movedOut)++;
                continue;
            }
        }
        for (i = 0; i < fcount; i++) {
            if (*n >= *cap) {
                RcolTri* g = realloc(*t, sizeof(RcolTri) * (size_t)(*cap * 2 + 256));
                if (g == NULL) {
                    return added;
                }
                *t = g;
                *cap = *cap * 2 + 256;
            }
            if (rcolTri(&(*t)[*n], verts, vcount, faces + (size_t)i * 24, m)) {
                (*n)++;
                added++;
            }
        }
    }
    return added;
}

/* the .csb's triangles Mario meets, placed in the GameCube room (csb.py's layout); returns the count, *out malloc'd */
/* parts NULL: the parts Mario meets (rcolSkipNode); else the ceilings alone, and *parts each face's part number */
s32 rcolParse(const u8* d, size_t size, const float fit[5], RcolTri** out, s32** parts) {
    size_t h;
    u32 n, i, vcount, fcount, ssz;
    const u8 *names, *verts, *faces;
    RemakeCsb csb;
    s32 count = 0;
    RcolTri* t;
    f32 cs, sn, m[3][4];
    u8* keepNode;
    u32* nodeOf;
    if (!remakeCsbOpen(d, size, &csb)) {
        return 0;
    }
    h = csb.header, n = csb.nodes, ssz = csb.namesSize;
    names = d + csb.names;
    verts = csb.verts, vcount = csb.vcount;
    faces = csb.faces, fcount = csb.fcount;
    keepNode = calloc(n, 1);
    nodeOf = calloc(fcount ? fcount : 1, sizeof(u32));
    t = malloc(sizeof(RcolTri) * (fcount ? fcount : 1));
    if (keepNode == NULL || nodeOf == NULL || t == NULL) {
        free(keepNode);
        free(nodeOf);
        free(t);
        return 0;
    }
    for (i = 0; i < n; i++) {
        const u32 nameOff = rd32(d + h + 8 + 4 * i);
        const u32 f0 = rd32(d + h + 8 + 4 * (n + i));
        const u32 kind = rd32(d + h + 8 + 4 * (5 * n + i));
        const u32 f1 = i + 1 < n ? rd32(d + h + 8 + 4 * (n + i + 1)) : fcount;
        const char* nm = (nameOff < ssz && memchr(names + nameOff, '\0', ssz - nameOff) != NULL)
                             ? (const char*)names + nameOff
                             : "";
        u32 f;
        keepNode[i] = parts != NULL ? rcolCeilingNode(nm) : !rcolSkipNode(nm, 0) && kind != 10 && kind != 99 && kind != 84;
        for (f = f0; f < f1 && f < fcount; f++) {
            nodeOf[f] = i;
        }
    }
    /* gc = T + RotY(s * remake), as roomDraw places the room */
    cs = cosf(fit[4] * 3.14159265f / 180.0f);
    sn = sinf(fit[4] * 3.14159265f / 180.0f);
    m[0][0] = fit[0] * cs, m[0][1] = 0.0f, m[0][2] = fit[0] * sn, m[0][3] = fit[1];
    m[1][0] = 0.0f, m[1][1] = fit[0], m[1][2] = 0.0f, m[1][3] = fit[2];
    m[2][0] = -fit[0] * sn, m[2][1] = 0.0f, m[2][2] = fit[0] * cs, m[2][3] = fit[3];
    for (i = 0; i < fcount; i++) {
        if (keepNode[nodeOf[i]] && rcolTri(&t[count], verts, vcount, faces + (size_t)i * 24, m)) {
            nodeOf[count] = nodeOf[i]; /* (count <= i) */
            count++;
        }
    }
    free(keepNode);
    if (parts != NULL) {
        *parts = (s32*)nodeOf;
    } else {
        free(nodeOf);
    }
    *out = t;
    return count;
}
int portRemakeColCeilings(const unsigned char* data, size_t size, const float fit[5], float** faces, int** parts) {
    RcolTri* t = NULL;
    s32* part = NULL;
    const s32 n = rcolParse(data, size, fit, &t, &part);
    float* f = n > 0 && t != NULL ? malloc(sizeof(float) * 9 * (size_t)n) : NULL;
    s32 i, c;
    *faces = f;
    *parts = NULL;
    if (f == NULL) {
        free(t);
        free(part);
        return 0;
    }
    for (i = 0; i < n; i++) {
        for (c = 0; c < 3; c++) {
            f[i * 9 + c * 3] = t[i].v[c].x;
            f[i * 9 + c * 3 + 1] = t[i].v[c].y;
            f[i * 9 + c * 3 + 2] = t[i].v[c].z;
        }
    }
    free(t);
    *parts = (int*)part;
    return n;
}
