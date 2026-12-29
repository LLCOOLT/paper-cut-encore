/* The Paper Mario 64 partners' tables and faces (port/pm64_partner_rows.h): what the games that draw them share. The
 * pictures are read from the player's own linked ROM (pm64_pc.c); what is here says which of them, and makes a face
 * with the game's sticker edge out of one. */
#include "port/pm64_partner_rows.h"
#include <math.h>
#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

const Pm64PartnerWho gPm64PartnerWho[PM64_PARTNER_COUNT] = {
    {0, -1, -1, ""},
    {1, 0, 0, "Goombario"},  /* Goombella: Tattle */
    {2, 1, 1, "Kooper"},     /* Koops: the shell */
    {3, 2, 2, "Bombette"},   /* Bobbery: the blast */
    {4, 3, 3, "Parakarry"},  /* Yoshi: over gaps */
    {7, 5, 5, "Watt"},       /* Ms. Mowz: hidden things */
    {6, 6, 6, "Sushie"},     /* Vivian: under the surface */
    {5, 7, 7, "Lakilester"}, /* Flurrie: Gale Force (his ride over spikes and lava: pm64_field_pc.c) */
    {6, 4, 4, "Bow"},        /* Vivian: Mario hidden (Outta Sight for her Veil) */
};
int portPm64PartnerHost(int p) {
    return p > 0 && p < PM64_PARTNER_COUNT ? gPm64PartnerWho[p].host : 0;
}

/* who is a she, by our partner id (Goombario, Kooper, Bombette, Parakarry, Watt, Sushie, Lakilester, Bow) */
int portPm64PartnerFemale(int p) {
    static const unsigned char kFemale[PM64_PARTNER_COUNT] = {0, 0, 0, 1, 0, 1, 1, 0, 1};
    return p > 0 && p < PM64_PARTNER_COUNT ? kFemale[p] : 0;
}

const signed char gPm64PartnerAnims[PM64_PARTNER_COUNT][2][A_COUNT] = {
    {{0}, {0}},
    {{1, 2, 3, 4, 5, 8, 7, 9, 6}, {1, 2, 3, 4, 5, 15, 10, 17, 6}},          /* Goombario: Headbonk */
    {{3, 4, 5, 6, 7, 13, 12, 16, 9}, {4, 5, 6, 7, 8, 20, 17, 22, 12}},      /* Kooper: the shell spinning */
    {{3, 5, 7, 9, 10, 14, 13, 15, 16}, {4, 6, 8, 10, 11, 23, 18, 25, 16}},  /* Bombette: about to blow, Body Slam */
    {{1, 2, 3, 8, 1, 6, 5, 7, 9}, {1, 2, 3, 20, 5, 18, 14, 19, 21}},        /* Parakarry: carrying */
    {{1, 2, 3, 3, 1, 4, 7, 6, 5}, {1, 2, 3, 3, 1, 4, 12, 8, 6}},            /* Watt: straining, charged (17 is the bolts alone) */
    {{1, 2, 3, 12, 11, 4, 8, 6, 10}, {1, 2, 3, 5, 6, 1, 13, 17, 10}},       /* Sushie: the ride, Squirt */
    {{1, 5, 7, 7, 7, 9, 4, 13, 6}, {1, 2, 3, 3, 3, 1, 10, 7, 18}},          /* Lakilester: straining, a spiny thrown */
    {{1, 2, 3, 1, 1, 4, 12, 11, 2}, {2, 2, 3, 3, 3, 4, 21, 17, 12}},        /* Bow: floating (Outta Sight: Walk, as PM64) */
};

