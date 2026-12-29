/* What Super Paper Mario's own code shows and hides in its models, done to a model's file as it is read
 * (core/include/port/spm.h): for the game's drawing (the GameCube's: port/src/common/spm_models_pc.c) and for the
 * launcher's stage (spm_stage_pc.c). */
#include "port/spm.h"

#include <stdint.h>
#include <stdio.h>
#include <string.h>

static uint32_t be32(const unsigned char* p) {
    return ((uint32_t)p[0] << 24) | ((uint32_t)p[1] << 16) | ((uint32_t)p[2] << 8) | p[3];
}

/* Gear Super Paper Mario shows and hides from its own code, never from an animation: in its models it's visible
 * by default, so drawn as it is every hero would wear Chapter 4's space helmet and the sprout on top of it. The
 * group table (0x1A8, 0x58 each: name, brother, child, shape, visibility index) and the default visibility
 * (0x1A0, a byte each) are offsets in the file as it's stored. */
#define GEAR_DEPTH 16
static const char* const kGear[] = {"Sp_boushi|all", "Kinome|all"};
/* And the other way: a part Super Paper Mario's code shows that the file hides by default. Boomer's body colour
 * (FRY_bakudan's body_col_01..03, all hidden in the file: drawn as stored he is a ring with wings, his fuse and his
 * eyes, no bomb): the first, his blue */
static const char* const kShown[] = {"body_col_01"};

/* group g and everything under it (its child, the child's brothers, theirs ...) hidden */
static int hideSubtree(unsigned char* m, size_t size, uint32_t groups, uint32_t vis, int32_t count, int32_t g,
                       int depth) {
    const unsigned char* e;
    int32_t c, v;
    int n = 0, steps;
    if (g < 0 || g >= count || depth > GEAR_DEPTH) {
        return 0;
    }
    e = m + groups + (size_t)g * 0x58;
    v = (int32_t)be32(e + 0x4C);
    if (v >= 0 && vis + (uint32_t)v < size) {
        m[vis + (uint32_t)v] = 0;
        n++;
    }
    /* its children: the child, then that one's brothers (bounded: a bad chain can't loop forever) */
    for (c = (int32_t)be32(e + 0x44), steps = 0; c >= 0 && c < count && steps < count; steps++) {
        n += hideSubtree(m, size, groups, vis, count, c, depth + 1);
        c = (int32_t)be32(m + groups + (size_t)c * 0x58 + 0x40);
    }
    return n;
}

/* A model's helper groups Super Paper Mario's code uses and never draws. Bonechill (a/e_shinigami): GUN, its g_center,
 * g_exit and five barrels, a golden block-like marker his ice shots are aimed and launched from (every animation keeps
 * it on: his own game never shows it). Drawn, it stood beside him as a yellow box in every still (bossfx sweep,
 * 2026-12-01; it was taken for his lower body and its black barrel sides whitened to show its gold): its groups lose
 * their shapes */
static const struct {
    const char* model;
    const char* group;
} kHelper[] = {{"e_shinigami", "GUN"}};

/* group g and everything under it drawn by no shape (its visibility alone isn't enough: an animation's visibility
 * steps add to it, and D_9B's first one takes 1 off, which from 0 would show it) */
static int unshapeSubtree(unsigned char* m, uint32_t groups, int32_t count, int32_t g, int depth) {
    unsigned char* e;
    int32_t c;
    int n = 0, steps;
    if (g < 0 || g >= count || depth > GEAR_DEPTH) {
        return 0;
    }
    e = m + groups + (size_t)g * 0x58;
    if ((int32_t)be32(e + 0x48) >= 0) {
        memset(e + 0x48, 0xFF, 4);
        n++;
    }
    for (c = (int32_t)be32(e + 0x44), steps = 0; c >= 0 && c < count && steps < count; steps++) {
        n += unshapeSubtree(m, groups, count, c, depth + 1);
        c = (int32_t)be32(m + groups + (size_t)c * 0x58 + 0x40);
    }
    return n;
}

int portSpmModelHideGear(unsigned char* m, size_t size) {
    uint32_t groups, vis;
    int32_t count, g;
    size_t k;
    int n = 0;
    if (m == NULL || size < 0x1B0) {
        return 0;
    }
    count = (int32_t)be32(m + 0x144);
    vis = be32(m + 0x1A0);
    groups = be32(m + 0x1A8);
    if (count <= 0 || groups >= size || (size - groups) / 0x58 < (size_t)count || vis >= size) {
        return 0;
    }
    {
        /* Texture binds with a type (0x8 of each 0x40-byte bind): in TTYD a slot its code fills (animdrv's
         * ChangeTexture), drawn without a texture until then; in Super Paper Mario its own code's (Bonechill,
         * a/e_shinigami: 92 of his 113, numbered from 90, the textures it swaps as his scales fall). Nothing here
         * fills them, so each draws the texture it names: kept, he was black but for his teeth and his eyes */
        const uint32_t binds = be32(m + 0x198), nBinds = be32(m + 0x134);
        uint32_t i;
        int typed = 0;
        for (i = 0; i < nBinds && (uint64_t)binds + (uint64_t)(i + 1) * 0x40 <= size; i++) {
            unsigned char* type = m + binds + (size_t)i * 0x40 + 0x8;
            if (be32(type) != 0) {
                memset(type, 0, 4);
                typed++;
            }
        }
        if (typed > 0) {
            printf("[spm] %.63s: %d texture binds with a type drawn as plain textures\n", (const char*)m + 0x4, typed);
        }
        n += typed;
    }
    for (g = 0; g < count; g++) {
        const char* name = (const char*)m + groups + (size_t)g * 0x58;
        for (k = 0; k < sizeof(kHelper) / sizeof(kHelper[0]); k++) {
            if (strncmp((const char*)m + 0x4, kHelper[k].model, 64) == 0 && strncmp(name, kHelper[k].group, 64) == 0) {
                const int c = unshapeSubtree(m, groups, count, g, 0);
                printf("[spm] %s: its helper %s hidden (%d shapes)\n", kHelper[k].model, kHelper[k].group, c);
                n += c;
            }
        }
        for (k = 0; k < sizeof(kGear) / sizeof(kGear[0]); k++) {
            if (strncmp(name, kGear[k], 64) == 0) {
                n += hideSubtree(m, size, groups, vis, count, g, 0);
            }
        }
        for (k = 0; k < sizeof(kShown) / sizeof(kShown[0]); k++) {
            const int32_t v = (int32_t)be32(m + groups + (size_t)g * 0x58 + 0x4C);
            if (strncmp(name, kShown[k], 64) == 0 && v >= 0 && vis + (uint32_t)v < size) {
                m[vis + (uint32_t)v] = 1;
                n++;
            }
        }
    }
    return n;
}
