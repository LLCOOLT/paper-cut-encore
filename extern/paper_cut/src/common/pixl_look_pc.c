/* A Pixl's look over its model (port/include/port/pixl.h): the animation, the preset motion and the transform that a script or a
 * field ability puts on it, in battle and on the field. Shared: Paper Cut's pixl_core_pc.c and Encore's drawing both read it. */
#include "port/pixl.h"
#include "port/spm.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

typedef struct {
    char anim[16];  /* the override ("" none) */
    int loop;
    int ended;      /* a once-played override reached its end (spm_pixl_party_pc.c tells: pixlAnimEnded) */
    int fx;         /* PIXL_FX_* preset */
    int fxT;        /* its frames */
    float raw[9];   /* rx ry rz sx sy sz ox oy oz on top (scales as 0 = 1) */
} Look;

/* [battle][host]; hosts 8 and 9 on the field: players 3 and 4's companions, whose look is their own, never their host's */
#define LOOKS (PIXL_LOOK_COMPANION + 3)
static Look sLook[2][LOOKS];

static Look* look(int host, int battle) {
    return host >= 1 && host < LOOKS ? &sLook[battle ? 1 : 0][host] : NULL;
}

static void lookAnim(Look* l, const char* anim, int loop) {
    if (l == NULL) {
        return;
    }
    snprintf(l->anim, sizeof(l->anim), "%s", anim != NULL ? anim : "");
    l->loop = loop;
    l->ended = 0;
}

static void lookFx(Look* l, int fx) {
    if (l != NULL) {
        l->fx = fx > 0 && fx < PIXL_FX_COUNT ? fx : 0;
        l->fxT = 0;
    }
}

static void lookRaw(Look* l, const float v[9]) {
    if (l != NULL) {
        memcpy(l->raw, v, sizeof(l->raw));
    }
}

/* (pixl_battle_pc.c's user functions) */
void pixlLookAnim(int host, int battle, const char* anim, int loop) {
    lookAnim(look(host, battle), anim, loop);
}
int pixlLookEnded(int host, int battle) {
    const Look* l = look(host, battle);
    return l == NULL || l->anim[0] == '\0' || l->ended;
}
void pixlLookFx(int host, int battle, int fx) {
    lookFx(look(host, battle), fx);
}
void pixlLookRaw(int host, int battle, const float v[9]) {
    lookRaw(look(host, battle), v);
}
/* the look back to plain: no override, no preset, no transform on top. A battle move's end (pixlBtlAnim with no
   anim, every Pixl's end) and a move cut short: a pose a move set on top (Thoreau's air grab rolls him 90 degrees)
   never outlives the move ("after one of the attacks thoreau disappeared": he stayed rolled on his
   side, low behind the stage's bush) */
void pixlLookReset(int host, int battle) {
    Look* l = look(host, battle);
    if (l != NULL) {
        memset(l, 0, sizeof(*l));
    }
}

/* the look in words, for a log line (pixlBtlAfterMove's "a look still on top") */
void pixlLookDescribe(int host, int battle, char* out, size_t size) {
    const Look* l = look(host, battle);
    if (l == NULL) {
        snprintf(out, size, "none");
        return;
    }
    snprintf(out, size, "anim '%s', fx %d at %d, raw r %.0f %.0f %.0f s %.2f %.2f %.2f o %.1f %.1f %.1f", l->anim,
             l->fx, l->fxT, l->raw[0], l->raw[1], l->raw[2], l->raw[3], l->raw[4], l->raw[5], l->raw[6], l->raw[7],
             l->raw[8]);
}

static int letterKind(const char* want) {
    /* the kind letter as spm_pixl_party_pc.c finds it (kindOf): the first capital followed by "_<digit>" or a digit
       right after a "_" */
    const char* p;
    for (p = want; *p != '\0'; p++) {
        if (p[0] >= 'A' && p[0] <= 'Z' && (p == want || p[-1] == '_') &&
            ((p[1] == '_' && p[2] >= '0' && p[2] <= '9') || (p[1] >= '0' && p[1] <= '9'))) {
            return p[0];
        }
    }
    return 0;
}

