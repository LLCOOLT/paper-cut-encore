// Holds the game under a list that is read over it (port/held_view.h). The frames go on, as they draw the list; what stands
// still are the characters, and no button gets to the game until the list was closed and its buttons were let go.
#include "comfort_view.h"

#include "script/game.h"
#include "sys/system.h"

#include "shared/windows_headers.h"  // before SDL, which brings the processor's own instructions

#include <SDL3/SDL.h>

#include <algorithm>

#include "hud/keys.h"
#include "port/held_view.h"
#include "port/speech.h"
#include "port/statesync.h"

namespace input = pce::input;

extern "C" void portSettingsEvent(const void* sdlEvent);  // settings_ui.cpp (aurora_pc.h asks for more than there is here)

namespace {

bool s_IsOpen = false, s_IsLeaving = false;
bool s_HasSetFlag = false;
pce::keys::Presses s_Presses;
float s_Stick = 0.0f;  // -1 up, 1 down

/** The list knows B of a controller by itself, and the key Escape; a B of the keyboard's or the screen's is one, too. */
void SendEscape() {
    SDL_Event event = {};
    event.type = SDL_EVENT_KEY_DOWN;
    event.key.timestamp = SDL_GetTicksNS();
    event.key.scancode = SDL_SCANCODE_ESCAPE;
    event.key.down = true;
    portSettingsEvent(&event);
}

void Play(input::PlayerState& pad) {
    const uint32_t pressed = s_Presses.update(pad.buttons);
    s_Stick = static_cast<float>(-pad.leftY) / input::STICK_MAX;
    s_Stick = s_Stick > -0.2f && s_Stick < 0.2f ? 0.0f : s_Stick;
    s_Stick += (pad.buttons & input::Button_Down) != 0 ? 1.0f : 0.0f;
    s_Stick -= (pad.buttons & input::Button_Up) != 0 ? 1.0f : 0.0f;
    s_Stick = std::min(std::max(s_Stick, -1.0f), 1.0f);
    if (s_IsLeaving && pad.buttons == 0) {
        s_IsLeaving = false;
    } else if (s_IsOpen && (pressed & input::Button_B) != 0) {
        SendEscape();
    }
    pce::keys::KeepAll(pad);
}

pce::keys::Filter s_Filter([] { return s_IsOpen || s_IsLeaving; }, Play);

}  // namespace

bool pce::paper_cut::IsHeldViewOpen() { return s_IsOpen; }

extern "C" {

// (the windows stay in the picture here: the list's own window lies over them)
int gPortMsgWindowsHidden = 0;

int portHeldViewStart(void) {
    if (portStateSyncOn()) {
        return PORT_HELD_VIEW_NOT;
    }
    s_IsOpen = true;
    s_IsLeaving = false;
    s_Presses = pce::keys::Presses();
    s_Stick = 0.0f;
    // Holds the characters, and whatever comes at Mario, where they are. The game itself has no other use for this flag but
    // in a few scenes; one that has set it keeps it.
    s_HasSetFlag = (sys::GetActiveSystemFlags() & sys::SYSTEM_FLAG_PAUSE) == 0;
    if (s_HasSetFlag) {
        sys::SetSystemFlag(sys::SYSTEM_FLAG_PAUSE, true);
    }
    return PORT_HELD_VIEW_STILL;
}

void portHeldViewEnd(void) {
    if (s_HasSetFlag) {
        sys::SetSystemFlag(sys::SYSTEM_FLAG_PAUSE, false);
    }
    s_IsOpen = s_HasSetFlag = false;
    s_IsLeaving = true;
    s_Stick = 0.0f;
}

float portHeldViewStick(void) { return s_Stick; }

}  // extern "C"
