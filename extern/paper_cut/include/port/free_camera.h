#ifndef PORT_FREE_CAMERA_H
#define PORT_FREE_CAMERA_H
/* The free camera's and mirror mode's settings and the way the free camera turns, with no game in it: how far the
 * right stick and the mouse turn, raise and move it, and how it eases there and back. The game's side
 * (port/src/common/view_pc.c, Paper Cut Encore's features/free_camera) says when Mario has the controls and turns its
 * own camera by the result.
 *
 *   free_camera          the right stick turns the camera around Mario (off by default)
 *   mouse_camera         the mouse turns it too (on), mouse_camera_speed 1-10 (5), mouse_camera_invert (off)
 *   mirror_mode          the world flipped left to right (off) */

#ifdef __cplusplus
extern "C" {
#endif

typedef struct PortFreeCamera {
    float yaw, pitch; /* radians around Mario's middle; pitch: positive, the eye higher */
    float zoom;       /* the eye's distance from it, times */
} PortFreeCamera;

int portFreeCameraOn(void);
int portMirrorMode(void);
int portMouseCameraOn(void); /* (the row alone: it turns nothing while the free camera is off) */
int portMouseCameraSpeed(void);
int portMouseCameraInvert(void);

/* A stick's axis (72: full tilt) as -1..1 past its dead zone. */
float portFreeCameraAxis(float v);
/* A move of the mouse, y down: kept, so the camera stays where the mouse leaves it. */
void portFreeCameraMouse(float dx, float dy);
void portFreeCameraMouseCentre(void);
/* the mouse's part now, as a stick's axes (y: up is positive) */
void portFreeCameraMouseAt(float* x, float* y);

/* One step of dt seconds. x and y: the stick's axes, up positive; control: Mario walks where the stick says (else the
 * camera eases back to the game's own). */
void portFreeCameraStep(PortFreeCamera* cam, int control, float x, float y, float dt);
/* At the game's own camera at once (off, a battle, another room). */
void portFreeCameraReset(PortFreeCamera* cam);
/* It is away from the game's own. */
int portFreeCameraMoved(const PortFreeCamera* cam);

#ifdef __cplusplus
}
#endif

#endif
