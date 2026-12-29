/* Remaster (port/remaster.h): what its pass draws, worked out from the settings, the room's colours and the picture the
 * game hands over. The game draws it: Paper Cut's port/src/aurora/remaster_aurora.c and its settings feature.
 *
 *   - the room's palette for the area's colours: its lamps' colours, its ambient light and its fog, each as a tint of
 *     luminance 1 (the lamps' for the bright parts, the ambient light and fog for the dark), eased toward each game frame
 *     so a room change fades over about half a second;
 *   - the rim light: toward the main lamp on the screen, in the lamps' colour;
 *   - depth of field: in photo mode its own choice; in a scene for more than a third of a second, soft, focused on what
 *     the camera looks at, easing in and out; never while the player has the character. */
#include <math.h>
#include <string.h>
#include "port/labs.h"
#include "port/remaster.h"
#include "port/settings.h"

static int *sShadows, *sSsao, *sDof, *sGrading, *sRim;

static struct {
    int started;
    PortRemasterPalette pal;
    int sceneFrames;
    float sceneDof; /* 0..1, eased */
} sState;

static void declare(void) {
    if (sShadows != NULL) {
        return;
    }
    sSsao = portSettingsDeclare("remaster_ssao", 0, 0, 2);
    sDof = portSettingsDeclare("remaster_dof", 0, 0, portRemasterPhotoIsAChoice() ? 2 : 1);
    sGrading = portSettingsDeclare("remaster_grading", 0, 0, 2);
    sRim = portSettingsDeclare("remaster_rim", 0, 0, 1);
    sShadows = portSettingsDeclare("remaster_shadows", 0, 0, 1);
}

int portRemasterShadowsOn(void) {
    declare();
    return *sShadows != 0 && portLabOn("remaster"); /* (a Lab: port/labs.h) */
}

int portRemasterPassOn(void) {
    declare();
    return (*sSsao > 0 || *sDof > 0 || *sGrading > 0 || *sRim > 0) && portLabOn("remaster");
}

static float luma3(const float* c) {
    return 0.299f * c[0] + 0.587f * c[1] + 0.114f * c[2];
}

/* c as a tint of luminance 1, its colour kept to share k of it and each channel within reach */
static void asTint(const float* c, float k, float* out) {
    const float l = luma3(c);
    int i;
    for (i = 0; i < 3; i++) {
        float t = l > 0.02f ? c[i] / l : 1.0f;
        t = 1.0f + (t - 1.0f) * k;
        out[i] = t < 0.7f ? 0.7f : t > 1.35f ? 1.35f : t;
    }
}

static void roomPalette(const PortRemasterRoom* room, PortRemasterPalette* out) {
    float dark[3];
    int i;
    memcpy(dark, room->ambient, sizeof(dark));
    if (room->hasFog) {
        /* the fog's colour is the room's air: half the dark parts' tint */
        float ft[3], at[3];
        asTint(room->fog, 1.0f, ft);
        asTint(dark, 1.0f, at);
        for (i = 0; i < 3; i++) {
            dark[i] = 0.5f * (at[i] + ft[i]);
        }
    }
    asTint(dark, 0.6f, out->dark);
    asTint(room->key, 0.5f, out->light);
    asTint(room->key, 0.8f, out->rim);
}

void portRemasterStep(const PortRemasterRoom* room, int frames) {
    PortRemasterPalette target;
    float* cur = &sState.pal.dark[0];
    const float* want = &target.dark[0];
    int i;
    if (!sState.started) {
        frames = 0;
    } else {
        frames = frames < 0 || frames > 60 ? 60 : frames;
    }
    roomPalette(room, &target);
    if (!sState.started) {
        sState.pal = target;
    } else {
        for (i = 0; i < 9; i++) {
            int n;
            for (n = 0; n < frames; n++) {
                cur[i] += (want[i] - cur[i]) * 0.08f;
            }
        }
    }
    if (room->scene) {
        sState.sceneFrames += frames > 0 ? frames : 1;
    } else {
        sState.sceneFrames = 0;
    }
    for (i = 0; i < (frames > 0 ? frames : 1); i++) {
        const float to = sState.sceneFrames > 20 ? 1.0f : 0.0f;
        sState.sceneDof += to > sState.sceneDof ? 0.05f : -0.05f;
        sState.sceneDof = sState.sceneDof < 0.0f ? 0.0f : sState.sceneDof > 1.0f ? 1.0f : sState.sceneDof;
    }
    sState.started = 1;
}

const PortRemasterPalette* portRemasterPaletteNow(void) {
    return &sState.pal;
}

int portRemasterFill(const PortRemasterView* view, PortRemasterParams* p) {
    declare();
    memset(p, 0, sizeof(*p));
    p->split = view->split;
    /* (stereo: only the grading, the others' screen-locked taps would sit on the screen's plane) */
    if (*sSsao > 0 && !view->stereo) {
        p->ao = *sSsao >= 2 ? 0.9f : 0.55f;
        p->aoRadius = *sSsao >= 2 ? 26.0f : 18.0f; /* (the game's units: Mario is about 32 tall) */
    }
    if (*sRim > 0 && !view->stereo) {
        const float sx = view->light2d[0], sy = view->light2d[1];
        const float len = sqrtf(sx * sx + sy * sy);
        if (len > 1e-3f) {
            p->light2d[0] = sx / len;
            p->light2d[1] = sy / len;
        }
        p->rim = 0.35f;
        memcpy(p->rimColor, sState.pal.rim, sizeof(p->rimColor));
    }
    if (*sDof > 0 && !view->stereo) {
        if (view->photoDof > 0) {
            p->dof = view->photoDof >= 2 ? 11.0f : 6.0f;
            p->focus[0] = view->focus[0];
            p->focus[1] = view->focus[1];
        } else if (*sDof == 1 && sState.sceneDof > 0.0f && !p->split && view->targetDistance > 1.0f) {
            p->dof = 5.0f * sState.sceneDof;
            p->focusDepth = view->targetDistance;
        }
    }
    if (*sGrading > 0) {
        const int strong = *sGrading >= 2;
        p->grade = strong ? 1.0f : 0.6f;
        memcpy(p->shadowTint, sState.pal.dark, sizeof(p->shadowTint));
        memcpy(p->lightTint, sState.pal.light, sizeof(p->lightTint));
        p->saturation = strong ? 1.15f : 1.08f;
        p->contrast = strong ? 0.25f : 0.12f;
    }
    return p->ao > 0.0f || p->rim > 0.0f || p->dof > 0.0f || p->grade > 0.0f;
}
