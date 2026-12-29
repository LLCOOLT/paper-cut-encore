#pragma once
// The fingers on the game's window. The on-screen controls themselves are drawn and felt by Paper Cut's code
// (features/paper_cut/touch_game.cpp); the window only passes on where the fingers are (pce/touch.h).

#if defined(_WIN32)
#include <windows.h>

namespace pce {
namespace host {

/** One message of the game's window. True: it was a finger's, and is done with. */
bool OnTouchMessage(HWND window, UINT message, WPARAM w, LPARAM l);

}  // namespace host
}  // namespace pce
#elif defined(PCE_USE_SDL3)
#include <SDL3/SDL_events.h>

namespace pce {
namespace host {

/** An SDL finger event of the game's window. */
void OnTouchFingerEvent(const SDL_Event& event);

/** The window went out of sight or came back: whatever was held is let go. */
void ResetTouchState();

}  // namespace host
}  // namespace pce
#endif
