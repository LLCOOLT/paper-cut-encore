// The names of keys and buttons, and what Paper Cut's other files ask about the bindings (bind_names.h).
#include "bind_names.h"
#include "port/button_markup.h"
#include "port/tr.h"

#include <SDL3/SDL.h>

#include <algorithm>
#include <cstring>
#include <string>

namespace bindact {

const char* axisName(GlyphStyle st, int axis, int sign) {
  switch (axis) {
  case SDL_GAMEPAD_AXIS_LEFTX: return sign < 0 ? "Left stick left" : "Left stick right";
  case SDL_GAMEPAD_AXIS_LEFTY: return sign < 0 ? "Left stick up" : "Left stick down";
  case SDL_GAMEPAD_AXIS_RIGHTX: return sign < 0 ? "Right stick left" : "Right stick right";
  case SDL_GAMEPAD_AXIS_RIGHTY: return sign < 0 ? "Right stick up" : "Right stick down";
  case SDL_GAMEPAD_AXIS_LEFT_TRIGGER: return nativeButtonLabel(st, PAD_NATIVE_BUTTON_INVALID, PAD_TRIGGER_L);
  case SDL_GAMEPAD_AXIS_RIGHT_TRIGGER: return nativeButtonLabel(st, PAD_NATIVE_BUTTON_INVALID, PAD_TRIGGER_R);
  default: return "None";
  }
}

// the modifiers before a key's name ("Ctrl + Shift + "), translated for the
// page (portTr) or the game's font (portTrGame)
std::string modsName(int m, bool game) {
  auto tr = [game](const char* s) { return game ? portTrGame(s) : portTr(s); };
#if defined(__APPLE__)
  const char *gui = "Cmd", *alt = "Option";
#elif defined(_WIN32)
  const char *gui = "Win", *alt = "Alt";
#else
  const char *gui = "Super", *alt = "Alt";
#endif
  std::string s;
  const struct {
    int bit;
    const char* name;
  } kMods[] = {{kModCtrl, "Ctrl"}, {kModShift, "Shift"}, {kModAlt, alt}, {kModGui, gui}};
  for (const auto& k : kMods) {
    if (m & k.bit) {
      s += tr(k.name);
      s += " + ";
    }
  }
  return s;
}

// a binding's name in the menu language: for this page (portTr, UTF-8) or the game's font (game: portTrGame, its
// encoding, Shift JIS on the Japanese disc; a UTF-8 name there drew as the font's replacement glyphs: textfit_ja,
// the Start menu's "Rewind button" row's "View + B")
std::string bindName(const Bind& b, GlyphStyle st, bool game) {
  auto tr = [game](const char* s) { return std::string(game ? portTrGame(s) : portTr(s)); };
  switch (b.type) {
  case Bind::Key: {
    // a word key in the menu language ("Space", "Enter": key-names.txt), its name as keyboards print it
    // ("Enter", not SDL's "Return"); letters and symbols as the player's layout prints them (a German keyboard's
    // Y, Z and Ö where SDL says Z, Y and ;), a non-ASCII one through the menu's text for its encoding
    char own[8];
    if (portKeyLayoutName(b.a, 0, own, sizeof(own)) != 0) {
      return modsName(b.b, game) + (static_cast<unsigned char>(own[0]) < 0x80 ? std::string(own) : tr(own));
    }
    const char* n = SDL_GetScancodeName(static_cast<SDL_Scancode>(b.a));
    if (n != nullptr && std::strcmp(n, "Return") == 0) {
      n = "Enter";
    }
    return modsName(b.b, game) + (n != nullptr && n[0] != '\0' ? (std::strlen(n) > 1 ? tr(n) : std::string(n)) : "?");
  }
  case Bind::Button: return tr(nativeButtonLabel(st, static_cast<u32>(b.a), 0));
  case Bind::Combo: {
    const std::string first = tr(nativeButtonLabel(st, static_cast<u32>(b.a), 0));
    return first + " + " + tr(nativeButtonLabel(st, static_cast<u32>(b.b), 0));
  }
  case Bind::Axis: return tr(axisName(st, b.a, b.b));
  default: return "";
  }
}

// (button_markup.h's token for a controller button that has an icon, while the prompts are a controller's)
const char* iconToken(const Bind& b) {
  GlyphStyle prompts;
  if (b.type != Bind::Button || !buttonPromptsStyle(&prompts) || prompts == GlyphStyle::Keyboard) {
    return nullptr;
  }
  return b.a == SDL_GAMEPAD_BUTTON_SOUTH            ? "{SOUTH}"
         : b.a == SDL_GAMEPAD_BUTTON_EAST           ? "{EAST}"
         : b.a == SDL_GAMEPAD_BUTTON_WEST           ? "{WEST}"
         : b.a == SDL_GAMEPAD_BUTTON_NORTH          ? "{NORTH}"
         : b.a == SDL_GAMEPAD_BUTTON_LEFT_SHOULDER  ? "{LB}"
         : b.a == SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER ? "{RB}"
         : b.a == SDL_GAMEPAD_BUTTON_START          ? "{MENU}"
                                                    : nullptr;
}

} // namespace bindact

