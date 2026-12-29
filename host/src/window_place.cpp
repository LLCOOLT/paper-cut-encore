#include "window_place.h"

#if defined(PCE_USE_SDL3)
#include <SDL3/SDL_video.h>
#include <stdio.h>
#include <stdlib.h>

#include <algorithm>

namespace pce {
namespace gfx {
namespace {

/** A screen without its task bar, dock and menu bar. */
SDL_Rect GetWorkArea(SDL_DisplayID screen) {
    SDL_Rect area = {0, 0, 1280, 720};
    if (!SDL_GetDisplayUsableBounds(screen, &area) || area.w <= 0 || area.h <= 0) {
        SDL_GetDisplayBounds(screen, &area);
    }
    return area;
}

void PutInMiddle(SDL_Window* window, const SDL_Rect& area, int width, int height) {
    int top = 0, left = 0, bottom = 0, right = 0;  // the frame, which SDL's sizes and places leave out
    SDL_GetWindowBordersSize(window, &top, &left, &bottom, &right);
    SDL_SetWindowSize(window, width, height);
    SDL_SetWindowPosition(window, area.x + left + (area.w - left - right - width) / 2, area.y + top + (area.h - top - bottom - height) / 2);
}

}  // namespace

void ReadPlace(const std::string& path, WindowPlace* place, WindowSettings* settings, WindowMode* fullScreenMode) {
    FILE* const file = path.empty() ? nullptr : fopen(path.c_str(), "r");
    if (file == nullptr) {
        return;
    }
    WindowPlace read;
    int isMaximized = 0, mode, fullMode, screen, isRemembered, isOnTop;
    const int count = fscanf(file, "%d %d %d %d %d %d %d %d %d %d", &read.x, &read.y, &read.width, &read.height, &isMaximized, &mode,
                             &fullMode, &screen, &isRemembered, &isOnTop);
    fclose(file);
    if (count >= 5 && read.width >= 160 && read.height >= 90 && read.width <= 32767 && read.height <= 32767 && abs(read.x) <= 100000 &&
        abs(read.y) <= 100000) {
        *place = read;
        place->isMaximized = isMaximized != 0;
    }
    if (count == 10) {
        *fullScreenMode = fullMode == WINDOW_FULL_SCREEN ? WINDOW_FULL_SCREEN : WINDOW_BORDERLESS;
        settings->mode = mode == WINDOW_FRAMED ? WINDOW_FRAMED : *fullScreenMode;
        settings->screen = screen;
        settings->isRemembered = isRemembered != 0;
        settings->isOnTop = isOnTop != 0;
    }
}

void WritePlace(const std::string& path, const WindowPlace& place, const WindowSettings& settings, WindowMode fullScreenMode) {
    FILE* const file = path.empty() || place.width <= 0 ? nullptr : fopen(path.c_str(), "w");
    if (file == nullptr) {
        return;
    }
    fprintf(file, "%d %d %d %d %d\n", place.x, place.y, place.width, place.height, place.isMaximized ? 1 : 0);
    fprintf(file, "%d %d %d %d %d\n", settings.mode, fullScreenMode, settings.screen, settings.isRemembered ? 1 : 0, settings.isOnTop ? 1 : 0);
    fclose(file);
}

bool IsOnScreen(const WindowPlace& place) {
    const SDL_Rect bar = {place.x + 40, place.y, std::max(1, place.width - 80), 30};
    int count = 0;
    SDL_DisplayID* const screens = SDL_GetDisplays(&count);
    bool isOn = false;
    for (int i = 0; i < count && !isOn; i++) {
        const SDL_Rect area = GetWorkArea(screens[i]);
        isOn = SDL_HasRectIntersection(&bar, &area);
    }
    SDL_free(screens);
    return isOn;
}

void NotePlace(SDL_Window* window, WindowPlace* place) {
    const SDL_WindowFlags flags = SDL_GetWindowFlags(window);
    if ((flags & (SDL_WINDOW_FULLSCREEN | SDL_WINDOW_MINIMIZED)) != 0) {
        return;
    }
    place->isMaximized = (flags & SDL_WINDOW_MAXIMIZED) != 0;
    if (!place->isMaximized) {
        SDL_GetWindowPosition(window, &place->x, &place->y);
        SDL_GetWindowSize(window, &place->width, &place->height);
    }
}

void MoveToScreen(SDL_Window* window, int number) {
    int count = 0;
    SDL_DisplayID* const screens = SDL_GetDisplays(&count);
    const SDL_DisplayID screen = number >= 1 && number <= count ? screens[number - 1] : 0;
    SDL_free(screens);
    if (screen == 0 || screen == SDL_GetDisplayForWindow(window)) {
        return;  // where it was; also when that screen isn't connected now
    }
    const bool isMaximized = (SDL_GetWindowFlags(window) & SDL_WINDOW_MAXIMIZED) != 0;
    if (isMaximized) {
        SDL_RestoreWindow(window);
    }
    int width = 0, height = 0;
    SDL_GetWindowSize(window, &width, &height);
    const SDL_Rect area = GetWorkArea(screen);
    PutInMiddle(window, area, std::min(width, area.w), std::min(height, area.h));
    if (isMaximized) {
        SDL_MaximizeWindow(window);
    }
}

void ResizeInScreen(SDL_Window* window, int width, int height) {
    if ((SDL_GetWindowFlags(window) & SDL_WINDOW_MAXIMIZED) != 0) {
        SDL_RestoreWindow(window);
    }
    int top = 0, left = 0, bottom = 0, right = 0;
    SDL_GetWindowBordersSize(window, &top, &left, &bottom, &right);
    const SDL_Rect area = GetWorkArea(SDL_GetDisplayForWindow(window));
    const double share = std::min({1.0, static_cast<double>(area.w - left - right) / width, static_cast<double>(area.h - top - bottom) / height});
    PutInMiddle(window, area, static_cast<int>(width * share), static_cast<int>(height * share));
}

void CenterOnScreen(SDL_Window* window) {
    if ((SDL_GetWindowFlags(window) & (SDL_WINDOW_FULLSCREEN | SDL_WINDOW_MAXIMIZED)) != 0) {
        return;
    }
    int width = 0, height = 0;
    SDL_GetWindowSize(window, &width, &height);
    PutInMiddle(window, GetWorkArea(SDL_GetDisplayForWindow(window)), width, height);
}

void ApplyMode(SDL_Window* window, WindowMode mode) {
    if (mode != WINDOW_FRAMED) {
        // Without a mode of its own SDL's full screen is a window as large as the screen.
        const SDL_DisplayMode* const own = mode == WINDOW_FULL_SCREEN ? SDL_GetDesktopDisplayMode(SDL_GetDisplayForWindow(window)) : nullptr;
        if (!SDL_SetWindowFullscreenMode(window, own)) {
            fprintf(stderr, "[window] this screen can't be taken alone: %s\n", SDL_GetError());
        }
    }
    SDL_SetWindowFullscreen(window, mode != WINDOW_FRAMED);
}

}  // namespace gfx
}  // namespace pce
#endif
