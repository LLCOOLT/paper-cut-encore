/* Super Paper Mario's models of Play as's picks, with Mario's animations (core/include/port/spm_playas_make.h). */
#include "port/spm_playas_make.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "port/anim_check.h"
#include "port/anim_recipe.h"
#include "port/luigi.h"
#include "port/spm.h"

#include "spm_playas_luigi.inc"
#include "spm_playas_peach.inc"
#include "spm_playas_bowser.inc"

#define MODEL_MAX (8u << 20)

/* the sizes: c_luigi 24.25 / p_luigi 23.5, c_peach 27.0 / p_peach 27.25, c_koopa 43.25 / p_kuppa 37.0 */
static const struct {
    const PortRecipe* recipe;
    const char* as;
    float scale;
} kPicks[PORT_PLAY_AS_COUNT] = {
    {NULL, NULL, 1.0f},
    {&kSpmLuigiRecipe, "spm_pc_p_luigi", 1.032f},
    {&kSpmPeachRecipe, "spm_pc_p_peach", 0.991f},
    {&kSpmBowserRecipe, "spm_pc_p_kuppa", 1.169f},
};

static int ok(int chr) {
    return chr > PORT_PLAY_AS_MARIO && chr < PORT_PLAY_AS_COUNT;
}

const char* portSpmPlayAsName(int chr) {
    return ok(chr) ? kPicks[chr].as : NULL;
}

int portSpmPlayAsOfName(const char* name) {
    int i;
    for (i = 0; name != NULL && i < PORT_PLAY_AS_COUNT; i++) {
        if (ok(i) && strcmp(name, kPicks[i].as) == 0) {
            return i;
        }
    }
    return 0;
}

float portSpmPlayAsScale(int chr) {
    return ok(chr) ? kPicks[chr].scale : 1.0f;
}

/* the recipe's own animations are checked strictly (anim_check.h) */
static int ours(const char* name, void* user) {
    return portAnimRecipeHas((const PortRecipe*)user, name);
}

static uint8_t* loadModel(const char* model, uint32_t* size) {
    char path[64];
    size_t n = 0;
    uint8_t* d;
    snprintf(path, sizeof(path), "a/%s", model);
    d = (uint8_t*)portSpmLoad(path, MODEL_MAX, &n);
    *size = (uint32_t)n;
    return d;
}

uint8_t* portSpmPlayAsMake(int chr, uint32_t* size, char* why, size_t whySize) {
    const PortRecipe* r = ok(chr) ? kPicks[chr].recipe : NULL;
    uint8_t *m, *out = NULL;
    uint32_t mSize = 0;
    if (r == NULL) {
        return NULL;
    }
    m = loadModel(r->model, &mSize);
    if (m == NULL || mSize < 0x1B0) {
        snprintf(why, whySize, "no a/%s on the linked disc", r->model);
        free(m);
        return NULL;
    }
    portAnimRecipeSetLoader(loadModel);
    if (!portAnimRecipeMake(m, mSize, r, kPicks[chr].as, &out, size, why, whySize)) {
        free(m);
        return NULL;
    }
    free(m);
    portSpmModelHideGear(out, *size);
    if (!portAnimCheckModel(out, *size, ours, (void*)r, why, whySize)) {
        free(out);
        return NULL;
    }
    printf("[spm-playas] a/%s: %d animations of Mario's made\n", r->model, r->nAnims);
    fflush(stdout);
    return out;
}