const signed char gPm64PartnerBattleRows[PM64_PARTNER_COUNT][B_COUNT] = {
    {0},
    /*        idl wlk run jmp fal tlk hrt gld mov low ko stl slp dzy grd apl itm bhr brn win */
    /* Goombario */ {2, 2, 3, 4, 5, 15, 10, 17, 6, 2, 20, 0, 19, 2, 14, 16, 17, 11, 12, 16},
    /* Kooper */ {5, 5, 6, 7, 8, 20, 17, 22, 12, 5, 28, 0, 27, 5, 16, 22, 22, 18, 19, 22},
    /* Bombette */ {6, 6, 8, 10, 11, 23, 18, 24, 16, 6, 30, 0, 29, 6, 22, 24, 25, 19, 20, 24},
    /* Parakarry */ {2, 2, 3, 20, 5, 18, 13, 19, 21, 2, 25, 0, 24, 2, 12, 19, 19, 15, 16, 19},
    /* Watt */ {2, 2, 3, 2, 2, 4, 12, 8, 6, 2, 15, 0, 10, 2, 19, 8, 8, 13, 14, 8},
    /* Sushie */ {2, 2, 3, 5, 6, 17, 13, 17, 10, 2, 16, 0, 19, 2, 20, 17, 17, 14, 15, 17},
    /* Lakilester */ {2, 2, 3, 2, 2, 2, 10, 7, 18, 2, 8, 0, 9, 2, 26, 7, 7, 12, 13, 7},
    /* Bow */ {2, 2, 3, 3, 3, 4, 21, 17, 12, 2, 26, 0, 19, 2, 27, 17, 17, 22, 23, 17},
};
/* (2026-11-14, by what each partner shows in Paper Mario's battles: standing, low HP and dizzy are the walking
 * row (the standing one is seen only for a moment in a move); knocked out the injured row; asleep the sleeping
 * one (Lakilester has none, so Paper Mario leaves him standing: his praying row, as four of the others sleep);
 * guard the block (Kooper ducks in his shell, Parakarry turns his forward); hurt as he is hit (Parakarry still);
 * burnt the scorched pair; glad and victory the cheers (Goombario and Bombette the longer one first); run as on
 * the way home. Talk: the talking row, else (Lakilester) standing.) */

/* The sticker made of a picture on a canvas (straight RGBA8, cw wide; its rows 0..uh the part shown, its columns
 * hx0..hx1 the part framed): that part fitted box texels across its larger side in an n x n square (centred; hud:
 * low and to the left, as the HUD's faces sit, the HP heart over the top right), smoothly resampled (filtered, as
 * the game's own icons are, not the sprite's hard pixels), mirrored when mirror (as the field draws the PM64
 * sprites), with TTYD's sticker edge round it: a white band and a thin grey line outside that, both soft, over a soft
 * shadow down and to the right, their widths times k; the colours a touch lighter, as the game's printed-paper icons.
 * Into out4 (straight RGBA: colour 0..255, alpha 0..1, top row first). 0: no memory for it. */
