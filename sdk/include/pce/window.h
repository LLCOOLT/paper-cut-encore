#pragma once
// The program's own window while the game runs: how large it is, on which screen, and whether it covers the screen. The host
// has it (host/src/window.cpp). Any thread may call these; without a window they do nothing.

#include <functional>

namespace pce {
namespace gfx {

enum WindowMode {
    WINDOW_FRAMED,
    WINDOW_BORDERLESS,   // as large as the screen and without a frame
    WINDOW_FULL_SCREEN,  // the same, and the graphics driver may give the screen to the program alone
};

/** What the window keeps for the next start, in the file of its place. */
struct WindowSettings {
    WindowMode mode = WINDOW_FRAMED;
    int screen = 0;            // where it opens: 0 where it was, else the system's screen with this number, from 1
    bool isRemembered = true;  // it opens where it was and as large as it was
    bool isOnTop = false;      // above the windows of other programs
};

/** Changes the window to these, but for the screen, which counts from the next start on. */
void SetWindowSettings(const WindowSettings& settings);

/** What the window is now: the player can also change it with Alt+Enter and F11. */
WindowMode GetWindowMode();

/** Makes the picture's part this large, or as large as the screen has room for, in the middle of the screen. Leaves full screen. */
void ResizeWindow(int width, int height);

/** Puts the window in the middle of its screen. */
void CenterWindow();

/** Between a window and the kind of full screen that the player had last. */
void ToggleFullScreen();

/** Whether the player is in this program and not in another one. True without a window. */
bool IsWindowInFront();

/** Whether the player has closed the window and the program is about to end. */
bool IsWindowClosing();

/** Runs `fn` synchronously on the platform UI/main thread (calls directly if no separate event loop is active). */
void RunOnMainThread(const std::function<void()>& fn);

/**
 * The part of the window's height that the picture has, from `top` on, 0 to 1: it is as large as fits there, in its middle.
 * In a window held upright the rest is for the on-screen controls. 0, 1: the whole window.
 */
void SetPictureArea(float top, float height);
void GetPictureArea(float* top, float* height);

/**
 * Where a place of a window of this size, from its top left, is in the picture: -1 to 1 from left to right and from the bottom
 * to the top, more outside of it. False: there is no picture.
 */
bool GetPlaceInPicture(float width, float height, float x, float y, float* atX, float* atY);

/** Thread-safe cached window pixel size (updated on the UI/main thread). False if unknown. */
bool GetWindowPixelSize(int* width, int* height);

}  // namespace gfx
}  // namespace pce
