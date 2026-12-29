// The keys and buttons of Paper Cut's own actions (extern/paper_cut/settings/bind_actions.cpp), read from this game's
// keyboard and controllers. What an action does is told by Paper Cut's files that have it.
//
// The player's keys of the game come first, as in Paper Cut: an action on a key that also plays the game does nothing. Two
// buttons held together do nothing when both are the game's. Minus and the sticks pressed in don't count as such: the game has
// no use for the sticks' and minus opens the menu as plus does. So each pair of Paper Cut's (minus and another, both sticks)
// works, the game never sees its buttons, and minus alone opens the menu when it is let go.
#include <imgui.h>

#include <SDL3/SDL_keyboard.h>

#include <map>

#include "bind_actions.h"
#include "bindings/bindings.h"
#include "comfort_bindings.h"
#include "encore/restart.h"
#include "framework/kit.h"
#include "hud/keys.h"
#include "pce/controls.h"
#include "pce/steady.h"
#include "pce/hotkeys.h"
#include "pce/input.h"
#include "pce/pads.h"
#include "pce/touch.h"
#include "pce/window.h"
#include "port/levels.h"
#include "port/savestate.h"
#include "shared/shared.h"

int portMapEditorState();  // map_editor.cpp: 1 it has the controls, 2 its test play, 0 it isn't open

namespace bindact {
extern PortBindHandler sHandlers[PORT_BIND_COUNT];
}

