#include "shared/windows_headers.h"  // before SDL, which brings the processor's own instructions

#include "touch_screen.h"

#include <SDL3/SDL.h>

#include <algorithm>
#include <cmath>

#include "hud/hud.h"
#include "pce/display.h"
#include "pce/window.h"
#include "port/screen_mm.h"
#include "port/settings.h"
#include "wide_picture/wide_picture.h"

namespace pce {
namespace paper_cut {
namespace {

struct Safe {
    float left = 0.0f, top = 0.0f, right = 0.0f, bottom = 0.0f;  // from the window's sides, in points
};

/** The window's size in points, how fine they are, and what a notch, round corners or the home indicator take. */
bool ReadWindow(TouchScreen* screen, Safe* safe) {
    int pixelsWide = 0, pixelsHigh = 0;
    if (!gfx::GetWindowSize(&pixelsWide, &pixelsHigh)) {
        return false;
    }
    int width = 0, height = 0;
    if (portTouchDevice(&width, &height)) {
        // A test's phone, which can be held either way: the side of its notch goes to the top.
        float insets[4];
        portTouchDeviceInsets(insets);
        *safe = {insets[0], insets[1], insets[2], insets[3]};
        if ((width > height) != (pixelsWide > pixelsHigh)) {
            std::swap(width, height);
            *safe = {insets[1], insets[0], insets[1], insets[3]};
        }
        screen->width = width;
        screen->height = height;
        screen->pixels = static_cast<float>(pixelsWide) / static_cast<float>(width);
        screen->pointsPerMm = portScreenPointsPerMm(nullptr);
        return true;
    }
#if defined(_WIN32)
    // The host's window is none of SDL's, and its places are pixels.
    static const int s_Dpi = [] {
        HDC desktop = GetDC(nullptr);
        const int dpi = desktop != nullptr ? GetDeviceCaps(desktop, LOGPIXELSY) : 0;
        ReleaseDC(nullptr, desktop);
        return dpi > 0 ? dpi : 96;
    }();
    screen->width = pixelsWide;
    screen->height = pixelsHigh;
    screen->pixels = 1.0f;
    screen->pointsPerMm = static_cast<float>(s_Dpi) / 25.4f;
    return true;
#else
    int count = 0;
    SDL_Window** const windows = SDL_GetWindows(&count);
    SDL_Window* const window = windows != nullptr && count > 0 ? windows[0] : nullptr;
    SDL_free(windows);
    if (window == nullptr || !SDL_GetWindowSize(window, &width, &height) || width <= 0 || height <= 0) {
        return false;
    }
    screen->width = width;
    screen->height = height;
    screen->pixels = static_cast<float>(pixelsWide) / static_cast<float>(width);
    screen->pointsPerMm = portScreenPointsPerMm(window);
    SDL_Rect area;
    if (SDL_GetWindowSafeArea(window, &area) && area.w > 0 && area.h > 0) {
        *safe = {static_cast<float>(area.x), static_cast<float>(area.y), static_cast<float>(width - area.x - area.w),
                 static_cast<float>(height - area.y - area.h)};
    }
    return true;
#endif
}

struct Placed {
    bool isKnown = false;
    TouchScreen screen;
};
Placed s_Placed;

}  // namespace

bool GetTouchScreen(TouchScreen* screen) {
    *screen = s_Placed.screen;
    return s_Placed.isKnown;
}

bool IsPhone() {
    const float WIDEST = 90.0f;  // of the shorter side, in millimetres: the largest phones have some 78, small tablets 110
    const TouchScreen& screen = s_Placed.screen;
    return s_Placed.isKnown && static_cast<float>(std::min(screen.width, screen.height)) < WIDEST * screen.pointsPerMm;
}

void PlacePicture(bool hasControls) {
    TouchScreen& screen = s_Placed.screen;
    Safe safe;
    screen = TouchScreen();
    s_Placed.isKnown = ReadWindow(&screen, &safe) && screen.pointsPerMm > 0.0f;
    if (!s_Placed.isKnown) {
        return;
    }
    const float width = static_cast<float>(screen.width), height = static_cast<float>(screen.height);
    const float shape = hud::WIDTH / hud::HEIGHT;
    const float safeWidth = width - safe.left - safe.right, safeHeight = height - safe.top - safe.bottom;
    screen.unit = portTouchUnitMm(std::min(width, height) / screen.pointsPerMm) * screen.pointsPerMm * static_cast<float>(portSettings()->touchSize) / 100.0f;
    PortLayout& layout = screen.layout;
    layout.portrait = height > width ? 1 : 0;
    layout.ctrlX = safe.left;
    layout.ctrlW = safeWidth;
    float top = 0.0f, part = 1.0f;  // of the window's height that the picture has
    if (layout.portrait != 0 && hasControls) {
        // As in Paper Cut: the picture in the middle of what the controls, as large as they are to be, leave above them.
        const float above = std::max(safeHeight - 0.9f * std::min(safeWidth, screen.unit), std::min(safeHeight * 0.5f, width / shape));
        top = safe.top / height;
        part = above / height;
    }
    if (layout.portrait == 0 && portSettings()->safeArea != 0) {
        // The picture too keeps off the camera's cutout and the round corners. It stays in the middle, so what one side has
        // to leave is left at both.
        const float beside = std::max(safe.left, safe.right), above = std::max(safe.top, safe.bottom);
        const float whole = shape * wide_picture::GetWidth() / wide_picture::GetHeight();  // (the picture's own, 4:3 or wide too)
        part = std::min((width - 2.0f * beside) / whole, height - 2.0f * above) / height;
        part = std::clamp(part, 0.5f, 1.0f);
        top = (1.0f - part) * 0.5f;
    }
    const float areaHeight = part * height;
    layout.picW = std::min(width, areaHeight * shape);
    layout.picH = layout.picW / shape;
    layout.picX = (width - layout.picW) * 0.5f;
    layout.picY = top * height + (areaHeight - layout.picH) * 0.5f;
    if (layout.portrait != 0 && hasControls) {
        layout.ctrlY = layout.picY + layout.picH;
        layout.ctrlH = safe.top + safeHeight - layout.ctrlY;
    } else {
        layout.ctrlY = safe.top;
        layout.ctrlH = safeHeight;
    }
    screen.safe[0] = safe.left;
    screen.safe[1] = safe.top;
    screen.safe[2] = safe.right;
    screen.safe[3] = safe.bottom;
    screen.insets[0] = std::max(0.0f, safe.left - layout.picX) / layout.picW;
    screen.insets[1] = std::max(0.0f, safe.top - layout.picY) / layout.picH;
    screen.insets[2] = std::max(0.0f, layout.picX + layout.picW - (width - safe.right)) / layout.picW;
    screen.insets[3] = std::max(0.0f, layout.picY + layout.picH - (height - safe.bottom)) / layout.picH;
    gfx::SetPictureArea(top, part);
}

}  // namespace paper_cut
}  // namespace pce
