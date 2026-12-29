// What Paper Cut's names of keys and buttons (extern/paper_cut/settings/bind_names.cpp) ask of this game: which key and which
// button of the controller each of the game's rows has. They are this game's own options (features/bindings, bindings_second
// and bindings_pad). The rest of what the actions ask is in bindings.cpp.
#include "shared/windows_headers.h"  // before SDL, which brings the processor's own instructions

#define TARGET_PC 1  // (bind_names.h has the numbers of the GameCube's buttons with Paper Cut's own additions)
#include "bind_names.h"

#include <iterator>

#include "bindings/bindings.h"
#include "controllers_pads.h"
#include "coop/buttons.h"
#include "coop/coop.h"
#include "pce/controls.h"
#include "pce/pads.h"

extern "C" int portInputHomePort(void);  // controllers_pads.cpp

namespace {

using namespace pce;

/** Paper Cut's rows (kGameRows) as this game's controls; Z is ZL, as in text_buttons.cpp. */
const int CONTROLS[] = {
    0, 1, 2, 3, 8, 6, 7, 10, 13, 15, 12, 14,
    input::Control_StickUp, input::Control_StickDown, input::Control_StickLeft, input::Control_StickRight,
    input::Control_RightStickUp, input::Control_RightStickDown, input::Control_RightStickLeft, input::Control_RightStickRight,
};
static_assert(std::size(CONTROLS) == bindact::kGameRowCount, "a control for each row");

/** A controller's button by its place in input::Button; the two triggers are axes. */
bindact::Bind GetPlace(int place) {
    using bindact::Bind;
    static const int BUTTONS[] = {
        SDL_GAMEPAD_BUTTON_SOUTH, SDL_GAMEPAD_BUTTON_EAST, SDL_GAMEPAD_BUTTON_WEST, SDL_GAMEPAD_BUTTON_NORTH,
        SDL_GAMEPAD_BUTTON_LEFT_STICK, SDL_GAMEPAD_BUTTON_RIGHT_STICK, SDL_GAMEPAD_BUTTON_LEFT_SHOULDER,
        SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER, -1, -1, SDL_GAMEPAD_BUTTON_START, SDL_GAMEPAD_BUTTON_BACK,
        SDL_GAMEPAD_BUTTON_DPAD_LEFT, SDL_GAMEPAD_BUTTON_DPAD_UP, SDL_GAMEPAD_BUTTON_DPAD_RIGHT, SDL_GAMEPAD_BUTTON_DPAD_DOWN,
    };
    if (place >= input::Control_StickLeft && place < input::CONTROL_COUNT) {  // a stick's direction: left, up, right, down
        const int way = place - input::Control_StickLeft;
        return Bind{Bind::Axis, (way < 4 ? SDL_GAMEPAD_AXIS_LEFTX : SDL_GAMEPAD_AXIS_RIGHTX) + way % 2, way % 4 < 2 ? -1 : 1};
    }
    if (place < 0 || place >= static_cast<int>(std::size(BUTTONS))) {
        return Bind{};
    }
    if (BUTTONS[place] < 0) {
        return Bind{Bind::Axis, place == 8 ? SDL_GAMEPAD_AXIS_LEFT_TRIGGER : SDL_GAMEPAD_AXIS_RIGHT_TRIGGER, 1};
    }
    return Bind{Bind::Button, BUTTONS[place], 0};
}

}  // namespace

namespace bindact {

Bind hostGameBind(int port, int row, int col) {
    if (row < 0 || row >= kGameRowCount || col < 0 || col > 2) {
        return {};  // (a control has one button of the controller here, never a second)
    }
    const int control = CONTROLS[row];
    if (col < input::KEYS_EACH) {
        return keyBind(paper_cut::GetScancode(input::GetControls().keys[control][col]));
    }
    if (control < input::BUTTON_COUNT) {
        return GetPlace(port == 0 ? bindings::GetPadButton(control) : coop::GetPlayerButton(port, control));
    }
    // The sticks: SDL's axes, whose up is negative.
    const bool isGameRight = control >= input::Control_RightStickLeft;
    const int direction = control - (isGameRight ? input::Control_RightStickLeft : input::Control_StickLeft);  // left, up, right, down
    const bool isRight = isGameRight != (port == 0 ? paper_cut::IsStickSwapped() : coop::IsPlayerSwapped(port));
    return Bind{Bind::Axis, (isRight ? SDL_GAMEPAD_AXIS_RIGHTX : SDL_GAMEPAD_AXIS_LEFTX) + direction % 2, direction < 2 ? -1 : 1};
}

int hostKeyboardPort() { return portInputHomePort(); }

SDL_JoystickID hostPadOfPort(int port) { return paper_cut::GetPadNumber(port); }

bool hostHasController(int port) { return port == 0 ? input::GetMainPad() >= 0 : coop::IsPlaying(port); }

// This game's menu asks for its keys and buttons itself (features/bindings), and never in Paper Cut's list of them.
const char* hostAskedText(int, int) { return nullptr; }

}  // namespace bindact