namespace {

using namespace pce;

/** Windows' number of a key, as the rest of the program counts them; 0: it has none there. */
int GetKey(int scancode) {
    static const struct {
        int scancode, key;
    } KEYS[] = {
        {SDL_SCANCODE_0, '0'}, {SDL_SCANCODE_RETURN, 0x0d}, {SDL_SCANCODE_ESCAPE, 0x1b}, {SDL_SCANCODE_BACKSPACE, 0x08},
        {SDL_SCANCODE_TAB, 0x09}, {SDL_SCANCODE_SPACE, 0x20}, {SDL_SCANCODE_MINUS, 0xbd}, {SDL_SCANCODE_EQUALS, 0xbb},
        {SDL_SCANCODE_LEFTBRACKET, 0xdb}, {SDL_SCANCODE_RIGHTBRACKET, 0xdd}, {SDL_SCANCODE_BACKSLASH, 0xdc},
        {SDL_SCANCODE_SEMICOLON, 0xba}, {SDL_SCANCODE_APOSTROPHE, 0xde}, {SDL_SCANCODE_GRAVE, 0xc0},
        {SDL_SCANCODE_COMMA, 0xbc}, {SDL_SCANCODE_PERIOD, 0xbe}, {SDL_SCANCODE_SLASH, 0xbf}, {SDL_SCANCODE_INSERT, 0x2d},
        {SDL_SCANCODE_DELETE, 0x2e}, {SDL_SCANCODE_HOME, 0x24}, {SDL_SCANCODE_END, 0x23}, {SDL_SCANCODE_PAGEUP, 0x21},
        {SDL_SCANCODE_PAGEDOWN, 0x22}, {SDL_SCANCODE_UP, 0x26}, {SDL_SCANCODE_DOWN, 0x28}, {SDL_SCANCODE_LEFT, 0x25},
        {SDL_SCANCODE_RIGHT, 0x27}, {SDL_SCANCODE_KP_0, 0x60}, {SDL_SCANCODE_LSHIFT, 0xa0}, {SDL_SCANCODE_RSHIFT, 0xa1},
        {SDL_SCANCODE_LCTRL, 0xa2}, {SDL_SCANCODE_RCTRL, 0xa3}, {SDL_SCANCODE_LALT, 0xa4}, {SDL_SCANCODE_RALT, 0xa5},
        {SDL_SCANCODE_LGUI, 0x5b}, {SDL_SCANCODE_RGUI, 0x5c},
    };
    if (scancode >= SDL_SCANCODE_A && scancode <= SDL_SCANCODE_Z) {
        return 'A' + scancode - SDL_SCANCODE_A;
    }
    if (scancode >= SDL_SCANCODE_1 && scancode <= SDL_SCANCODE_9) {
        return '1' + scancode - SDL_SCANCODE_1;
    }
    if (scancode >= SDL_SCANCODE_KP_1 && scancode <= SDL_SCANCODE_KP_9) {
        return 0x61 + scancode - SDL_SCANCODE_KP_1;
    }
    if (scancode >= SDL_SCANCODE_F1 && scancode <= SDL_SCANCODE_F12) {
        return 0x70 + scancode - SDL_SCANCODE_F1;
    }
    for (const auto& known : KEYS) {
        if (known.scancode == scancode) {
            return known.key;
        }
    }
    return 0;
}

/** SDL's button for each place in input::Button. The triggers are axes there. */
const int PAD_BUTTONS[] = {
    SDL_GAMEPAD_BUTTON_SOUTH, SDL_GAMEPAD_BUTTON_EAST, SDL_GAMEPAD_BUTTON_WEST, SDL_GAMEPAD_BUTTON_NORTH,
    SDL_GAMEPAD_BUTTON_LEFT_STICK, SDL_GAMEPAD_BUTTON_RIGHT_STICK, SDL_GAMEPAD_BUTTON_LEFT_SHOULDER,
    SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER, -1, -1, SDL_GAMEPAD_BUTTON_START, SDL_GAMEPAD_BUTTON_BACK,
    SDL_GAMEPAD_BUTTON_DPAD_LEFT, SDL_GAMEPAD_BUTTON_DPAD_UP, SDL_GAMEPAD_BUTTON_DPAD_RIGHT, SDL_GAMEPAD_BUTTON_DPAD_DOWN,
};
const int BUTTONS = sizeof(PAD_BUTTONS) / sizeof(PAD_BUTTONS[0]);
const int PLACE_STICK = 4, PLACE_RIGHT_STICK = 5, PLACE_ZL = 8, PLACE_ZR = 9, PLACE_MINUS = 11;

/** The number of the controller player 1 plays on. The others' is their place in pce/pads.h and one, as 0 is none. */
const SDL_JoystickID MAIN = input::PAD_COUNT + 1;

/** The place of an SDL button in input::Button, or -1. */
int GetPlace(int button) {
    for (int i = 0; i < BUTTONS; i++) {
        if (PAD_BUTTONS[i] == button) {
            return i;
        }
    }
    return -1;
}

/** Whether the button at this place of a controller plays one of the game's (see above for the three that never do). */
bool IsGamePlace(int place) {
    for (int i = 0; place >= 0 && i < input::BUTTON_COUNT; i++) {
        if (i != PLACE_STICK && i != PLACE_RIGHT_STICK && i != PLACE_MINUS &&
            (bindings::GetPadButton(i) == place || bindings::GetCell(i, bindings::CELL_SECOND_BUTTON) == place)) {
            return true;
        }
    }
    return false;
}

input::PlayerState GetPad(SDL_JoystickID id) {
    if (id == MAIN) {
        return input::GetMainPadState();
    }
    const int pad = static_cast<int>(id) - 1;
    input::PlayerState state = input::GetPad(pad);
    const bool isTraded = input::GetStandIn() >= 0 && pad == input::GetHostPad();
    if (pad >= 0 && ((input::GetTakenPads() & 1u << pad) != 0 || isTraded)) {
        state.buttons &= ~input::Button_Minus;  // players 2 to 4 leave with minus and plus: neither is a shortcut of theirs
    }
    return state;
}

/** Whether this place's controller is player 1's, which is asked by its own number. */
bool IsMain(int pad) { return pad == input::GetMainPad() && input::GetMainPadState().connected; }

// ---------------------------------------------------------------------------------------------------------------------
// The pairs' buttons, which the game doesn't get
// ---------------------------------------------------------------------------------------------------------------------

uint32_t s_Kept = 0;        // buttons of player 1's controller that made a pair, until they are let go
bool s_IsMinusHeld = false;  // minus is down, and may still become a pair's
bool s_IsMinusUsed = false;
int s_MinusFrames = 0;       // it was let go alone: so long the game gets it now
bool s_IsTelling = false;    // Paper Cut's code is told of a button
const int FRAMES_TO_REPEAT = 30, FRAMES_BETWEEN_REPEATS = 3;  // a key that is held, as a keyboard does it

/** Looks for pairs before the game reads the controller. True: something is kept from it or given to it. */
bool LookForPairs() {
    if (input::AreHandsHeld()) {  // a run that is recorded or played again: these buttons are this device's own, and the run is not
        s_Kept = 0;
        s_IsMinusHeld = false;
        s_MinusFrames = 0;
        return false;
    }
    const uint32_t held = input::GetMainPadState().buttons;
    s_Kept &= held;
    bool hasMinusPair = false;
    for (int action = 0; action < PORT_BIND_COUNT; action++) {
        for (int n = 0; n < 2; n++) {
            const bindact::Bind bind = bindact::actionPad(action, n);
            const int first = GetPlace(bind.a), second = GetPlace(bind.b);
            if (bind.type != bindact::Bind::Combo || first < 0 || second < 0 || (IsGamePlace(first) && IsGamePlace(second)) ||
                (bindact::kActions[action].kind != bindact::kPolled && bindact::sHandlers[action] == nullptr) || !bindact::hostAllowed(action)) {
                continue;
            }
            const uint32_t both = 1u << first | 1u << second;
            s_Kept |= (held & both) == both ? both : 0;
            hasMinusPair = hasMinusPair || first == PLACE_MINUS || second == PLACE_MINUS;
        }
    }
    static uint32_t s_Before = 0;
    const uint32_t pressed = held & ~s_Before;
    s_Before = held;
    const bool isMinus = (held & 1u << PLACE_MINUS) != 0 && !IsGamePlace(PLACE_MINUS);
    if (isMinus && !s_IsMinusHeld) {
        s_IsMinusUsed = false;
    }
    if (!isMinus && s_IsMinusHeld && !s_IsMinusUsed) {
        s_MinusFrames = 2;
    }
    // (another button pressed while it is down was meant for a pair, also when what the pair does is switched off)
    s_IsMinusUsed = s_IsMinusUsed || (s_Kept & 1u << PLACE_MINUS) != 0 || !hasMinusPair || (isMinus && (pressed & ~(1u << PLACE_MINUS)) != 0);
    s_IsMinusHeld = isMinus;
    return s_Kept != 0 || (isMinus && hasMinusPair) || s_MinusFrames > 0;
}

keys::Filter s_Pairs(LookForPairs, [](input::PlayerState& pad) {
    const uint32_t kept = s_Kept | (s_IsMinusHeld ? 1u << PLACE_MINUS : 0);
    for (int control = 0; control < input::BUTTON_COUNT; control++) {
        const int place = bindings::GetPadButton(control);
        if (place >= 0 && (kept & 1u << place) != 0) {
            pad.buttons &= ~(1u << control);
        }
    }
    if (s_MinusFrames > 0) {
        s_MinusFrames--;
        pad.buttons |= input::Button_Minus;
    }
});

/** A game button's second one on player 1's controller. */
uint32_t GetSecondsHeld() {
    const input::PlayerState pad = input::GetMainPadState();
    const uint32_t held = input::AreHandsHeld() ? 0 : (pad.buttons & ~s_Kept) | input::GetStickPlaces(pad.leftX, pad.leftY, pad.rightX, pad.rightY);
    uint32_t controls = 0;
    for (int control = 0; control < input::BUTTON_COUNT && held != 0; control++) {
        const int place = bindings::GetCell(control, bindings::CELL_SECOND_BUTTON);
        controls |= place >= 0 && (held & 1u << place) != 0 ? 1u << control : 0;
    }
    return controls;
}

keys::Filter s_Seconds([] { return GetSecondsHeld() != 0; }, [](input::PlayerState& pad) { pad.buttons |= GetSecondsHeld(); });

/** A key that the map editor or a level has a use for just now: it must not do an action of the same key as well. */
bool IsTaken(int scancode) {
    switch (portMapEditorState()) {
    case 1:  // it is being edited: the letters, the arrows, Escape to Space, the brackets, F1, Insert to Page Down
        return (scancode >= SDL_SCANCODE_A && scancode <= SDL_SCANCODE_Z) || (scancode >= SDL_SCANCODE_ESCAPE && scancode <= SDL_SCANCODE_SPACE) ||
               scancode == SDL_SCANCODE_LEFTBRACKET || scancode == SDL_SCANCODE_RIGHTBRACKET || scancode == SDL_SCANCODE_F1 ||
               (scancode >= SDL_SCANCODE_INSERT && scancode <= SDL_SCANCODE_UP);
    case 2:  // its test play
        return scancode == SDL_SCANCODE_T || scancode == SDL_SCANCODE_TAB;
    default:
        break;
    }
    // F4 begins one of the player's levels again; F2 opens the list of a level of features/levels, which keeps the file, too.
    return (scancode == SDL_SCANCODE_F4 && portLevelPlaying() != 0) || (scancode == SDL_SCANCODE_F2 && portLevelHeld() == 0 && pce_KeepsFile());
}

/** The actions' keys and the controllers' buttons since the last frame. */
void Update() {
    static std::map<int, int> s_Keys;  // how many frames each was held until the last one, by the scancode
    static uint32_t s_Buttons[MAIN];
    static bool s_IsThere[MAIN];

    std::map<int, int> keys;
    for (int action = 0; action < PORT_BIND_COUNT; action++) {
        for (int column = 0; column < 2; column++) {
            const int scancode = bindact::keyValueBind(bindact::actionKey(action, column)).a;
            if (scancode > 0 && keys.find(scancode) == keys.end()) {
                const auto before = s_Keys.find(scancode);
                keys[scancode] = !bindact::hostKeyHeld(scancode) ? 0 : before != s_Keys.end() ? before->second + 1 : 1;
            }
        }
    }
    const bool isTyping = bindact::hostTyping() || bindact::hostCapturing();
    const int modifiers = bindact::hostModsHeld();
#if defined(_WIN32)
    // (the game's window isn't SDL's there, and Paper Cut asks SDL whether Shift makes a step a small one)
    SDL_SetModState((modifiers & bindact::kModShift) != 0 ? SDL_KMOD_LSHIFT : SDL_KMOD_NONE);
#endif
    for (const auto& key : keys) {
        const auto before = s_Keys.find(key.first);
        const bool wasHeld = before != s_Keys.end() && before->second != 0;
        const bool isRepeat = key.second > FRAMES_TO_REPEAT && (key.second - FRAMES_TO_REPEAT) % FRAMES_BETWEEN_REPEATS == 0;
        if (((key.second != 0 && !wasHeld) || isRepeat) && !isTyping && !IsTaken(key.first)) {
            bindact::keyDown(key.first, isRepeat, modifiers);
        } else if (key.second == 0 && wasHeld) {
            bindact::keyUp(key.first);
        }
    }
    s_Keys = keys;

    s_IsTelling = true;
    for (int pad = 0; pad < static_cast<int>(MAIN); pad++) {
        const SDL_JoystickID id = static_cast<SDL_JoystickID>(pad + 1);
        input::PlayerState state = GetPad(id);
        state.connected = state.connected && !IsMain(pad);
        if (s_IsThere[pad] && !state.connected) {
            bindact::releaseAll();
            s_Buttons[pad] = 0;
        }
        s_IsThere[pad] = state.connected;
        if (!state.connected) {
            continue;
        }
        const uint32_t changed = state.buttons ^ s_Buttons[pad];
        s_Buttons[pad] = state.buttons;
        for (int i = 0; i < BUTTONS; i++) {
            if ((changed & 1u << i) != 0 && PAD_BUTTONS[i] >= 0) {
                (state.buttons & 1u << i) != 0 ? bindact::buttonDown(id, PAD_BUTTONS[i]) : bindact::buttonUp(id, PAD_BUTTONS[i]);
            }
        }
    }
    bindact::axisActions();
    s_IsTelling = false;
}

features::EachFrame s_Frame(Update);

/** Slot 1's keys, whatever "Quick states" is on (the quick slots' own are Paper Cut's: settings/features/quick_states.cpp). */
template <int LOAD>
int UseState(int, int repeat) {
    if (repeat == 0) {
        portSaveStateRequest(0, LOAD);
    }
    return 1;
}

const bool s_AreSet = [] {
    portBindingsSetHandler(PORT_BIND_SAVE_STATE, UseState<0>);
    portBindingsSetHandler(PORT_BIND_LOAD_STATE, UseState<1>);
    // (the settings in the game's own menu: page_host.cpp)
    portBindingsSetHandler(PORT_BIND_SETTINGS, [](int, int repeat) {
        if (repeat == 0) {
            input::RequestOverlayMenuOpen(0);
        }
        return 1;
    });
    portBindingsSetHandler(PORT_BIND_DISPLAY_MODE, [](int, int repeat) {
        if (repeat == 0) {
            gfx::ToggleFullScreen();
        }
        return 1;
    });
    return true;
}();

}  // namespace

