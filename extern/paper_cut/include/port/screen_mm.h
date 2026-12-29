#ifndef PORT_SCREEN_MM_H
#define PORT_SCREEN_MM_H

/* The screen's real size for a window of the program's choice (core/src/aurora/screen_mm_aurora.c);
 * portLayoutPointsPerMm (port/layout.h) is the one for the window the game is in. */

#ifdef __cplusplus
extern "C" {
#endif

struct SDL_Window;
/* Window points a millimetre on the screen this window is on; NULL: a guess for this system. */
float portScreenPointsPerMm(struct SDL_Window* window);
/* portTouchDevice's safe area: its left, top, right and bottom insets in points, all 0 without it. */
void portTouchDeviceInsets(float out[4]);

#ifdef __cplusplus
}
#endif

#endif
