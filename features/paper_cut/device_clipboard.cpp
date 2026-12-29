// Copying and pasting for Paper Cut's pages on Windows (stand_in/SDL3/SDL_clipboard.h says why).
#ifdef _WIN32
#include <SDL3/SDL_clipboard.h>
#include <SDL3/SDL_stdinc.h>

#include "shared/desktop.h"

extern "C" {

bool pce_SetClipboardText(const char* text) { return pce::shared::SetClipboard(text != nullptr ? text : ""); }
char* pce_GetClipboardText(void) { return SDL_strdup(pce::shared::GetClipboard().c_str()); }
bool pce_HasClipboardText(void) { return !pce::shared::GetClipboard().empty(); }

}  // extern "C"
#endif