static int stickerOf(const uint8_t* canvas, int cw, int uh, int hx0, int hx1, int mirror, int hud, int n, float box,
                     float k, float* out4) {
    enum { SUB = 4 };
    const int reach = (int)ceilf((float)PM64_FACE_OUTLINE * k), off = (int)(2.0f * k + 0.5f), blur = (int)(2.0f * k + 0.5f);
    const float scale = box / (float)(hx1 - hx0 > uh ? hx1 - hx0 : uh);
    const float left = ((float)n - (float)(hx1 - hx0) * scale) * 0.5f - (hud ? 4.0f : 0.0f) -
                       (mirror ? (float)(cw - hx1) : (float)hx0) * scale;
    const float top = ((float)n - (float)uh * scale) * 0.5f + (hud ? 5.0f : 0.0f);
    float* face = (float*)calloc((size_t)n * n * 4, sizeof(float)); /* premultiplied */
    float* edge = (float*)malloc((size_t)n * n * sizeof(float));
    float* shadow = (float*)malloc((size_t)n * n * sizeof(float));
    int ox, oy;
    if (face == NULL || edge == NULL || shadow == NULL) {
        free(face);
        free(edge);
        free(shadow);
        return 0;
    }
    for (oy = 0; oy < n; oy++) {
        for (ox = 0; ox < n; ox++) {
            float acc[4] = {0.0f, 0.0f, 0.0f, 0.0f};
            int sx, sy, c;
            for (sy = 0; sy < SUB; sy++) {
                for (sx = 0; sx < SUB; sx++) {
                    /* bilinear on the canvas at this sub-sample, premultiplied */
                    const float u = ((float)ox + ((float)sx + 0.5f) / SUB - left) / scale;
                    const float fx = mirror ? (float)cw - u - 0.5f : u - 0.5f;
                    const float fy = ((float)oy + ((float)sy + 0.5f) / SUB - top) / scale - 0.5f;
                    const int ix = (int)floorf(fx), iy = (int)floorf(fy);
                    const float tx = fx - (float)ix, ty = fy - (float)iy;
                    int dx, dy;
                    for (dy = 0; dy < 2; dy++) {
                        for (dx = 0; dx < 2; dx++) {
                            const int cx = ix + dx, cy = iy + dy;
                            const float wgt = (dx ? tx : 1.0f - tx) * (dy ? ty : 1.0f - ty);
                            const uint8_t* px;
                            float al;
                            if (cx < 0 || cy < 0 || cx >= cw || cy >= uh) {
                                continue;
                            }
                            px = canvas + ((size_t)cy * cw + cx) * 4;
                            al = (float)px[3] / 255.0f * wgt;
                            acc[0] += (float)px[0] * al;
                            acc[1] += (float)px[1] * al;
                            acc[2] += (float)px[2] * al;
                            acc[3] += al;
                        }
                    }
                }
            }
            for (c = 0; c < 4; c++) {
                face[((size_t)oy * n + ox) * 4 + c] = acc[c] / (float)(SUB * SUB);
            }
        }
    }
    for (oy = 0; oy < n; oy++) {
        for (ox = 0; ox < n; ox++) {
            float d2 = 1e9f;
            int dx, dy;
            for (dy = -reach; dy <= reach; dy++) {
                for (dx = -reach; dx <= reach; dx++) {
                    const int x = ox + dx, y = oy + dy;
                    if (x < 0 || y < 0 || x >= n || y >= n || face[((size_t)y * n + x) * 4 + 3] < 0.5f) {
                        continue;
                    }
                    if ((float)(dx * dx + dy * dy) < d2) {
                        d2 = (float)(dx * dx + dy * dy);
                    }
                }
            }
            edge[oy * n + ox] = sqrtf(d2);
        }
    }
    for (oy = 0; oy < n; oy++) {
        for (ox = 0; ox < n; ox++) {
            /* the shadow: the edged shape's coverage, blurred, off texels down and right */
            float sum = 0.0f;
            int dx, dy;
            for (dy = -blur; dy <= blur; dy++) {
                for (dx = -blur; dx <= blur; dx++) {
                    const int x = ox + dx - off, y = oy + dy - off;
                    if (x >= 0 && y >= 0 && x < n && y < n) {
                        const float d = edge[y * n + x];
                        sum += d <= 3.4f * k ? 1.0f : d >= 4.4f * k ? 0.0f : (4.4f * k - d) / k;
                    }
                }
            }
            shadow[oy * n + ox] = 0.30f * sum / (float)((2 * blur + 1) * (2 * blur + 1));
        }
    }
    for (oy = 0; oy < n; oy++) {
        for (ox = 0; ox < n; ox++) {
            const float* f = face + ((size_t)oy * n + ox) * 4;
            float* o = out4 + ((size_t)oy * n + ox) * 4;
            const float d = edge[oy * n + ox];
            /* the band: white to 2.2 texels, grey to 3.4, soft to 4.4 (times k) */
            const float white = d <= 2.2f * k ? 1.0f : d >= 2.8f * k ? 0.0f : (2.8f * k - d) / (0.6f * k);
            const float bandA = d <= 3.4f * k ? 1.0f : d >= 4.4f * k ? 0.0f : (4.4f * k - d) / k;
            const float band = 96.0f + 159.0f * white;
            const float sh = shadow[oy * n + ox];
            float r, g, b, al;
            /* the shadow, the band over it, the face over that (premultiplied "over") */
            r = 40.0f * sh;
            g = 30.0f * sh;
            b = 30.0f * sh;
            al = sh;
            r = band * bandA + r * (1.0f - bandA);
            g = band * bandA + g * (1.0f - bandA);
            b = band * bandA + b * (1.0f - bandA);
            al = bandA + al * (1.0f - bandA);
            r = (f[0] * 0.94f + 255.0f * 0.06f * f[3]) + r * (1.0f - f[3]);
            g = (f[1] * 0.94f + 255.0f * 0.06f * f[3]) + g * (1.0f - f[3]);
            b = (f[2] * 0.94f + 255.0f * 0.06f * f[3]) + b * (1.0f - f[3]);
            al = f[3] + al * (1.0f - f[3]);
            o[3] = al;
            o[0] = al > 0.001f ? r / al : 0.0f;
            o[1] = al > 0.001f ? g / al : 0.0f;
            o[2] = al > 0.001f ? b / al : 0.0f;
        }
    }
    free(face);
    free(edge);
    free(shadow);
    return 1;
}

/* p's face: the first frame of his sprite row `row` (its parts at their places, the later ones in front), the top
 * square of it (the whole of one wider than tall, centred), mirrored as the field draws the sprites, made a sticker
 * (stickerOf: n square, the head box texels across, the edge's widths times k) into out4. 0: none. */
