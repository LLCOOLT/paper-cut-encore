// Paper Cut's own actions: bind_actions.h.
#include "bind_actions.h"
#include "port/labs.h" // gPortSettingDefault
#include "port/settings.h"

#include <SDL3/SDL_stdinc.h>

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <iterator>

namespace bindact {

// A controller's defaults for Paper Cut's actions: one button where it is free (Back, the sticks pressed in,
// the left shoulder, Share), else Back held with another button (Back + Start, Back + Y...): Back alone is
// Settings, on its release when no combo came, and the game never sees a combo's buttons (portKeyboardApplyPad:
// not while both are held, nor the one still held after the other is let go). The D-pad and the face buttons are
// the game's: only ever with Back. Back + the right shoulder (the game's Z) is left free (the tests' save state).
const ActionRow kActions[PORT_BIND_COUNT] = {
    {"settings", "Settings (open, close)", kPress, SDL_SCANCODE_F1, SDL_GAMEPAD_BUTTON_BACK},
    // (Back + the right stick pressed in: the stick alone is Sprint's, walk_boost below, on by default since 0.6.0)
    {"fast_forward", "Fast-forward", kHold, SDL_SCANCODE_TAB, combo(kBack, SDL_GAMEPAD_BUTTON_RIGHT_STICK)},
    {"ff_toggle", "Fast-forward on and off", kPress, 0, kPadNone},
    {"rewind", "Rewind (held)", kHold, SDL_SCANCODE_BACKSPACE, kPadLegacy, "rewind_key"},
    {"photo", "Photo mode", kPress, SDL_SCANCODE_P, combo(SDL_GAMEPAD_BUTTON_LEFT_STICK, SDL_GAMEPAD_BUTTON_RIGHT_STICK)},
    {"screenshot", "Screenshot", kPress, SDL_SCANCODE_F12, combo(kBack, SDL_GAMEPAD_BUTTON_NORTH)},
    {"save_state", "Save state", kPress, SDL_SCANCODE_F5, combo(kBack, SDL_GAMEPAD_BUTTON_DPAD_UP)},
    {"load_state", "Load state", kPress, SDL_SCANCODE_F8, combo(kBack, SDL_GAMEPAD_BUTTON_DPAD_DOWN)},
    {"frame_hold", "Frame advance (on, off)", kPress, SDL_SCANCODE_F6, combo(kBack, SDL_GAMEPAD_BUTTON_DPAD_LEFT)},
    {"frame_step", "Frame advance: one frame", kPress, SDL_SCANCODE_F7, combo(kBack, SDL_GAMEPAD_BUTTON_DPAD_RIGHT)},
    {"message_log", "Message log", kPress, SDL_SCANCODE_L, combo(kBack, SDL_GAMEPAD_BUTTON_WEST)},
    {"display_mode", "Window or full screen", kPress, SDL_SCANCODE_F11, kPadNone},
    {"volume_down", "Volume down", kPress, SDL_SCANCODE_F9, kPadNone},
    {"volume_up", "Volume up", kPress, SDL_SCANCODE_F10, kPadNone},
    {"mute", "Mute", kPress, SDL_SCANCODE_F3, kPadNone},
    // (V: Q is the game's Z, and a key of the game's wins over an action's without modifiers (actionKeyHeld), so
    // Q never swapped. No two default keys share one: tools/port/pad_parity.py, and $TTYD_BINDINGS_PARITY=1)
    {"quick_swap", "Partner wheel (hold)", kPolled, SDL_SCANCODE_V, SDL_GAMEPAD_BUTTON_LEFT_STICK},
    // (Sprint: Left Shift and the right stick pressed in, the old Boost key's and button's first choices; touch: the
    // Sprint button)
    {"walk_boost", "Sprint", kPolled, -1, kPadLegacy},
    {"ping", "Co-op ping (hold to aim)", kPolled, SDL_SCANCODE_G, SDL_GAMEPAD_BUTTON_MISC1},
    {"lua_console", "Lua console", kPress, SDL_SCANCODE_F4, kPadNone},
    {"partner_hint", "Partner hint", kPress, SDL_SCANCODE_H, combo(kBack, SDL_GAMEPAD_BUTTON_SOUTH)},
    // (Back + Start: as many games have it; it asks first. A Linux handheld's Select + Start still quits:
    // PortMaster's own exit, handheld_aurora.c)
    {"launcher", "Back to the launcher", kPress, SDL_SCANCODE_F2, combo(kBack, SDL_GAMEPAD_BUTTON_START)},
    // (the left shoulder: no game button in the controllers' defaults, the game's L being the left trigger, which
    // does it too. By default (0.5.1's way) pressed by a note: it opens; held about half a second where none is near:
    // the notes' quick wheel. With "Read paper notes with A" on: tapped, the note in reach opens (A opens the one
    // Mario faces; with the Spin Dash on, a tap of L spins), held, a note nearby or not, the wheel: notes_aurora.c)
    {"notes_read", "Paper notes (tap: read; hold: wheel)", kPolled, SDL_SCANCODE_C, SDL_GAMEPAD_BUTTON_LEFT_SHOULDER},
    // (Paper Mario 64's Z: the Z key, free. A controller's way is the game's L, its left trigger, which Mario doesn't
    // use in the field: tapped where no paper note is near (with "Read paper notes with A" on, a note nearby or not),
    // a hold being the notes' quick wheel: pm64_spin_pc.c; touch: the Spin Dash button, a swirl)
    {"spin_dash", "Spin Dash", kPolled, SDL_SCANCODE_Z, kPadNone},
    // (a controller's way is the game's Z, free in the field, and the game's R until Mario has the Paper Curse (then R
    // is Paper Mode's): held, item_wheel_pc.c)
    {"item_wheel", "Item wheel (hold)", kPolled, SDL_SCANCODE_I, kPadNone},
    // (no key or button by default: an Experimental showing-off switch, bound by those who want one; its handler,
    // remake_toggle.cpp's, does nothing while no remake look is on)
    {"remake_look", "Remake look (on, off)", kPress, 0, kPadNone},
    // (O, a free key, by default; no controller button, as GitHub #89 asked for one of the player's choosing (every
    // button is the game's in a battle); touch: the AUTO button, with its setting on: gameplus_pc.c's portAcAutoToggle)
    {"ac_auto", "Automatic action commands (on, off)", kPress, SDL_SCANCODE_O, kPadNone},
    // (T for texture: texture_packs.cpp's handler saves what the scene draws as PNGs, for a pack; a controller's way
    // is Back + LB (input parity: it was keyboard-only), and the Start menu's Games and mods > Texture pack list
    // row by a controller, a click or a tap)
    {"tex_dump", "Dump the scene's textures", kPress, SDL_SCANCODE_T, combo(kBack, SDL_GAMEPAD_BUTTON_LEFT_SHOULDER)},
    // (Quick states' slot used last, quick_states.cpp: no key or button by default, every free key and Back combo
    // being taken; F5 and F8 stay slot 1's. They do nothing while Quick states is off)
    {"quick_save", "Quick save (last slot)", kPress, 0, kPadNone},
    {"quick_load", "Quick load (last slot)", kPress, 0, kPadNone},
    // (Clip that, clip_that.cpp: K, a free key, and Back + the left stick pressed in (the stick alone is the quick
    // swap's, which a combo leaves alone); it does nothing while Clip that is off)
    {"clip", "Clip that", kPress, SDL_SCANCODE_K, combo(kBack, SDL_GAMEPAD_BUTTON_LEFT_STICK)},
    // (Find your way by sound, sound_guide.cpp: J, a free key; no controller button by default, every Back combo being
    // taken: the settings row's Where am I? button, the Start menu's Settings key, or one bound here; it does nothing while the guide is off)
    {"where_am_i", "Where am I?", kPress, SDL_SCANCODE_J, kPadNone},
    // (Battle log, battle_log.cpp: U, a free key (B is Battle status's); no controller button by default, every Back combo being taken: a
    // battle's Tactics has it, and the settings row's Open button; it does nothing while the log is off)
    {"battle_log", "Battle log", kPress, SDL_SCANCODE_U, kPadNone},
    // (Battle status on one key, battle_status_aurora.c: B, a free key (the game's B is E); no controller button by
    // default, every button being the game's in a battle (as for automatic action commands, GitHub #89): one of the
    // player's choosing, or a tap or a click on Mario's HP and FP; it does nothing outside a battle)
    {"battle_status", "Battle status", kPress, SDL_SCANCODE_B, kPadNone},
    // (Ask Kersti, ss_kersti.cpp: no key or button of its own by default: its way is the game's Y, free in the field
    // but on a boat or plane panel (a controller's Y, the keyboard's F; ss_kersti_pc.c), one press on every input,
    // and a tap or a click on her; a key or a button of the player's choosing here too. The Partner hint asks her too)
    {"ask_kersti", "Ask Kersti", kPress, 0, kPadNone},
    // (Stick spin, assist_pc.c (GitHub #129): N, a free key; no controller button by default, every Back combo being
    // taken and the face buttons the game's: the move's own button held with the stick let go does it on every device
    // (Hold to spin, on by default), or a button of the player's choosing here, as the issue's player asked)
    {"stick_spin", "Stick spin (hold)", kPolled, SDL_SCANCODE_N, kPadNone},
};
// the old settings' choices (gameplus2.cpp, rewind.cpp), for -1 and kPadLegacy
constexpr SDL_Scancode kWalkKeys[] = {SDL_SCANCODE_LSHIFT, SDL_SCANCODE_LCTRL, SDL_SCANCODE_LALT, SDL_SCANCODE_RSHIFT};
constexpr int kWalkPads[] = {SDL_GAMEPAD_BUTTON_RIGHT_STICK, SDL_GAMEPAD_BUTTON_LEFT_STICK,
                             SDL_GAMEPAD_BUTTON_LEFT_PADDLE1, SDL_GAMEPAD_BUTTON_MISC1};
// (rewind_pad's first choice was none: now Back + B, rewind's default, which works only with Rewind on)
constexpr int kRewindPads[] = {combo(kBack, SDL_GAMEPAD_BUTTON_EAST), SDL_GAMEPAD_BUTTON_MISC1,
                               SDL_GAMEPAD_BUTTON_LEFT_PADDLE1, SDL_GAMEPAD_BUTTON_RIGHT_PADDLE1};

PortBindHandler sHandlers[PORT_BIND_COUNT]; // (zero before any static initializer runs)

ActionSettings sSet[PORT_BIND_COUNT];
// "Wheel on L" (wheel_on_l, on by default; GitHub request via #support: the remake's partner switch is on L): the left shoulder is the
// Partner wheel's default controller button and the left stick press (the wheel's old one) goes to Paper notes, for
// the two actions' defaults only; a button the player chose for either stays theirs
int* sWheelOnL;
// ...whose stored button (the plain default's: the wheel the left stick press, the notes the left shoulder, as 0.7.0
// had them) is the player's own pick, not the default: bind_<id>_pad_own. 0 in every older file and profile, which
// can't say; read as it is, whatever Wheel on L says
int* sWheelOwn[2];
int* wheelOwn(int action) {
  return action == PORT_BIND_QUICK_SWAP ? sWheelOwn[0] : action == PORT_BIND_NOTE_READ ? sWheelOwn[1] : nullptr;
}

const bool sDeclared = [] {
  sWheelOnL = portSettingsDeclare("wheel_on_l", 1, 0, 1);
  sWheelOwn[0] = portSettingsDeclare("bind_quick_swap_pad_own", 0, 0, 1);
  sWheelOwn[1] = portSettingsDeclare("bind_notes_read_pad_own", 0, 0, 1);
  for (int i = 0; i < PORT_BIND_COUNT; i++) {
    const ActionRow& a = kActions[i];
    char name[64];
    if (a.keySetting != nullptr) {
      sSet[i].key = portSettingsDeclare(a.keySetting, a.key, 0, kKeyMax);
    } else {
      std::snprintf(name, sizeof(name), "bind_%s_key", a.id);
      sSet[i].key = portSettingsDeclare(name, a.key, -1, kKeyMax);
    }
    std::snprintf(name, sizeof(name), "bind_%s_key2", a.id);
    sSet[i].key2 = portSettingsDeclare(name, 0, 0, kKeyMax);
    std::snprintf(name, sizeof(name), "bind_%s_pad", a.id);
    sSet[i].pad = portSettingsDeclare(name, a.pad, kPadLegacy, kPadMax);
    std::snprintf(name, sizeof(name), "bind_%s_pad2", a.id);
    sSet[i].pad2 = portSettingsDeclare(name, kPadNone, kPadNone, kPadMax);
  }
  return true;
}();

int legacy(const char* key, int count) {
  const int* v = portSettingsFind(key);
  return v != nullptr && *v >= 0 && *v < count ? *v : 0;
}

// an action's bindings now
// an action's key: the scancode and its modifiers (keyValueBind), or 0
int actionKey(int a, int col) {
  int v = col == 0 ? *sSet[a].key : *sSet[a].key2;
  if (v < 0 && a == PORT_BIND_WALK_BOOST) {
    v = kWalkKeys[legacy("walk_boost_key", 4)];
  }
  return v > 0 && (v & kScMask) > 0 ? v : 0;
}
// an action's default controller button with Wheel on L: the wheel's and the notes' swap places
int wheelOnLDefault(int a, int v) {
  if (sWheelOnL != nullptr && *sWheelOnL != 0) {
    if (a == PORT_BIND_QUICK_SWAP && v == SDL_GAMEPAD_BUTTON_LEFT_STICK) {
      return SDL_GAMEPAD_BUTTON_LEFT_SHOULDER;
    }
    if (a == PORT_BIND_NOTE_READ && v == SDL_GAMEPAD_BUTTON_LEFT_SHOULDER) {
      return SDL_GAMEPAD_BUTTON_LEFT_STICK;
    }
  }
  return v;
}
// an action's controller binding: n 0 the first, 1 the second
Bind actionPad(int a, int n) {
  if (n != 0) {
    return padBind(*sSet[a].pad2);
  }
  int v = wheelOwn(a) != nullptr && *wheelOwn(a) != 0 ? *sSet[a].pad : wheelOnLDefault(a, *sSet[a].pad);
  if (v == kPadLegacy) {
    v = a == PORT_BIND_REWIND ? kRewindPads[legacy("rewind_pad", 4)] : kWalkPads[legacy("walk_boost_pad", 4)];
  }
  return padBind(v);
}
Bind actionDefault(int a, int col) {
  const ActionRow& r = kActions[a];
  if (col == 2) {
    int pad = r.pad;
    if (gPortSettingDefault != nullptr) { // (a game whose buttons are others has defaults of its own)
      char name[64];
      std::snprintf(name, sizeof(name), "bind_%s_pad", r.id);
      pad = gPortSettingDefault(name, pad);
    }
    return padBind(pad == kPadLegacy ? (a == PORT_BIND_REWIND ? kRewindPads[0] : kWalkPads[0]) : wheelOnLDefault(a, pad));
  }
  return col == 0 ? keyBind(r.key < 0 ? kWalkKeys[0] : r.key) : Bind{};
}

// --- Doing the actions ---------------------------------------------------------

bool buttonValid(int b) { return b >= 0 && b < SDL_GAMEPAD_BUTTON_COUNT; }

int sKeyHeld[PORT_BIND_COUNT]; // the key holding a Hold action down (0 none)

bool call(int a, int down, int repeat) {
  if (sHandlers[a] == nullptr || (kActions[a].kind == kPress && !down)) {
    return false;
  }
  static const bool sTest = SDL_getenv("TTYD_BINDINGS_TEST") != nullptr;
  if (sTest) {
    std::printf("[bindings] action %s %s\n", kActions[a].id, down ? "down" : "up");
    std::fflush(stdout);
  }
  return sHandlers[a](down, repeat) != 0;
}

// a controller's state for combos and Hold actions
struct PadState {
  SDL_JoystickID id = 0;
  int holding[SDL_GAMEPAD_BUTTON_COUNT];  // the Hold action this button pressed (-1 none)
  int deferred[SDL_GAMEPAD_BUTTON_COUNT]; // the Press action waiting for this button's release (-1)
  bool comboUsed[SDL_GAMEPAD_BUTTON_COUNT];
  bool axisDown[SDL_GAMEPAD_AXIS_COUNT];  // a trigger pulled past halfway, as last seen (axisActions)
  int axisHolding[SDL_GAMEPAD_AXIS_COUNT]; // the Hold action a trigger pressed (-1 none)
};
std::vector<PadState> sPads;
struct ActiveCombo {
  SDL_JoystickID id;
  int action, a, b;
};
std::vector<ActiveCombo> sCombos;

PadState& padState(SDL_JoystickID id) {
  for (PadState& s : sPads) {
    if (s.id == id) {
      return s;
    }
  }
  PadState s;
  s.id = id;
  std::fill(std::begin(s.holding), std::end(s.holding), -1);
  std::fill(std::begin(s.deferred), std::end(s.deferred), -1);
  std::fill(std::begin(s.comboUsed), std::end(s.comboUsed), false);
  std::fill(std::begin(s.axisDown), std::end(s.axisDown), false);
  std::fill(std::begin(s.axisHolding), std::end(s.axisHolding), -1);
  sPads.push_back(s);
  return sPads.back();
}

// b is one of an action's combos (so alone it waits for its release)
bool inCombo(int b) {
  for (int a = 0; a < PORT_BIND_COUNT; a++) {
    for (int n = 0; n < 2; n++) {
      const Bind p = actionPad(a, n);
      if (p.type == Bind::Combo && (p.a == b || p.b == b)) {
        return true;
      }
    }
  }
  return false;
}

bool comboButtonUsed(SDL_JoystickID id, int b) {
  for (const PadState& s : sPads) {
    if (s.id == id && s.comboUsed[b]) {
      return true;
    }
  }
  return false;
}

void releaseAll() {
  for (int a = 0; a < PORT_BIND_COUNT; a++) {
    if (sKeyHeld[a] != 0) {
      sKeyHeld[a] = 0;
      call(a, 0, 0);
    }
  }
  for (PadState& s : sPads) {
    for (int b = 0; b < SDL_GAMEPAD_BUTTON_COUNT; b++) {
      if (s.holding[b] >= 0) {
        call(s.holding[b], 0, 0);
      }
      s.holding[b] = s.deferred[b] = -1;
      s.comboUsed[b] = false;
    }
    for (int x = 0; x < SDL_GAMEPAD_AXIS_COUNT; x++) {
      if (s.axisHolding[x] >= 0) {
        call(s.axisHolding[x], 0, 0);
      }
      s.axisHolding[x] = -1;
      // (a trigger still held when the controls come back is no fresh press: axisActions waits for its release)
    }
  }
  for (const ActiveCombo& c : sCombos) {
    call(c.action, 0, 0);
  }
  sCombos.clear();
}

// a combo on Start and Back: the settings page's safety chord (settingsSafety)
bool startBackChord(const Bind& p) {
  return p.type == Bind::Combo && ((p.a == SDL_GAMEPAD_BUTTON_START && p.b == SDL_GAMEPAD_BUTTON_BACK) ||
                                   (p.a == SDL_GAMEPAD_BUTTON_BACK && p.b == SDL_GAMEPAD_BUTTON_START));
}

int buttonDown(SDL_JoystickID id, int b) {
  PadState& st = padState(id);
  if (!buttonValid(b)) {
    return 0;
  }
  bool used = false;
  for (int a = 0; a < PORT_BIND_COUNT; a++) {
    for (int n = 0; n < 2; n++) { // (its first binding or its second: once)
      const Bind p = actionPad(a, n);
      if (p.type != Bind::Combo || !hostAllowed(a) || kActions[a].kind == kPolled) {
        continue;
      }
      const int other = p.a == b ? p.b : p.b == b ? p.a : -1;
      if (other < 0 || !hostButtonHeld(id, other) || (!hostPageOpen() && hostGameButtonIs(id, p.a) && hostGameButtonIs(id, p.b))) {
        continue;
      }
      if (startBackChord(p) && !hostSettingsOnPad(id)) {
        // (no button of this controller opens the settings page: Start and Back held are the way back to it
        // (settingsSafety), so a combo on those two, Back to the launcher's by default, gives way; it asked
        // its question on the page at once and the plain page never came: padbind_page_menu)
        continue;
      }
      if (st.comboUsed[p.a] && st.comboUsed[p.b]) {
        // (both pressed in one frame: the first one's event found the other held and did it already; once)
        used = true;
        break;
      }
      for (int x : {p.a, p.b}) {
        st.comboUsed[x] = true;
        st.deferred[x] = -1;
        if (st.holding[x] >= 0) { // the first button's own Hold action gives way to the combo
          call(st.holding[x], 0, 0);
          st.holding[x] = -1;
        }
      }
      call(a, 1, 0);
      if (kActions[a].kind == kHold) {
        sCombos.push_back({id, a, p.a, p.b});
      }
      used = true;
      break;
    }
  }
  if (used) {
    return 1;
  }
  for (int a = 0; a < PORT_BIND_COUNT; a++) {
    const Bind p0 = actionPad(a, 0), p1 = actionPad(a, 1);
    const Bind p = p0.type == Bind::Button && p0.a == b ? p0 : p1;
    if (p.type != Bind::Button || p.a != b || !hostAllowed(a) || kActions[a].kind == kPolled) {
      continue;
    }
    if (!hostPageOpen() && hostGameButtonIs(id, b)) {
      continue; // the player gave it to one of the game's buttons: the game's
    }
    if (kActions[a].kind == kPress && inCombo(b)) {
      st.deferred[b] = a;
      used = true;
      continue;
    }
    used = call(a, 1, 0) || used;
    if (kActions[a].kind == kHold) {
      st.holding[b] = a;
      used = true;
    }
  }
  return used ? 1 : 0;
}

// each frame: Press and Hold actions on a trigger (an axis has no down and up events of its own): pulled past
// halfway, pressed; back under a quarter, let go. Held actions (Spin Dash...) read it in actionPadHeld.
void axisActions() {
  for (const SDL_JoystickID id : hostPads()) {
    PadState& st = padState(id);
    for (int ax : {SDL_GAMEPAD_AXIS_LEFT_TRIGGER, SDL_GAMEPAD_AXIS_RIGHT_TRIGGER}) {
      const int v = hostAxis(id, ax);
      const bool down = st.axisDown[ax] ? v >= 8192 : v >= 16384;
      if (down == st.axisDown[ax]) {
        continue;
      }
      st.axisDown[ax] = down;
      if (!down) {
        if (st.axisHolding[ax] >= 0) {
          call(st.axisHolding[ax], 0, 0);
          st.axisHolding[ax] = -1;
        }
        continue;
      }
      if (hostCapturing()) {
        continue; // (the answer to a question, not a press)
      }
      for (int a = 0; a < PORT_BIND_COUNT; a++) {
        const Bind p0 = actionPad(a, 0), p1 = actionPad(a, 1);
        const bool mine = (p0.type == Bind::Axis && p0.a == ax && p0.b > 0) || (p1.type == Bind::Axis && p1.a == ax && p1.b > 0);
        if (!mine || !hostAllowed(a) || kActions[a].kind == kPolled || (!hostPageOpen() && hostGameAxisIs(id, ax, 1))) {
          continue;
        }
        if (SDL_getenv("TTYD_PADBIND_TEST") != nullptr) {
          std::printf("[padbind] trigger %d pressed: %s\n", ax, kActions[a].id);
          std::fflush(stdout);
        }
        call(a, 1, 0);
        if (kActions[a].kind == kHold) {
          st.axisHolding[ax] = a;
        }
      }
    }
  }
}

int buttonUp(SDL_JoystickID id, int b) {
  if (!buttonValid(b)) {
    return 0;
  }
  PadState& st = padState(id);
  bool used = false;
  for (size_t i = 0; i < sCombos.size();) {
    if (sCombos[i].id == id && (sCombos[i].a == b || sCombos[i].b == b)) {
      call(sCombos[i].action, 0, 0);
      sCombos.erase(sCombos.begin() + static_cast<long>(i));
      used = true;
    } else {
      i++;
    }
  }
  if (st.holding[b] >= 0) {
    call(st.holding[b], 0, 0);
    st.holding[b] = -1;
    used = true;
  }
  if (st.deferred[b] >= 0) {
    const int a = st.deferred[b];
    st.deferred[b] = -1;
    if (!st.comboUsed[b] && hostAllowed(a)) {
      call(a, 1, 0);
    }
    used = true;
  }
  st.comboUsed[b] = false;
  return used ? 1 : 0;
}

// a key pressed, with these modifiers held: the actions on it whose
// modifiers are all held, those with the most of them (Ctrl + F5 over F5);
// one with none gives way to the game's own key
int keyDown(int sc, bool repeat, int modsHeld) {
  if (sc <= 0) {
    return 0;
  }
  const int held = modsHeld & ~modBit(sc);
  int fits[PORT_BIND_COUNT], best = -1;
  for (int a = 0; a < PORT_BIND_COUNT; a++) {
    fits[a] = -1;
    for (int col = 0; col < 2 && kActions[a].kind != kPolled; col++) {
      const Bind k = keyValueBind(actionKey(a, col));
      if (k.type == Bind::Key && k.a == sc && (k.b & ~held) == 0) {
        fits[a] = std::max(fits[a], modCount(k.b));
      }
    }
    best = std::max(best, fits[a]);
  }
  if (best < 0 || (best == 0 && hostGameKeyIs(sc))) {
    return 0;
  }
  bool used = false;
  for (int a = 0; a < PORT_BIND_COUNT; a++) {
    if (fits[a] != best) {
      continue;
    }
    if (kActions[a].kind == kHold) {
      if (!repeat && sKeyHeld[a] == 0) {
        sKeyHeld[a] = sc;
        used = call(a, 1, 0) || used;
      } else {
        used = true; // (a held key's repeats are its own)
      }
      continue;
    }
    used = call(a, 1, repeat ? 1 : 0) || used;
  }
  return used ? 1 : 0;
}

int keyUp(int sc) {
  bool used = false;
  for (int a = 0; a < PORT_BIND_COUNT; a++) {
    if (sKeyHeld[a] == sc && sc != 0) {
      sKeyHeld[a] = 0;
      call(a, 0, 0);
      used = true;
    }
  }
  return used ? 1 : 0;
}

// a trigger or stick direction pulled past halfway
bool axisHeld(SDL_JoystickID id, int axis, int sign) {
  return axis >= 0 && axis < SDL_GAMEPAD_AXIS_COUNT && hostAxis(id, axis) * sign >= 16384;
}

// an action's key held now: its scancode, and all of its modifiers (one with
// none: unless it is also one of the game's keys)
bool actionKeyHeld(int action) {
  const bool typing = hostTyping();
  for (int col = 0; col < 2 && !typing; col++) {
    const Bind k = keyValueBind(actionKey(action, col));
    if (k.type != Bind::Key || !hostKeyHeld(k.a)) {
      continue;
    }
    if (k.b == 0 ? !hostGameKeyIs(k.a) : (hostModsHeld() & k.b) == k.b) {
      return true;
    }
  }
  return false;
}

// an action's controller bindings held on a controller
bool actionPadHeld(int action, SDL_JoystickID id) {
  for (int n = 0; n < 2 && id != 0; n++) {
    const Bind p = actionPad(action, n);
    if (p.type == Bind::Button && hostButtonHeld(id, p.a) && !hostGameButtonIs(id, p.a)) {
      return true;
    }
    if (p.type == Bind::Combo && hostButtonHeld(id, p.a) && hostButtonHeld(id, p.b)) {
      return true;
    }
    if (p.type == Bind::Axis && axisHeld(id, p.a, p.b) && !hostGameAxisIs(id, p.a, p.b)) {
      return true;
    }
  }
  return false;
}

int actionWhat(int action, int pad, int* a, int* b) {
  if (action < 0 || action >= PORT_BIND_COUNT) {
    return 0;
  }
  const Bind w = pad != 0 ? actionPad(action) : keyValueBind(actionKey(action, 0));
  *a = w.a;
  *b = w.b;
  switch (w.type) {
  case Bind::Key: return 1;
  case Bind::Button: return 2;
  case Bind::Combo: return 3;
  case Bind::Axis: return 4;
  default: return 0;
  }
}

} // namespace bindact

extern "C" void portBindingsSetHandler(int action, PortBindHandler handler) {
  if (action >= 0 && action < PORT_BIND_COUNT) {
    bindact::sHandlers[action] = handler;
  }
}
