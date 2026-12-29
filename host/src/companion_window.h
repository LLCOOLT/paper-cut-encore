#pragma once
// Desktop second-screen companion window.
// Uses a lightweight Win32 GDI window on Windows and SDL_CreateWindowAndRenderer via RunOnMainThread on desktop SDL3.
// Gracefully disabled/hidden on single-screen iOS and Android.

#include <stdint.h>

#include <string>
#include <vector>

namespace pce {
namespace companion {

struct Line {
    std::string text;
    uint32_t color = 0xfff8e8ff;  // 0xRRGGBBAA
    bool bold = false;
};

struct Panel {
    std::string heading;
    std::vector<Line> lines;
};

struct MapMarker {
    float x = 0.0f;
    float z = 0.0f;
    uint32_t color = 0xffffffff;  // 0xRRGGBBAA
    std::string label;
};

struct Snapshot {
    std::string title;
    std::string subtitle;
    std::string modeLabel;
    std::vector<Panel> panels;
    bool splitView = false;  // true: render side-by-side P1 / P2+ co-op split tactical layout
    int hp = 0, maxHp = 0;
    int fp = 0, maxFp = 0;
    int ap = 0, maxAp = 0;
    int coins = 0, starPieces = 0, shines = 0;
    bool hasMapPos = false;
    float mapX = 0.0f, mapZ = 0.0f;
    std::vector<MapMarker> markers;
};

/** True on desktop platforms (Windows, Linux, macOS); false on single-screen iOS and Android. */
bool IsSupported();

/** Opens (or shows) the companion window. Returns false on unsupported platforms or failure. */
bool Open(const std::string& title, int width = 960, int height = 640);

/** Closes the companion window if open. Safe to call repeatedly. */
void Close();

/** True while the companion window is currently open. */
bool IsOpen();

/** Updates displayed content. Safe to call from the game thread. */
void Update(const Snapshot& snapshot);

/** Returns true once when the user closes the companion window manually. */
bool TakeCloseRequested();

}  // namespace companion
}  // namespace pce