using namespace bindact;

namespace {
// a menu's row: the game's rows, then the actions
bool rowOk(int row) { return row >= 0 && row < kGameRowCount + PORT_BIND_COUNT; }
} // namespace

extern "C" int portBindingsHeldOn(int action, int port) {
  if (action < 0 || action >= PORT_BIND_COUNT || port < 0 || port > 3) {
    return 0;
  }
  if (port == hostKeyboardPort() && actionKeyHeld(action)) { // (the keyboard's player: a seat swap moves it)
    return 1;
  }
  const SDL_JoystickID pad = hostPadOfPort(port);
  return pad != 0 && actionPadHeld(action, pad) ? 1 : 0;
}

extern "C" const char* portBindingsKeyName(int action) {
  static std::string sName[PORT_BIND_COUNT];
  if (action < 0 || action >= PORT_BIND_COUNT) {
    return "";
  }
  const Bind k = keyValueBind(actionKey(action, 0));
  sName[action] = k.type == Bind::Key ? bindName(k, glyphStyleOfPort(0)) : "";
  return sName[action].c_str();
}

extern "C" const char* portBindingsPadName(int action) {
  static std::string sName[PORT_BIND_COUNT];
  if (action < 0 || action >= PORT_BIND_COUNT) {
    return "";
  }
  sName[action] = bindName(actionPad(action), glyphStyleOfPort(0));
  return sName[action].c_str();
}

// the same two in the game's encoding, for its font (the Start menu's forms: Rewind's, Boost's)
extern "C" const char* portBindingsKeyNameGame(int action) {
  static std::string sName[PORT_BIND_COUNT];
  if (action < 0 || action >= PORT_BIND_COUNT) {
    return "";
  }
  const Bind k = keyValueBind(actionKey(action, 0));
  sName[action] = k.type == Bind::Key ? bindName(k, glyphStyleOfPort(0), true) : "";
  return sName[action].c_str();
}

extern "C" const char* portBindingsPadNameGame(int action) {
  static std::string sName[PORT_BIND_COUNT];
  if (action < 0 || action >= PORT_BIND_COUNT) {
    return "";
  }
  sName[action] = bindName(actionPad(action), glyphStyleOfPort(0), true);
  return sName[action].c_str();
}

extern "C" int portBindingsGameRows(void) { return kGameRowCount; }

extern "C" int portBindingsGameRowKeyIs(int row, int scancode) {
  if (row < 0 || row >= kGameRowCount || scancode <= 0) {
    return 0;
  }
  return hostGameBind(0, row, 0).a == scancode || hostGameBind(0, row, 1).a == scancode ? 1 : 0;
}

// the key on a stick direction (PAD_AXIS_*), 0 none (tests: a scripted stick by the keyboard, menu_mouse.cpp)
extern "C" int portBindingsAxisKey(int axis) {
  for (int i = 0; i < kGameRowCount; i++) {
    if (kGameRows[i].axis && kGameRows[i].target == axis) {
      return hostGameBind(0, i, 0).a; // (0: none)
    }
  }
  return 0;
}

extern "C" int portBindingsRowCount(void) { return kGameRowCount + PORT_BIND_COUNT; }

extern "C" const char* portBindingsRowName(int row) {
  return !rowOk(row) ? "" : row < kGameRowCount ? kGameRows[row].name : kActions[row - kGameRowCount].name;
}

extern "C" const char* portBindingsCellText(int row, int col) {
  static std::string sText;
  if (!rowOk(row)) {
    return "";
  }
  col = std::clamp(col, 0, 3);
  if (const char* asked = hostAskedText(row, col)) {
    return portTrGame(asked);
  }
  const bool isGame = row < kGameRowCount;
  if (isGame && col >= 2 && !hostHasController(0)) {
    return portTrGame("No controller");
  }
  const int action = row - kGameRowCount;
  const Bind b = isGame ? hostGameBind(0, row, col)
                 : col >= 2 ? actionPad(action, col - 2) : keyValueBind(actionKey(action, col));
  // in the game's encoding: the names translated for its font (portTrGame), a key's as SDL has it
  const GlyphStyle st = glyphStyleOfPort(0);
  switch (b.type) {
  case Bind::Key: sText = bindName(b, st, true); break;
  case Bind::Button:
    // (its icon too, drawn by the game's font from the token: button_markup.h)
    sText = std::string(iconToken(b) != nullptr ? iconToken(b) : "") + (iconToken(b) != nullptr ? " " : "") +
            portTrGame(nativeButtonLabel(st, static_cast<u32>(b.a), 0));
    break;
  case Bind::Combo:
    sText = std::string(portTrGame(nativeButtonLabel(st, static_cast<u32>(b.a), 0))) + " + " +
            portTrGame(nativeButtonLabel(st, static_cast<u32>(b.b), 0));
    break;
  case Bind::Axis: sText = portTrGame(axisName(st, b.a, b.b)); break;
  default: sText = portTrGame("(none)"); break;
  }
  return sText.c_str();
}
