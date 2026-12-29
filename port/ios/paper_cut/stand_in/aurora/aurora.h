#pragma once
/* Paper Cut's iOS files (beside this folder) ask Aurora for the window; this program's is SDL's first one. */
#include <SDL3/SDL.h>

static inline SDL_Window* aurora_get_window(void) {
    int count = 0;
    SDL_Window** windows = SDL_GetWindows(&count);
    SDL_Window* window = windows != NULL && count > 0 ? windows[0] : NULL;
    SDL_free(windows);
    return window;
}