int pixlLookAnimNow(int host, int battle, const char** anim, int* loop) {
    const Look* l = look(host, battle);
    if (l == NULL || l->anim[0] == '\0') {
        return 0;
    }
    *anim = l->anim;
    *loop = l->loop;
    return 1;
}

int pixlAnimFor(int host, int battle, const char* want, const char** anim, int* fx, int* override) {
    const Look* l = look(host, battle);
    *anim = NULL;
    *fx = 0;
    *override = 0;
    if (l != NULL && l->anim[0] != '\0') {
        *anim = l->anim;
        *override = l->loop ? 1 : 2;
        return 1;
    }
    return pixlAnimOf(host >= 1 && host <= 7 ? portSpmPixlOnHost(host) : 0, want, anim, fx);
}

int pixlAnimOf(int which, const char* want, const char** anim, int* fx) {
    const PixlDef* d = pixlDef(which);
    int i, k;
    *anim = NULL;
    *fx = 0;
    if (d == NULL || d->anims == NULL || want == NULL) {
        return 0;
    }
    for (i = 0; i < d->animCount; i++) { /* a whole name first */
        if (d->anims[i].want != NULL && d->anims[i].want[1] != '\0' && !strcmp(d->anims[i].want, want)) {
            *anim = d->anims[i].anim;
            *fx = d->anims[i].fx;
            return 1;
        }
    }
    k = letterKind(want);
    for (i = 0; k != 0 && i < d->animCount; i++) {
        if (d->anims[i].want != NULL && d->anims[i].want[0] == k && d->anims[i].want[1] == '\0') {
            *anim = d->anims[i].anim;
            *fx = d->anims[i].fx;
            return 1;
        }
    }
    return 0;
}

/* the stand-in's once-played override reached its end (spm_pixl_party_pc.c) */
void pixlAnimEnded(int host, int battle) {
    Look* l = look(host, battle);
    if (l != NULL && l->anim[0] != '\0' && !l->loop) {
        l->ended = 1;
    }
}

/* a preset at frame t: rx ry rz (degrees) sx sy sz ox oy oz; returns 0 when a one-shot preset is over */
static int preset(int fx, int t, float v[9]) {
    const float pi = 3.14159265f;
    float k;
    v[0] = v[1] = v[2] = v[6] = v[7] = v[8] = 0.0f;
    v[3] = v[4] = v[5] = 1.0f;
    switch (fx) {
        case PIXL_FX_BOB:
            v[7] = 3.0f * sinf((float)t * 2.0f * pi / 90.0f);
            return 1;
        case PIXL_FX_FLINCH:
            if (t >= 20) {
                return 0;
            }
            k = 1.0f - (float)t / 20.0f;
            v[3] = 1.0f + 0.25f * k;
            v[4] = 1.0f - 0.25f * k;
            v[6] = 4.0f * k * sinf((float)t * pi * 0.9f);
            v[2] = -12.0f * k;
            return 1;
        case PIXL_FX_SPIN:
            v[1] = 360.0f * (float)(t % 20) / 20.0f;
            return 1;
        case PIXL_FX_SPIN_FAST:
            v[1] = 360.0f * (float)(t % 8) / 8.0f;
            return 1;
        case PIXL_FX_SQUASH:
            if (t >= 12) {
                return 0;
            }
            k = sinf((float)t / 12.0f * pi);
            v[4] = t < 6 ? 1.0f - 0.35f * k : 1.0f + 0.15f * k;
            v[3] = v[5] = t < 6 ? 1.0f + 0.25f * k : 1.0f - 0.08f * k;
            return 1;
        case PIXL_FX_STRETCH:
            if (t >= 8) {
                return 0;
            }
            k = sinf((float)t / 8.0f * pi);
            v[4] = 1.0f + 0.3f * k;
            v[3] = v[5] = 1.0f - 0.15f * k;
            return 1;
        case PIXL_FX_WOBBLE:
            v[2] = 15.0f * sinf((float)t * 2.0f * pi / 30.0f);
            v[0] = 8.0f * sinf((float)t * 2.0f * pi / 45.0f);
            return 1;
        case PIXL_FX_KO:
            k = t >= 30 ? 1.0f : (float)t / 30.0f;
            v[2] = 80.0f * k;
            v[7] = -10.0f * k;
            return 1;
        case PIXL_FX_SHAKE:
            v[6] = 1.5f * sinf((float)t * pi * 0.8f);
            v[8] = 1.0f * cosf((float)t * pi * 0.6f);
            return 1;
        case PIXL_FX_TILT_FWD:
            v[2] = -20.0f;
            return 1;
        case PIXL_FX_FLASH: /* (a pop: the game's own flash is the material's; this is the shape's) */
            if (t >= 10) {
                return 0;
            }
            v[3] = v[4] = v[5] = 1.0f + 0.12f * sinf((float)t / 10.0f * pi);
            return 1;
        default:
            return 0;
    }
}

