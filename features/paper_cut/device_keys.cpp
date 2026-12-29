// A key pressed by name, for Paper Cut's pages that press one for the player and for its tests.
#include "shared/windows_headers.h"  // before SDL, which brings the processor's own instructions

#include <SDL3/SDL.h>

extern "C" {

int portStoryTestKey(const char* name, int isDown);

/** A key by SDL's name, as the window's own event, so that Paper Cut's pages see it as one the player pressed. */
int portStoryTestKey(const char* name, int isDown) {
    const SDL_Scancode code = name != nullptr ? SDL_GetScancodeFromName(name) : SDL_SCANCODE_UNKNOWN;
    if (code == SDL_SCANCODE_UNKNOWN) {
        return 0;
    }
    SDL_Event event = {};
    event.type = isDown ? SDL_EVENT_KEY_DOWN : SDL_EVENT_KEY_UP;
    event.key.scancode = code;
    event.key.key = SDL_GetKeyFromScancode(code, SDL_KMOD_NONE, false);
    event.key.down = isDown != 0;
    return SDL_PushEvent(&event) ? 1 : 0;
}

}  // extern "C"
