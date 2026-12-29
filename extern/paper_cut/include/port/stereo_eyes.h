#ifndef PORT_STEREO_EYES_H
#define PORT_STEREO_EYES_H
/* Stereoscopic 3D's settings (Graphics > Stereoscopic 3D: core/settings/features/stereo.cpp) and how far the two eyes
 * are apart, with no game in it. Paper Cut's cameras by it: port/src/aurora/stereo_aurora.c; Paper Cut Encore's:
 * features/stereo_3d. */

#ifdef __cplusplus
extern "C" {
#endif

enum {
    PORT_STEREO_OFF,
    PORT_STEREO_SBS,       /* side by side, each eye keeping its shape (letterboxed in its half) */
    PORT_STEREO_SBS_HALF,  /* side by side, each eye squeezed to half the width (3D TVs) */
    PORT_STEREO_TB,        /* top and bottom, each eye keeping its shape */
    PORT_STEREO_TB_HALF,   /* top and bottom, each eye squeezed to half the height */
    PORT_STEREO_RED_CYAN,  /* anaglyph: left red, right cyan */
    PORT_STEREO_GREEN_MAGENTA,
    PORT_STEREO_MODES
};

/* The setting (stereo_3d): a PORT_STEREO_ mode. */
int portStereoMode(void);
/* From how far away what the camera looks at is: the screen's distance, and half the eyes' separation (the right eye
 * that far to the right, the left one to the left), all in the camera's own units. */
void portStereoMeasure(float target, float* screen, float* half);

#ifdef __cplusplus
}
#endif

#endif