/* (head: the idle row's first frame's height, when it is a tall one: another row of his (the glad one) framed as that one
   is, his head the same height from its top, so his smile is a face as his face is, not his whole leap; 0 his own) */
static int faceSticker(int p, int row, int hud, int n, float box, float k, float* out4, int head) {
    enum { CANVAS = 192 };
    static uint8_t canvas[CANVAS * CANVAS * 4], pixels[CANVAS * CANVAS * 4];
    static Pm64Anim a;
    const Pm64Sprite* s = portPm64NpcSprite(gPm64PartnerWho[p].sprite);
    int i, x0 = 1 << 20, x1 = -(1 << 20), y0 = 1 << 20, y1 = -(1 << 20), cw, ch, uh, hx0, hx1;
    if (s == NULL || row < 0) {
        return 0;
    }
    portPm64AnimStart(&a, s, row);
    for (i = 0; i < a.count; i++) {
        int w, h, l, bottom;
        if (a.part[i].raster < 0 || !portPm64SpriteRaster(s, a.part[i].raster, &w, &h, NULL) || w <= 0 || h <= 0) {
            continue;
        }
        l = (int)floorf(a.part[i].x) - w / 2;
        bottom = (int)floorf(a.part[i].y);
        x0 = l < x0 ? l : x0;
        x1 = l + w > x1 ? l + w : x1;
        y0 = bottom < y0 ? bottom : y0;
        y1 = bottom + h > y1 ? bottom + h : y1;
    }
    cw = x1 - x0;
    ch = y1 - y0;
    if (cw <= 0 || ch <= 0 || cw > CANVAS || ch > CANVAS) {
        return 0;
    }
    memset(canvas, 0, (size_t)cw * ch * 4);
    for (i = 0; i < a.count; i++) {
        int w, h, l, t, x, y;
        if (a.part[i].raster < 0 || !portPm64SpriteRaster(s, a.part[i].raster, &w, &h, NULL) || w <= 0 || h <= 0 ||
            w * h > CANVAS * CANVAS || !portPm64SpriteRGBA(s, a.part[i].raster, a.part[i].palette, pixels)) {
            continue;
        }
        l = (int)floorf(a.part[i].x) - w / 2 - x0;
        t = y1 - ((int)floorf(a.part[i].y) + h); /* (the canvas top down; a raster's first row is its top) */
        for (y = 0; y < h; y++) {
            for (x = 0; x < w; x++) {
                const uint8_t* px = pixels + ((size_t)y * w + x) * 4;
                if (px[3] != 0) {
                    memcpy(canvas + ((size_t)(t + y) * cw + l + x) * 4, px, 4);
                }
            }
        }
    }
    /* The head, framed as TTYD's partner icons frame theirs: a round partner (Goombario, Bombette, Watt)
       whole, a tall one from the top down to a little past a square */
    uh = ch * 86 / 100; /* (a round one's feet below the icon's edge, as Goombella's chin) */
    hx0 = 0;
    hx1 = cw;
    if (ch > cw * 5 / 4 || head > 0) {
        /* a tall one (Kooper, Parakarry, Lakilester): his head, the top half, as wide as it is there */
        int x, y;
        uh = head > 0 ? (head / 2 < ch ? head / 2 : ch) : ch / 2;
        hx0 = cw;
        hx1 = 0;
        for (y = 0; y < uh; y++) {
            for (x = 0; x < cw; x++) {
                if (canvas[((size_t)y * cw + x) * 4 + 3] != 0) {
                    hx0 = x < hx0 ? x : hx0;
                    hx1 = x + 1 > hx1 ? x + 1 : hx1;
                }
            }
        }
        if (hx1 <= hx0) {
            hx0 = 0;
            hx1 = cw;
        }
    }
    return stickerOf(canvas, cw, uh, hx0, hx1, 1, hud, n, box, k, out4);
}

int portPm64FaceOf(int p, int hud, float* out4) {
    enum { BOX = 40 /* the head's size in the icon: as TTYD's partners' (Koops' as Mario's) */ };
    if (p <= 0 || p >= PM64_PARTNER_COUNT) {
        return 0;
    }
    return faceSticker(p, gPm64PartnerAnims[p][0][A_IDLE], hud, PM64_FACE_MAX, (float)BOX, 1.0f, out4, 0);
}