/* the transform on top of a look: mtx (3x4, row-major as Mtx); 0 if none */
static int lookMtx(const Look* l, int mapFx, float mtx[3][4]) {
    float v[9], p[9];
    int i, fx;
    if (l == NULL) {
        return 0;
    }
    for (i = 0; i < 9; i++) {
        v[i] = l->raw[i];
    }
    for (i = 3; i < 6; i++) {
        if (v[i] == 0.0f) {
            v[i] = 1.0f;
        }
    }
    fx = l->fx != 0 ? l->fx : mapFx;
    if (fx != 0 && preset(fx, l->fxT, p)) {
        for (i = 0; i < 3; i++) {
            v[i] += p[i];
            v[3 + i] *= p[3 + i];
            v[6 + i] += p[6 + i];
        }
    }
    if (v[0] == 0.0f && v[1] == 0.0f && v[2] == 0.0f && v[3] == 1.0f && v[4] == 1.0f && v[5] == 1.0f &&
        v[6] == 0.0f && v[7] == 0.0f && v[8] == 0.0f) {
        return 0;
    }
    {
        const float d = 3.14159265f / 180.0f;
        const float cx = cosf(v[0] * d), sx = sinf(v[0] * d), cy = cosf(v[1] * d), sy = sinf(v[1] * d),
                    cz = cosf(v[2] * d), sz = sinf(v[2] * d);
        /* R = Rz * Ry * Rx, then scaled per axis (columns), then the offset */
        const float r[3][3] = {{cz * cy, cz * sy * sx - sz * cx, cz * sy * cx + sz * sx},
                               {sz * cy, sz * sy * sx + cz * cx, sz * sy * cx - cz * sx},
                               {-sy, cy * sx, cy * cx}};
        int a, b;
        for (a = 0; a < 3; a++) {
            for (b = 0; b < 3; b++) {
                mtx[a][b] = r[a][b] * v[3 + b];
            }
            mtx[a][3] = v[6 + a];
        }
    }
    return 1;
}

/* the transform on top of the Pixl's model for host's place */
int pixlLookMtx(int host, int battle, int mapFx, float mtx[3][4]) {
    return lookMtx(look(host, battle), mapFx, mtx);
}

static void lookStepOne(Look* l) {
    float p[9];
    if (l->fx != 0) {
        l->fxT++;
        if (!preset(l->fx, l->fxT, p)) {
            l->fx = 0; /* (a one-shot preset over) */
        }
    }
}

void pixlLookStep(void) {
    int b, h;
    for (b = 0; b < 2; b++) {
        for (h = 1; h < LOOKS; h++) {
            lookStepOne(&sLook[b][h]);
        }
    }
}

void pixlLookClear(int battle) {
    memset(sLook[battle ? 1 : 0], 0, sizeof(sLook[0]));
}
