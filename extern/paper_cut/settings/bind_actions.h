// Paper Cut's own actions (core/include/port/bindings.h: fast-forward, Clip that, Back to the launcher...): what key and
// what controller button each has, by its settings, and doing them. features/bindings.cpp has the page that changes them,
// the game's own buttons and the profiles. Nothing here knows the game: what is asked of it is under "The host" below.
#pragma once
#include "port/bindings.h"

#include <SDL3/SDL_gamepad.h>
#include <SDL3/SDL_keycode.h>
#include <SDL3/SDL_scancode.h>

#include <vector>

namespace bindact {

// A binding: a key, a controller button, two held together, or a stick or
// trigger direction (a game row's controller cell).
struct Bind {
  enum Type { None, Key, Button, Combo, Axis } type = None;
  int a = 0, b = 0; // Key: scancode, b the modifiers (kMod*); Button: a; Combo: a + b; Axis: a (SDL_GamepadAxis), b (the sign)
  bool operator==(const Bind& o) const {
    if (type != o.type) {
      return false;
    }
    switch (type) {
    case None: return true;
    case Key: return a == o.a && b == o.b;
    case Button: return a == o.a;
    case Combo: return (a == o.a && b == o.b) || (a == o.b && b == o.a);
    case Axis: return a == o.a && b == o.b;
    }
    return false;
  }
};
inline Bind keyBind(int sc) { return sc > 0 ? Bind{Bind::Key, sc, 0} : Bind{}; }

// An action's key in a setting: the scancode, and the modifiers held with it
// in bits 10-13 (Ctrl + F5). The game's keys have none. Old values (a plain
// scancode) mean the same as before.
enum { kModCtrl = 1, kModShift = 2, kModAlt = 4, kModGui = 8 };
constexpr int kScMask = 0x3FF, kModShiftBits = 10;
constexpr int kKeyMax = (SDL_SCANCODE_COUNT - 1) | (15 << kModShiftBits);
inline Bind keyValueBind(int v) {
  const int sc = v & kScMask;
  return v > 0 && sc > 0 ? Bind{Bind::Key, sc, (v >> kModShiftBits) & 15} : Bind{};
}
inline int keyValue(const Bind& b) { return b.type == Bind::Key ? b.a | (b.b << kModShiftBits) : 0; }
inline int modsOf(SDL_Keymod m) {
  return ((m & SDL_KMOD_CTRL) ? kModCtrl : 0) | ((m & SDL_KMOD_SHIFT) ? kModShift : 0) |
         ((m & SDL_KMOD_ALT) ? kModAlt : 0) | ((m & SDL_KMOD_GUI) ? kModGui : 0);
}
// the modifier a key itself is (0: not one)
inline int modBit(int sc) {
  switch (sc) {
  case SDL_SCANCODE_LCTRL:
  case SDL_SCANCODE_RCTRL: return kModCtrl;
  case SDL_SCANCODE_LSHIFT:
  case SDL_SCANCODE_RSHIFT: return kModShift;
  case SDL_SCANCODE_LALT:
  case SDL_SCANCODE_RALT: return kModAlt;
  case SDL_SCANCODE_LGUI:
  case SDL_SCANCODE_RGUI: return kModGui;
  default: return 0;
  }
}
inline int modCount(int m) { return (m & 1) + ((m >> 1) & 1) + ((m >> 2) & 1) + ((m >> 3) & 1); }

// A controller binding in a setting: -1 none, a button (0-31), or two (the
// first + 1 in bits 5-9), or a trigger (or stick) direction: kPadAxis + axis * 2
// + 1 for its negative side (GitHub #110: an 8BitDo's ZL is an axis, no button).
// -2: the old setting's choice (rewind_pad, walk_boost_pad).
constexpr int kPadNone = -1, kPadLegacy = -2, kPadAxis = 2048, kPadMax = 4095;
constexpr int combo(int first, int second) { return ((first + 1) << 5) | second; }
inline Bind padBind(int v) {
  if (v < 0) {
    return {};
  }
  if (v >= kPadAxis) {
    return Bind{Bind::Axis, (v - kPadAxis) / 2, (v & 1) ? -1 : 1};
  }
  const int first = (v >> 5) - 1, second = v & 31;
  return first >= 0 ? Bind{Bind::Combo, first, second} : Bind{Bind::Button, second, 0};
}
inline int padValue(const Bind& b) {
  return b.type == Bind::Button ? b.a
         : b.type == Bind::Combo ? combo(b.a, b.b)
         : b.type == Bind::Axis  ? kPadAxis + b.a * 2 + (b.b < 0 ? 1 : 0)
                                 : kPadNone;
}
// the two triggers: an action's controller binding can be one (pulled past halfway: pressed)
inline bool isTrigger(int axis) { return axis == SDL_GAMEPAD_AXIS_LEFT_TRIGGER || axis == SDL_GAMEPAD_AXIS_RIGHT_TRIGGER; }

// Paper Cut's actions. Press: on the press (a combo's first button: on its
// release, when no combo came); Hold: down and up; Polled: read by its feature
// (portBindingsHeld).
enum Kind { kPress, kHold, kPolled };
struct ActionRow {
  const char* id;
  const char* name;
  Kind kind;
  int key;          // the default key (0 none; -1: the old setting's choice)
  int pad;          // the default controller binding (kPadNone, a button, combo(); kPadLegacy: the old one's)
  const char* keySetting = nullptr; // the first key's setting, when not bind_<id>_key
};
extern const ActionRow kActions[PORT_BIND_COUNT];
constexpr int kBack = SDL_GAMEPAD_BUTTON_BACK;
struct ActionSettings {
  int* key;
  int* key2;
  int* pad;
  int* pad2;
};
extern ActionSettings sSet[PORT_BIND_COUNT];
extern int* sWheelOnL; // "Wheel on L"
int* wheelOwn(int action);          // 1: the stored button is the player's own pick (the two actions Wheel on L moves; else NULL)
int wheelOnLDefault(int action, int pad); // an action's default controller button with Wheel on L
int actionKey(int a, int col);      // an action's key: the scancode and its modifiers (keyValueBind), or 0
Bind actionPad(int a, int n = 0);   // an action's controller binding: n 0 the first, 1 the second
Bind actionDefault(int a, int col); // col 0 the key, 1 the second key, 2 the controller's

// What happened, from the host: nonzero when an action took it.
int keyDown(int sc, bool repeat, int modsHeld); // modsHeld: kMod*
int keyUp(int sc);
int buttonDown(SDL_JoystickID id, int b);
int buttonUp(SDL_JoystickID id, int b);
void axisActions(); // each frame
bool comboButtonUsed(SDL_JoystickID id, int b); // b was part of a combo done, and hasn't been let go since
void releaseAll();  // the window lost the focus, a controller went

// Held now, for the polled actions.
bool actionKeyHeld(int action);
bool actionPadHeld(int action, SDL_JoystickID id);
// portBindingsWhat's answer for an action.
int actionWhat(int action, int pad, int* a, int* b);

// --- The host: each program that has these actions defines them. A controller is known by a number of its own that is
// never 0 (SDL's, where the program reads the controllers with SDL).
bool hostGameKeyIs(int scancode);                               // one of the game's keys: the actions give way
bool hostGameButtonIs(SDL_JoystickID pad, int button);          // the same for a controller's button
bool hostGameAxisIs(SDL_JoystickID pad, int axis, int sign);    // and for a trigger or stick direction
std::vector<SDL_JoystickID> hostPads();                         // the controllers there are
bool hostButtonHeld(SDL_JoystickID pad, int button);            // SDL_GamepadButton
int hostAxis(SDL_JoystickID pad, int axis);                     // SDL_GamepadAxis, -32768 to 32767 (triggers 0 to 32767)
bool hostKeyHeld(int scancode);
int hostModsHeld();                                             // kMod*
bool hostTyping();                                              // the keyboard writes a text now
bool hostPageOpen();                                            // the settings page (the game's buttons are free there)
bool hostAllowed(int action);                                   // the action may be done now
bool hostCapturing();                                           // a key or button is being chosen
bool hostSettingsOnPad(SDL_JoystickID pad);                     // a button of this controller opens the settings page

} // namespace bindact
