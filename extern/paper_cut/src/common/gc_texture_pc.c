/* A texture of a GameCube disc as straight RGBA rows (core/include/port/pm64.h portPm64DecodeTexture, badge_builder.h
 * portDecodeGameIcon): the formats the game's icons and Super Paper Mario's textures come in, by the numbers they have
 * in a TPL. */
#include "port/badge_builder.h"
#include "port/pm64.h"

#include <stdint.h>
#include <string.h>

#define ICON_MAX 128 /* an icon's largest side */

enum { kI8 = 1, kIA8 = 3, kRGB5A3 = 5, kRGBA8 = 6, kCMPR = 14 };

/* a GX texture (RGB5A3, IA8, RGBA8, I8, CMPR) as straight RGBA rows; most: its largest side taken */
static int decodeTexture(const uint8_t* src, int fmt, int w, int h, uint8_t* out, int most) {
    int bx, by, x, y;
    if (src == NULL || w <= 0 || h <= 0 || w > most || h > most) {
        return 0;
    }
    if (fmt == kRGB5A3 || fmt == kIA8) {
        for (by = 0; by < h; by += 4) {
            for (bx = 0; bx < w; bx += 4) {
                for (y = 0; y < 4; y++) {
                    for (x = 0; x < 4; x++, src += 2) {
                        const unsigned v = (unsigned)src[0] << 8 | src[1];
                        uint8_t* o = out + ((size_t)(by + y) * w + bx + x) * 4;
                        if (by + y >= h || bx + x >= w) {
                            continue;
                        }
                        if (fmt == kIA8) {
                            o[0] = o[1] = o[2] = src[1];
                            o[3] = src[0];
                        } else if (v & 0x8000) {
                            o[0] = (uint8_t)(((v >> 10) & 31) * 255 / 31);
                            o[1] = (uint8_t)(((v >> 5) & 31) * 255 / 31);
                            o[2] = (uint8_t)((v & 31) * 255 / 31);
                            o[3] = 255;
                        } else {
                            o[0] = (uint8_t)(((v >> 8) & 15) * 17);
                            o[1] = (uint8_t)(((v >> 4) & 15) * 17);
                            o[2] = (uint8_t)((v & 15) * 17);
                            o[3] = (uint8_t)(((v >> 12) & 7) * 255 / 7);
                        }
                    }
                }
            }
        }
        return 1;
    }
    if (fmt == kRGBA8) {
        for (by = 0; by < h; by += 4) {
            for (bx = 0; bx < w; bx += 4, src += 64) {
                for (y = 0; y < 4; y++) {
                    for (x = 0; x < 4; x++) {
                        const int k = y * 4 + x;
                        uint8_t* o = out + ((size_t)(by + y) * w + bx + x) * 4;
                        if (by + y < h && bx + x < w) {
                            o[3] = src[k * 2];
                            o[0] = src[k * 2 + 1];
                            o[1] = src[32 + k * 2];
                            o[2] = src[32 + k * 2 + 1];
                        }
                    }
                }
            }
        }
        return 1;
    }
    if (fmt == kI8) {
        for (by = 0; by < h; by += 4) {
            for (bx = 0; bx < w; bx += 8) {
                for (y = 0; y < 4; y++) {
                    for (x = 0; x < 8; x++, src++) {
                        uint8_t* o = out + ((size_t)(by + y) * w + bx + x) * 4;
                        if (by + y < h && bx + x < w) {
                            o[0] = o[1] = o[2] = o[3] = *src;
                        }
                    }
                }
            }
        }
        return 1;
    }
    if (fmt == kCMPR) {
        for (by = 0; by < h; by += 8) {
            for (bx = 0; bx < w; bx += 8) {
                int sub;
                for (sub = 0; sub < 4; sub++, src += 8) {
                    const unsigned c0 = (unsigned)src[0] << 8 | src[1], c1 = (unsigned)src[2] << 8 | src[3];
                    uint8_t pal[4][4];
                    int k;
                    for (k = 0; k < 2; k++) {
                        const unsigned c = k ? c1 : c0;
                        pal[k][0] = (uint8_t)(((c >> 11) & 31) * 255 / 31);
                        pal[k][1] = (uint8_t)(((c >> 5) & 63) * 255 / 63);
                        pal[k][2] = (uint8_t)((c & 31) * 255 / 31);
                        pal[k][3] = 255;
                    }
                    for (k = 0; k < 3; k++) {
                        if (c0 > c1) {
                            pal[2][k] = (uint8_t)((2 * pal[0][k] + pal[1][k]) / 3);
                            pal[3][k] = (uint8_t)((pal[0][k] + 2 * pal[1][k]) / 3);
                        } else {
                            pal[2][k] = (uint8_t)((pal[0][k] + pal[1][k]) / 2);
                            pal[3][k] = 0;
                        }
                    }
                    pal[2][3] = 255;
                    pal[3][3] = c0 > c1 ? 255 : 0;
                    for (y = 0; y < 4; y++) {
                        for (x = 0; x < 4; x++) {
                            const int px = bx + (sub & 1) * 4 + x, py = by + (sub >> 1) * 4 + y;
                            const int idx = (src[4 + y] >> (6 - 2 * x)) & 3;
                            if (px < w && py < h) {
                                memcpy(out + ((size_t)py * w + px) * 4, pal[idx], 4);
                            }
                        }
                    }
                }
            }
        }
        return 1;
    }
    return 0;
}

/* (the badge builder's combined badges' icons are cut from two game icons too: port/include/port/badge_builder.h) */
int portDecodeGameIcon(const void* src, int fmt, int w, int h, unsigned char* out) {
    return decodeTexture((const uint8_t*)src, fmt, w, h, out, ICON_MAX);
}

int portPm64DecodeTexture(const void* src, int fmt, int w, int h, unsigned char* out) {
    return decodeTexture((const uint8_t*)src, fmt, w, h, out, 1024);
}
