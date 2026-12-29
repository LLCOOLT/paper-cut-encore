#pragma once
// SDL's clipboard needs SDL's video, which the game on Windows doesn't start: it has a window of its own there. So Paper Cut's
// pages, which copy and paste with SDL, get the system's clipboard (features/shared/desktop.h) under the same names.
#include_next <SDL3/SDL_clipboard.h>

#ifdef _WIN32

#ifdef __cplusplus
extern "C" {
#endif
bool pce_SetClipboardText(const char* text);
/** To be freed with SDL_free, as SDL's own; "" when there is no text. */
char* pce_GetClipboardText(void);
bool pce_HasClipboardText(void);
#ifdef __cplusplus
}
#endif

#define SDL_SetClipboardText pce_SetClipboardText
#define SDL_GetClipboardText pce_GetClipboardText
#define SDL_HasClipboardText pce_HasClipboardText

#endif