namespace bindact {

bool hostGameKeyIs(int scancode) {
    const int key = GetKey(scancode);
    const input::Controls controls = input::GetControls();
    for (const auto& control : controls.keys) {
        for (const uint8_t own : control) {
            if (key != 0 && own == key) {
                return true;
            }
        }
    }
    return false;
}

// (for an action that asks whether its button is held, one that is part of a pair now isn't free either)
bool hostGameButtonIs(SDL_JoystickID pad, int button) {
    const int place = GetPlace(button);
    return IsGamePlace(place) || (pad == MAIN && !s_IsTelling && place >= 0 && (s_Kept & 1u << place) != 0);
}

bool hostGameAxisIs(SDL_JoystickID, int axis, int) {
    return axis == SDL_GAMEPAD_AXIS_LEFT_TRIGGER    ? IsGamePlace(PLACE_ZL)
           : axis == SDL_GAMEPAD_AXIS_RIGHT_TRIGGER ? IsGamePlace(PLACE_ZR)
                                                    : true;  // the sticks are the game's
}

std::vector<SDL_JoystickID> hostPads() {
    std::vector<SDL_JoystickID> pads;
    for (int pad = 0; pad < input::PAD_COUNT; pad++) {
        if (input::GetPad(pad).connected && !IsMain(pad)) {
            pads.push_back(static_cast<SDL_JoystickID>(pad + 1));
        }
    }
    if (input::GetMainPadState().connected) {
        pads.push_back(MAIN);
    }
    return pads;
}

bool hostButtonHeld(SDL_JoystickID pad, int button) {
    const int place = GetPlace(button);
    return place >= 0 && (GetPad(pad).buttons & 1u << place) != 0;
}

int hostAxis(SDL_JoystickID pad, int axis) {
    const input::PlayerState state = GetPad(pad);
    switch (axis) {
    case SDL_GAMEPAD_AXIS_LEFTX: return state.leftX;
    case SDL_GAMEPAD_AXIS_LEFTY: return -state.leftY;  // down is positive for SDL
    case SDL_GAMEPAD_AXIS_RIGHTX: return state.rightX;
    case SDL_GAMEPAD_AXIS_RIGHTY: return -state.rightY;
    case SDL_GAMEPAD_AXIS_LEFT_TRIGGER: return (state.buttons & input::Button_ZL) != 0 ? input::STICK_MAX : 0;
    case SDL_GAMEPAD_AXIS_RIGHT_TRIGGER: return (state.buttons & input::Button_ZR) != 0 ? input::STICK_MAX : 0;
    default: return 0;
    }
}

bool hostKeyHeld(int scancode) {
    const int key = GetKey(scancode);
    return key != 0 && input::IsKeyHeld(key);
}

int hostModsHeld() {
    static const struct {
        int left, right, mod;
    } MODS[] = {{0xa2, 0xa3, kModCtrl}, {0xa0, 0xa1, kModShift}, {0xa4, 0xa5, kModAlt}, {0x5b, 0x5c, kModGui}};
    int held = 0;
    for (const auto& mod : MODS) {
        held |= input::IsKeyHeld(mod.left) || input::IsKeyHeld(mod.right) ? mod.mod : 0;
    }
    return held;
}

bool hostTyping() { return ImGui::GetCurrentContext() != nullptr && ImGui::GetIO().WantTextInput; }

// (a page that takes the mouse and the fingers takes the keys, too)
// (in the map editor and its test play Tab, the arrows and the letters are the editor's)
bool hostPageOpen() { return shared::IsPageOpen() || input::IsOverlayMenuOpen() || portMapEditorState() != 0; }

bool hostAllowed(int action) {
    // The sound and the window can be changed on every page.
    if (action == PORT_BIND_VOLUME_DOWN || action == PORT_BIND_VOLUME_UP || action == PORT_BIND_MUTE || action == PORT_BIND_DISPLAY_MODE) {
        return true;
    }
    // Minus alone is the menu's here, and the page is one of its tabs.
    if (action == PORT_BIND_SETTINGS && s_IsTelling) {
        const Bind bind = actionPad(action);
        if (bind.type == Bind::Button && bind.a == SDL_GAMEPAD_BUTTON_BACK) {
            return false;
        }
    }
    return !hostPageOpen();
}

bool hostCapturing() { return paper_cut::IsAskingForButton(); }

// Paper Cut's way back to its settings page, held Start and Back, is not here: nothing gives way to it.
bool hostSettingsOnPad(SDL_JoystickID) { return true; }

}  // namespace bindact

extern "C" int portBindingsHeld(int action) {
    if (action < 0 || action >= PORT_BIND_COUNT) {
        return 0;
    }
    if (bindact::actionKeyHeld(action)) {
        return 1;
    }
    for (const SDL_JoystickID pad : bindact::hostPads()) {
        if (bindact::actionPadHeld(action, pad)) {
            return 1;
        }
    }
    return 0;
}