/* p's idle row's first frame's height in sprite pixels when it is a tall one (faceSticker's head), else 0 */
static int idleTall(int p) {
    static Pm64Anim a;
    const Pm64Sprite* s = portPm64NpcSprite(gPm64PartnerWho[p].sprite);
    int i, x0 = 1 << 20, x1 = -(1 << 20), y0 = 1 << 20, y1 = -(1 << 20);
    if (s == NULL) {
        return 0;
    }
    portPm64AnimStart(&a, s, gPm64PartnerAnims[p][0][A_IDLE]);
    for (i = 0; i < a.count; i++) {
        int w, h, l, bottom;
        if (a.part[i].raster < 0 || !portPm64SpriteRaster(s, a.part[i].raster, &w, &h, NULL) || w <= 0 || h <= 0) {
            continue;
        }
        l = (int)floorf(a.part[i].x) - w / 2;
        bottom = (int)floorf(a.part[i].y);
        x0 = l < x0 ? l : x0;
        x1 = l + w > x1 ? l + w : x1;
        y0 = bottom < y0 ? bottom : y0;
        y1 = bottom + h > y1 ? bottom + h : y1;
    }
    return x1 > x0 && y1 - y0 > (x1 - x0) * 5 / 4 ? y1 - y0 : 0;
}

/* a sticker (straight RGBA, alpha 0..1) as straight RGBA8 bytes */
static void stickerBytes(const float* f, int n, unsigned char* rgba) {
    size_t i;
    for (i = 0; i < (size_t)n * n * 4; i++) {
        const float v = (i & 3) == 3 ? f[i] * 255.0f : f[i];
        rgba[i] = (unsigned char)(v < 0.0f ? 0.0f : v > 255.0f ? 255.0f : v + 0.5f);
    }
}

/* the remake partner ring's stickers (port/include/port/pm64.h): a thicker edge (half again the HUD's, for the size)
   and the head about two thirds of the square, as the remake's own faces fill theirs */
#define STICKER_EDGE(size) ((float)(size) * 1.5f / 64.0f)
#define STICKER_BOX(size) ((float)(size) * 0.64f)

int portPm64StickerFaceOf(int p, int glad, int size, unsigned char* rgba) {
    float* f;
    int ok;
    if (p <= 0 || p >= PM64_PARTNER_COUNT || size < 16 || size > 256 || rgba == NULL ||
        portPm64Linked() == PM64_NONE) {
        return 0;
    }
    if ((f = (float*)malloc((size_t)size * size * 4 * sizeof(float))) == NULL) {
        return 0;
    }
    ok = faceSticker(p, gPm64PartnerAnims[p][0][glad ? A_GLAD : A_IDLE], 0, size, STICKER_BOX(size), STICKER_EDGE(size), f,
                     glad ? idleTall(p) : 0);
    if (ok) {
        stickerBytes(f, size, rgba);
    }
    free(f);
    return ok;
}

int portStickerFromPicture(const unsigned char* src, int w, int h, int size, unsigned char* rgba) {
    float* f;
    int ok;
    if (src == NULL || rgba == NULL || w <= 0 || h <= 0 || w > 512 || h > 512 || size < 16 || size > 256 ||
        (f = (float*)malloc((size_t)size * size * 4 * sizeof(float))) == NULL) {
        return 0;
    }
    ok = stickerOf(src, w, h, 0, w, 0, 0, size, STICKER_BOX(size), STICKER_EDGE(size), f);
    if (ok) {
        stickerBytes(f, size, rgba);
    }
    free(f);
    return ok;
}

int portStickerFromPictureFill(const unsigned char* src, int w, int h, int size, float fill, unsigned char* rgba) {
    float* f;
    int ok;
    if (src == NULL || rgba == NULL || w <= 0 || h <= 0 || w > 512 || h > 512 || size < 16 || size > 256 ||
        fill <= 0.0f || fill > 1.0f || (f = (float*)malloc((size_t)size * size * 4 * sizeof(float))) == NULL) {
        return 0;
    }
    /* (the edge as thin as fill leaves room for: a band, a line and a shadow round the picture) */
    ok = stickerOf(src, w, h, 0, w, 0, 0, size, (float)size * fill,
                   (float)size * (1.0f - fill) * 0.5f / (float)(PM64_FACE_OUTLINE + 4), f);
    if (ok) {
        stickerBytes(f, size, rgba);
    }
    free(f);
    return ok;
}

/* How tall (pixels, feet to top, the opaque ones) animation anim of sprite s stands at its first frame; 0 if
 * it can't be read. Rows from the top: row r of a part lies at y p->y + h - 1 - r .. p->y + h - r. */
