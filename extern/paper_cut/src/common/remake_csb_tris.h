/* The triangles of a remake room's collision file, placed (remake_csb_tris_pc.c): what remake_collision_pc.c makes the
 * room's hit objects from. Cut out of it; in Paper Cut the GameCube's own Vec and calls are used. */
#pragma once

#include <math.h>
#include <stddef.h>
#include <stdint.h>

#ifdef TTYD_PORT_SOURCE
#include <dolphin/mtx.h>
#else
typedef uint8_t u8;
typedef int32_t s32;
typedef uint32_t u32;
typedef float f32;
typedef struct Vec {
    f32 x, y, z;
} Vec;
static inline void PSVECSubtract(const Vec* a, const Vec* b, Vec* out) {
    out->x = a->x - b->x;
    out->y = a->y - b->y;
    out->z = a->z - b->z;
}
static inline void PSVECCrossProduct(const Vec* a, const Vec* b, Vec* out) {
    const Vec r = {a->y * b->z - a->z * b->y, a->z * b->x - a->x * b->z, a->x * b->y - a->y * b->x};
    *out = r;
}
static inline f32 PSVECDotProduct(const Vec* a, const Vec* b) { return a->x * b->x + a->y * b->y + a->z * b->z; }
static inline f32 PSVECMag(const Vec* v) { return sqrtf(PSVECDotProduct(v, v)); }
static inline void PSVECScale(const Vec* in, Vec* out, f32 k) {
    out->x = in->x * k;
    out->y = in->y * k;
    out->z = in->z * k;
}
#endif

typedef struct RcolTri {
    Vec v[3];
    Vec n;     /* unit normal */
    Vec c;     /* middle */
    s32 attr;  /* footstep bits taken from the GameCube floor it replaces */
    u8 cut;    /* in a box the GameCube wins */
    u8 kind;   /* 0 floor/ceiling, 1 wall */
} RcolTri;
s32 rcolParsePlaced(const u8* d, size_t size, const f32 m[3][4], unsigned long long moving, const char* only, RcolTri** t,
                    s32* n, s32* cap, s32* movedOut);
s32 rcolParse(const u8* d, size_t size, const float fit[5], RcolTri** out, s32** parts);
