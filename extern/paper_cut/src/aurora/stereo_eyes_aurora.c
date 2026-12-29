/* How far the eyes of Stereoscopic 3D are apart: core/include/port/stereo_eyes.h. */
#include "port/stereo_eyes.h"
#include "port/settings.h"

#include <stddef.h>

/* half the eyes' separation at 100% depth, as a share of the screen distance */
#define MAX_SEPARATION 0.03f

static int* sMode;
static int* sDepth;
static int* sScreen;

static void declare(void) {
    if (sMode == NULL) {
        sMode = portSettingsDeclare("stereo_3d", 0, 0, PORT_STEREO_MODES - 1);
        sDepth = portSettingsDeclare("stereo_depth", 50, 0, 100);
        sScreen = portSettingsDeclare("stereo_screen", 100, 50, 200);
    }
}

int portStereoMode(void) {
    declare();
    return *sMode > 0 && *sMode < PORT_STEREO_MODES ? *sMode : PORT_STEREO_OFF;
}

void portStereoMeasure(float target, float* screen, float* half) {
    declare();
    if (!(target > 1.0f && target < 100000.0f)) {
        target = 500.0f; /* (no target in front of the camera) */
    }
    *screen = target * (float)*sScreen / 100.0f;
    *half = *screen * MAX_SEPARATION * (float)*sDepth / 100.0f;
}