float portPm64SpriteHeight(const Pm64Sprite* s, int anim) {
    static Pm64Anim a;
    float top = -1e9f, bottom = 1e9f;
    int i;
    if (s == NULL || anim < 0 || anim >= portPm64SpriteAnimCount(s)) {
        return 0.0f;
    }
    portPm64AnimStart(&a, s, anim);
    for (i = 0; i < a.count; i++) {
        const Pm64Part* p = &a.part[i];
        uint8_t* px;
        int w, h, x, y, first = -1, last = -1;
        if (p->raster < 0 || !portPm64SpriteRaster(s, p->raster, &w, &h, NULL) || w <= 0 || h <= 0 ||
            w * h > 256 * 256 || (px = (uint8_t*)malloc((size_t)w * h * 4)) == NULL) {
            continue;
        }
        if (portPm64SpriteRGBA(s, p->raster, p->palette, px)) {
            for (y = 0; y < h; y++) {
                for (x = 0; x < w && px[((size_t)y * w + x) * 4 + 3] == 0; x++) {
                }
                if (x < w) {
                    if (first < 0) {
                        first = y;
                    }
                    last = y;
                }
            }
        }
        free(px);
        if (first >= 0) {
            const float t = p->y + (float)(h - first) * p->sy, b = p->y + (float)(h - 1 - last) * p->sy;
            top = t > top ? t : top;
            bottom = b < bottom ? b : bottom;
        }
    }
    return top > bottom ? top - bottom : 0.0f;
}

/* The launcher's cast: every partner with a row in kWho, in their move sets' order (PM64's own) */
_Static_assert(PM64_FACE_MAX <= PM64_CAST_FACE_MAX, "the launcher's faces fit its buffer");
int portPm64CastCount(void) {
    return portPm64Linked() != PM64_NONE ? PM64_PARTNER_COUNT - 1 : 0;
}

static float sFaceRGBA[PM64_FACE_MAX * PM64_FACE_MAX * 4];
static int castFace(int i, uint8_t* rgba, int* w, int* h);
int portPm64CastFace(int i, uint8_t* rgba, int* w, int* h) {
    const unsigned gen = portPm64Generation();
    int ok;
    if (!portPm64FaceEnter()) {
        return 0; /* (an unlink or a new link is forgetting the cache) */
    }
    ok = castFace(i, rgba, w, h) && gen == portPm64Generation();
    portPm64FaceLeave();
    return ok;
}

static int castFace(int i, uint8_t* rgba, int* w, int* h) {
    int order[PM64_PARTNER_COUNT], n = 0, p, k, x, y, x0 = PM64_FACE_MAX, x1 = 0, y0 = PM64_FACE_MAX, y1 = 0;
    if (i < 0 || portPm64Linked() == PM64_NONE) {
        return 0;
    }
    for (p = 1; p < PM64_PARTNER_COUNT; p++) {
        for (k = n; k > 0 && gPm64PartnerWho[order[k - 1]].order > gPm64PartnerWho[p].order; k--) {
            order[k] = order[k - 1];
        }
        order[k] = p;
        n++;
    }
    if (i >= n || !portPm64FaceOf(order[i], 0, sFaceRGBA)) {
        return 0;
    }
    /* cropped to the sticker (its shadow's faint fringe left out), as the game's own faces fill theirs */
    for (y = 0; y < PM64_FACE_MAX; y++) {
        for (x = 0; x < PM64_FACE_MAX; x++) {
            if (sFaceRGBA[((size_t)y * PM64_FACE_MAX + x) * 4 + 3] > 0.08f) {
                x0 = x < x0 ? x : x0;
                x1 = x + 1 > x1 ? x + 1 : x1;
                y0 = y < y0 ? y : y0;
                y1 = y + 1 > y1 ? y + 1 : y1;
            }
        }
    }
    if (x1 <= x0 || y1 <= y0) {
        return 0;
    }
    for (y = y0; y < y1; y++) {
        for (x = x0; x < x1; x++) {
            const float* px = sFaceRGBA + ((size_t)y * PM64_FACE_MAX + x) * 4;
            uint8_t* o = rgba + ((size_t)(y - y0) * (size_t)(x1 - x0) + (size_t)(x - x0)) * 4;
            int c;
            for (c = 0; c < 4; c++) {
                const float f = c == 3 ? px[3] * 255.0f : px[c];
                o[c] = (uint8_t)(f < 0.0f ? 0.0f : f > 255.0f ? 255.0f : f + 0.5f);
            }
        }
    }
    *w = x1 - x0;
    *h = y1 - y0;
    return 1;
}
