// The names of the keys and buttons of Paper Cut's bindings, and what its other files ask about them (port/bindings.h:
// portBindingsKeyName, portBindingsCellText...): the rows of the game's buttons, a binding's name in the menu language and
// its icon. features/bindings.cpp has the page that changes them. Nothing here knows the game: what is asked of it is
// under "The host" below.
#pragma once
#include "bind_actions.h"
#include "button_glyphs.h"

#include <dolphin/pad.h>

#include <string>

namespace bindact {

// The game's buttons and stick directions. Keys: WASD and the arrows move,
// Space is A; clear of Paper Cut's own keys. The D-pad, which the game hardly
// uses, and the C-stick have no keys until the player gives them some.
struct GameRow {
  const char* name;
  bool axis;        // a stick direction (PAD_AXIS_*), else a button (PAD_BUTTON_* / PAD_TRIGGER_*)
  u16 target;
  SDL_Scancode key; // the first key's default (UNKNOWN: none)
  const char* key2; // the second key's setting
  SDL_Scancode key2Default;
};
inline constexpr GameRow kGameRows[] = {
    {"A", false, PAD_BUTTON_A, SDL_SCANCODE_SPACE, "key2_a", SDL_SCANCODE_UNKNOWN},
    {"B", false, PAD_BUTTON_B, SDL_SCANCODE_E, "key2_b", SDL_SCANCODE_UNKNOWN},
    {"X", false, PAD_BUTTON_X, SDL_SCANCODE_R, "key2_x", SDL_SCANCODE_UNKNOWN},
    {"Y", false, PAD_BUTTON_Y, SDL_SCANCODE_F, "key2_y", SDL_SCANCODE_UNKNOWN},
    {"Z", false, PAD_TRIGGER_Z, SDL_SCANCODE_Q, "key2_z", SDL_SCANCODE_UNKNOWN},
    {"L", false, PAD_TRIGGER_L, SDL_SCANCODE_1, "key2_l", SDL_SCANCODE_UNKNOWN},
    {"R", false, PAD_TRIGGER_R, SDL_SCANCODE_3, "key2_r", SDL_SCANCODE_UNKNOWN},
    {"Start", false, PAD_BUTTON_START, SDL_SCANCODE_RETURN, "key2_start", SDL_SCANCODE_UNKNOWN},
    {"D-pad up", false, PAD_BUTTON_UP, SDL_SCANCODE_UNKNOWN, "key2_dpad_up", SDL_SCANCODE_UNKNOWN},
    {"D-pad down", false, PAD_BUTTON_DOWN, SDL_SCANCODE_UNKNOWN, "key2_dpad_down", SDL_SCANCODE_UNKNOWN},
    {"D-pad left", false, PAD_BUTTON_LEFT, SDL_SCANCODE_UNKNOWN, "key2_dpad_left", SDL_SCANCODE_UNKNOWN},
    {"D-pad right", false, PAD_BUTTON_RIGHT, SDL_SCANCODE_UNKNOWN, "key2_dpad_right", SDL_SCANCODE_UNKNOWN},
    {"Stick up", true, PAD_AXIS_LEFT_Y_POS, SDL_SCANCODE_W, "key2_stick_up", SDL_SCANCODE_UP},
    {"Stick down", true, PAD_AXIS_LEFT_Y_NEG, SDL_SCANCODE_S, "key2_stick_down", SDL_SCANCODE_DOWN},
    {"Stick left", true, PAD_AXIS_LEFT_X_NEG, SDL_SCANCODE_A, "key2_stick_left", SDL_SCANCODE_LEFT},
    {"Stick right", true, PAD_AXIS_LEFT_X_POS, SDL_SCANCODE_D, "key2_stick_right", SDL_SCANCODE_RIGHT},
    {"C-stick up", true, PAD_AXIS_RIGHT_Y_POS, SDL_SCANCODE_UNKNOWN, "key2_cstick_up", SDL_SCANCODE_UNKNOWN},
    {"C-stick down", true, PAD_AXIS_RIGHT_Y_NEG, SDL_SCANCODE_UNKNOWN, "key2_cstick_down", SDL_SCANCODE_UNKNOWN},
    {"C-stick left", true, PAD_AXIS_RIGHT_X_NEG, SDL_SCANCODE_UNKNOWN, "key2_cstick_left", SDL_SCANCODE_UNKNOWN},
    {"C-stick right", true, PAD_AXIS_RIGHT_X_POS, SDL_SCANCODE_UNKNOWN, "key2_cstick_right", SDL_SCANCODE_UNKNOWN},
};
inline constexpr int kGameRowCount = sizeof(kGameRows) / sizeof(kGameRows[0]);

const char* axisName(GlyphStyle st, int axis, int sign); // "Left stick up", "LT"; English
std::string modsName(int m, bool game);                  // "Ctrl + Shift + "
std::string bindName(const Bind& b, GlyphStyle st, bool game = false);
const char* iconToken(const Bind& b); // button_markup.h's token, nullptr: it has no icon now

// --- The host: each program that has these names defines them, besides those of bind_actions.h.
// what a game row has for player port + 1; col: 0 the key, 1 the second key (both of the keyboard's player), 2 the
// controller's button, 3 its second
Bind hostGameBind(int port, int row, int col);
int hostKeyboardPort();                          // the port the keyboard plays: 0, or another after a seat swap
SDL_JoystickID hostPadOfPort(int port);          // its controller, as hostPads has it; 0: none
bool hostHasController(int port);                // one whose buttons can be told
const char* hostAskedText(int row, int col);     // the question (English) while the Start menu's cell waits for a key or
                                                 // button; row: the game's, then the actions; nullptr: it doesn't

} // namespace bindact
