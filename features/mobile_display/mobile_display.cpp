// Applies handheld orientation hints dynamically on mobile platforms (iOS / Android).
#include "encore/features.h"
#include "framework/kit.h"
#include "pce/window.h"
#if defined(PCE_USE_SDL3)
#include <SDL3/SDL_hints.h>
#include <SDL3/SDL_stdinc.h>
#include <SDL3/SDL_system.h>
#include <SDL3/SDL_video.h>
#endif

namespace pce {
namespace mobile_display {
namespace {

int s_LastOrient = -1;  // (the window begins lying down: the first look says what the player wants)
int s_LastBars = 0;
int s_Frames = 0;

void Update() {
    if (s_Frames < 60) {
        ++s_Frames;
        return;
    }
    const int o = pce_GetOption("mobile_display.orientation");
    const int bars = pce_GetOption("mobile_display.system_bars");
    if (o == s_LastOrient && bars == s_LastBars) return;
    s_LastOrient = o;
    s_LastBars = bars;
#if defined(PCE_USE_SDL3)
    // A phone always lies down; only a tablet has the room to be held upright.
    const char* hint = SDL_IsTablet() ? "LandscapeLeft LandscapeRight Portrait" : "LandscapeLeft LandscapeRight";
    if (o == 1) hint = "LandscapeLeft LandscapeRight";
    else if (o == 2) hint = "LandscapeLeft";
    else if (o == 3) hint = "LandscapeRight";
    else if (o == 4 && SDL_IsTablet()) hint = "Portrait";
    const char* barsHint = bars != 0 ? "0" : "2";
    gfx::RunOnMainThread([hint, barsHint] {
        SDL_SetHint(SDL_HINT_ORIENTATIONS, hint);
        SDL_SetHint(SDL_HINT_IOS_HIDE_HOME_INDICATOR, barsHint);
#if defined(__ANDROID__)
        // There the hint is only looked at when a window becomes resizable or stops being it.
        if (SDL_Window** const windows = SDL_GetWindows(nullptr)) {
            if (windows[0] != nullptr && (SDL_GetWindowFlags(windows[0]) & SDL_WINDOW_RESIZABLE) != 0) {
                SDL_SetWindowResizable(windows[0], false);
                SDL_SetWindowResizable(windows[0], true);
            }
            SDL_free(windows);
        }
#endif
    });
#endif
}

features::EachFrame s_Frame(Update);

}  // namespace
}  // namespace mobile_display
}  // namespace pce
