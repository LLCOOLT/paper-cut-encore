#ifndef PORT_VIEW_LENS_H
#define PORT_VIEW_LENS_H
/* A camera's lens for the map editor and the marks over the picture (port/include/port/view.h): a point in the
 * camera's own space to its place in the picture and back, and the picture's place in the window. No game in it: t is
 * the tangent of half the field of view up and down, aspect the picture's, mirrored nonzero in mirror mode. */

#ifdef __cplusplus
extern "C" {
#endif

/* The point (x right, y up, z toward the viewer) as 0-1 across the picture from its top left; 0 behind the eye. */
static inline int portLensProject(float vx, float vy, float vz, float t, float aspect, int mirrored, float* sx,
                                  float* sy) {
    float x, y;
    if (vz > -1.0f) {
        return 0; /* (behind the eye) */
    }
    x = vx / (-vz * t * aspect);
    y = vy / (-vz * t);
    if (mirrored) {
        x = -x;
    }
    *sx = 0.5f + 0.5f * x;
    *sy = 0.5f - 0.5f * y;
    return 1;
}

/* The way through a point of the picture, in the camera's space (not of length 1). */
static inline void portLensRay(float sx, float sy, float t, float aspect, int mirrored, float dir[3]) {
    dir[0] = (sx * 2.0f - 1.0f) * t * aspect * (mirrored ? -1.0f : 1.0f);
    dir[1] = (1.0f - sy * 2.0f) * t;
    dir[2] = -1.0f;
}

/* The picture's place in a window of w x h (left, top, width, height): as large as it fits, in the middle. */
static inline void portLensPicture(float w, float h, float aspect, float rect[4]) {
    float pw = w, ph = h;
    if (h > 0.0f && w / h > aspect) {
        pw = h * aspect; /* (pillarboxed) */
    } else if (aspect > 0.0f) {
        ph = w / aspect;
    }
    rect[0] = (w - pw) * 0.5f;
    rect[1] = (h - ph) * 0.5f;
    rect[2] = pw;
    rect[3] = ph;
}

#ifdef __cplusplus
}
#endif

#endif
