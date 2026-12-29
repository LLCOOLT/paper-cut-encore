/* How the free camera turns: core/include/port/free_camera.h. */
#include "port/free_camera.h"
#include "port/settings.h"

#include <math.h>
#include <stddef.h>

#define DEG(d) ((d) * 0.017453292f)

/* The free camera's reach: to either side, and with the stick up (in) and
 * down (out and higher). */
#define FREE_YAW DEG(35.0f)
#define FREE_PITCH_IN DEG(-6.0f)
#define FREE_PITCH_OUT DEG(12.0f)
#define FREE_ZOOM_IN 0.6f
#define FREE_ZOOM_OUT 1.45f
/* how fast it follows the stick and eases back (per second) */
#define FREE_EASE 7.0f
/* the stick's dead zone and full tilt */
#define STICK_DEAD 12.0f
#define STICK_FULL 72.0f

static int *sFreeCam, *sMirror, *sMouseCam, *sMouseSpeed, *sMouseInvert;

/* the mouse's part of the free camera, as the stick's axes (-1..1): it stays
 * where the mouse leaves it (mouse-look), and eases back with the stick's
 * when Mario hasn't the controls */
static float sMouseX, sMouseY;

static void declare(void) {
    if (sFreeCam == NULL) {
        sFreeCam = portSettingsDeclare("free_camera", 0, 0, 1);
        sMirror = portSettingsDeclare("mirror_mode", 0, 0, 1);
        sMouseCam = portSettingsDeclare("mouse_camera", 1, 0, 1);
        sMouseSpeed = portSettingsDeclare("mouse_camera_speed", 5, 1, 10);
        sMouseInvert = portSettingsDeclare("mouse_camera_invert", 0, 0, 1);
    }
}

int portFreeCameraOn(void) {
    declare();
    return *sFreeCam != 0;
}

int portMirrorMode(void) {
    declare();
    return *sMirror != 0;
}

int portMouseCameraOn(void) {
    declare();
    return *sMouseCam != 0;
}

int portMouseCameraSpeed(void) {
    declare();
    return *sMouseSpeed;
}

int portMouseCameraInvert(void) {
    declare();
    return *sMouseInvert != 0;
}

static float clamp1(float v) {
    return v > 1.0f ? 1.0f : v < -1.0f ? -1.0f : v;
}

float portFreeCameraAxis(float v) {
    if (v > -STICK_DEAD && v < STICK_DEAD) {
        return 0.0f;
    }
    return clamp1((v > 0.0f ? v - STICK_DEAD : v + STICK_DEAD) / (STICK_FULL - STICK_DEAD));
}

void portFreeCameraMouse(float dx, float dy) {
    /* at 5, about 400 pixels from the middle to the free camera's reach */
    const float k = (float)portMouseCameraSpeed() * 0.0005f;
    sMouseX = clamp1(sMouseX + dx * k);
    /* up: in and lower, as the stick up (inverted: as the stick down) */
    sMouseY = clamp1(sMouseY + (*sMouseInvert ? dy : -dy) * k);
}

void portFreeCameraMouseCentre(void) {
    sMouseX = sMouseY = 0.0f;
}

void portFreeCameraMouseAt(float* x, float* y) {
    *x = sMouseX;
    *y = sMouseY;
}

/* v toward to, by k (0..1) */
static float ease(float v, float to, float k) {
    return v + (to - v) * k;
}

void portFreeCameraStep(PortFreeCamera* cam, int control, float x, float y, float dt) {
    float toYaw = 0.0f, toPitch = 0.0f, toZoom = 1.0f, k;
    declare();
    if (control) {
        if (!*sMouseCam) {
            sMouseX = sMouseY = 0.0f;
        }
        x = clamp1(x + sMouseX);
        y = clamp1(y + sMouseY);
        if (*sMirror) {
            x = -x; /* the picture's right */
        }
        toYaw = x * FREE_YAW;
        toPitch = y > 0.0f ? y * FREE_PITCH_IN : -y * FREE_PITCH_OUT;
        toZoom = y > 0.0f ? 1.0f + y * (FREE_ZOOM_IN - 1.0f) : 1.0f - y * (FREE_ZOOM_OUT - 1.0f);
    } else {
        sMouseX = sMouseY = 0.0f; /* a scene or a menu: back to the game's camera, as the stick's */
    }
    k = 1.0f - expf(-dt * FREE_EASE);
    cam->yaw = ease(cam->yaw, toYaw, k);
    cam->pitch = ease(cam->pitch, toPitch, k);
    cam->zoom = ease(cam->zoom, toZoom, k);
}

void portFreeCameraReset(PortFreeCamera* cam) {
    cam->yaw = cam->pitch = 0.0f;
    cam->zoom = 1.0f;
    sMouseX = sMouseY = 0.0f;
}

int portFreeCameraMoved(const PortFreeCamera* cam) {
    return fabsf(cam->yaw) >= 0.0005f || fabsf(cam->pitch) >= 0.0005f || fabsf(cam->zoom - 1.0f) >= 0.0005f;
}
