#pragma once
// Where SDL's window is on the desktop and what it keeps for the next start (Linux and Mac; window.cpp does the same for
// Windows with the system's own functions). The file is the same on all of them: the place and size in the first line, the
// window's settings in the second.
#include <string>

#include "pce/window.h"

struct SDL_Window;

namespace pce {
namespace gfx {

struct WindowPlace {
    int x = 0, y = 0, width = 0, height = 0;  // as a window with a frame; no width: not known
    bool isMaximized = false;
};

/** What the last window kept. What the file doesn't have stays as it is. */
void ReadPlace(const std::string& path, WindowPlace* place, WindowSettings* settings, WindowMode* fullScreenMode);
void WritePlace(const std::string& path, const WindowPlace& place, const WindowSettings& settings, WindowMode fullScreenMode);

/** Whether the window's top edge would be on a screen: elsewhere nobody could move it. */
bool IsOnScreen(const WindowPlace& place);

/** Takes the window's place now; in full screen, maximized or minimized the one it had before stays. */
void NotePlace(SDL_Window* window, WindowPlace* place);

/** Moves the window to the system's screen with this number, from 1, if there is one and it isn't there. */
void MoveToScreen(SDL_Window* window, int number);

/** Makes the picture's part this large, or as large as the screen has room for, in the middle of the screen. */
void ResizeInScreen(SDL_Window* window, int width, int height);
void CenterOnScreen(SDL_Window* window);

/** With or without a frame; WINDOW_FULL_SCREEN gives the screen to the program alone, in the desktop's own mode. */
void ApplyMode(SDL_Window* window, WindowMode mode);

}  // namespace gfx
}  // namespace pce
