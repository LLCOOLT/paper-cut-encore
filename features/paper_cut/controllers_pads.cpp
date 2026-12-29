// The controllers for Paper Cut's code: the PAD functions that Paper Cut has on every system beside the GameCube's own
// (dolphin/pad.h). A port is a player, 0 to 3; an index is a place in the list of the controllers that are there.
//
// The game itself reads the controllers through the host, and what does what is in this game's own options (features/bindings,
// bindings_pad, controllers): nothing is kept twice. Paper Cut also wants each controller as SDL knows it, for its name, its
// kind, its light, its touchpad and its rumble. On Windows the host reads them without SDL, so SDL is started here for that,
// beside it, once somebody asks. A controller that SDL finds and the game can't be played with isn't listed.
//
// All of it is for the main thread.
#include "shared/windows_headers.h"  // before SDL, which brings the processor's own instructions
#include "imgui_layer.h"
#include "linked_kersti.h"

#define TARGET_PC 1  // the functions of this header are Paper Cut's own additions
#include <dolphin/pad.h>

#include <SDL3/SDL.h>

#include <algorithm>
#include <cstdio>
#include <iterator>
#include <mutex>
#include <string>
#include <vector>

#include "bindings/bindings.h"
#include "controllers_pads.h"
#include "coop/buttons.h"
#include "coop/coop.h"
#include "encore/features.h"
#include "framework/kit.h"
#include "framework/package.h"
#include "framework/settings.h"
#include "hid/manager.h"
#include "hud/hud.h"
#include "hud/keys.h"
#include "pce/controls.h"
#include "pce/input.h"
#include "pce/mouse.h"
#include "pce/pads.h"
#include "pce/sdl_pad.h"
#include "port/aurora_pc.h"
#include "port/bindings.h"
#include "port/settings.h"
#include "port/ss_kersti.h"

int portMapEditorState();  // map_editor.cpp: 1 it has the controls, 2 its test play, 0 it isn't open

extern "C" {
// (port/platform.h, which is for C only)
int portInputHomePort(void);
int portSettingsIsOpen(void);
int portSettingsBoxUp(void);
// The mouse in this game's menus (extern/paper_cut/settings/features/menu_mouse.cpp). Nobody's while that file is left out of
// the program: it is only called when it is there.
__attribute__((weak)) void portMenuMouseEvent(const void* sdlEvent);
// (settings/features/one_switch.cpp: 2, nobody else gets the event; 1, the game doesn't)
__attribute__((weak)) int portOneSwitchEvent(const void* sdlEvent);
}

extern "C" void portControllersInit(const char* userPath);  // extern/paper_cut/settings/features/controllers.cpp

namespace {

using namespace pce;

const int PORTS = PAD_MAX_CONTROLLERS;

// ---------------------------------------------------------------------------------------------------------------------
// The controllers there are
// ---------------------------------------------------------------------------------------------------------------------

struct Device {
    SDL_JoystickID id;
    SDL_Gamepad* pad;
    int slot;            // its place in pce/pads.h, -1: it has none (a PlayStation one on Windows, one set up by the player)
    bool isPlayStation;  // read by the host as Controller_PlayStation
};
std::vector<Device> s_Devices;
bool s_IsAsked = false;  // somebody wants to know of them
SDL_JoystickID s_TestPad = 0;  // the tests' controller as SDL knows it: player 1 plays on it (AttachTestPad)

const uint32_t NINTENDO = 0x057e, ADAPTER = 0x0337, SONY = 0x054c;

uint32_t GetProduct(SDL_Gamepad* pad) { return static_cast<uint32_t>(SDL_GetGamepadVendor(pad)) << 16 | SDL_GetGamepadProduct(pad); }

// SDL's events of the controllers, from whichever thread SDL tells of them, until the next frame.
std::mutex s_EventsMutex;
std::vector<SDL_Event> s_Events;

bool SDLCALL TakeEvent(void*, SDL_Event* event) {
#if defined(_WIN32)
    // The window isn't SDL's, so a key among its events is one that Paper Cut's own code pressed (device_keys.cpp, its tests).
    const bool isPressed = event->type == SDL_EVENT_KEY_DOWN || event->type == SDL_EVENT_KEY_UP;
#else
    const bool isPressed = false;
#endif
    if (isPressed || (event->type >= SDL_EVENT_GAMEPAD_AXIS_MOTION && event->type <= SDL_EVENT_GAMEPAD_TOUCHPAD_UP)) {
        const std::lock_guard<std::mutex> lock(s_EventsMutex);
        if (s_Events.size() < 512) {
            s_Events.push_back(*event);
        }
    }
    return true;
}

/** Whether SDL knows controllers now. On Windows that begins here; elsewhere the host has done it. */
bool Start() {
    if (SDL_WasInit(SDL_INIT_GAMEPAD) == 0) {
#if defined(_WIN32)
        static bool s_HasFailed = false;
        if (s_HasFailed) {
            return false;
        }
        SDL_SetHint(SDL_HINT_JOYSTICK_ALLOW_BACKGROUND_EVENTS, "1");  // the game's window isn't one of SDL's
        SDL_SetHint(SDL_HINT_JOYSTICK_HIDAPI_XBOX, "0");  // through XInput, whose numbers are those of the host
        if (!SDL_InitSubSystem(SDL_INIT_GAMEPAD)) {
            fprintf(stderr, "[input] SDL has no controllers: %s\n", SDL_GetError());
            s_HasFailed = true;
            return false;
        }
        portControllersInit(portSettingsUserPath());  // hundreds of controllers that neither Windows nor SDL has a layout for
#else
        return false;
#endif
    }
    // Once more after the launcher, which ends SDL, and with it whoever listens.
    SDL_RemoveEventWatch(TakeEvent, nullptr);
    SDL_AddEventWatch(TakeEvent, nullptr);
    return true;
}

#if defined(_WIN32)
/** The number that Windows has for the controller; -1: none. */
int GetWindowsNumber(SDL_Gamepad* pad) {
    const char* path = SDL_GetGamepadPath(pad);
    int number;
    return path != nullptr && sscanf(path, "XInput#%d", &number) == 1 && number >= 0 && number < input::REAL_PAD_COUNT ? number : -1;
}

// Those without one are read here for the host, on its thread (pce/pads.h).
struct Extra {
    SDL_JoystickID id = 0;
    SDL_Gamepad* pad = nullptr;
    uint16_t low = 0, high = 0;
    Uint64 until = 0;  // SDL ends a rumble by itself
};
std::mutex s_ExtraMutex;
Extra s_Extra[input::EXTRA_PAD_COUNT];

bool ReadExtra(int index, input::PlayerState* state, int32_t (*sticks)[4], int32_t (*triggers)[2]);
void ShakeExtra(int index, float low, float high);

/** The host's place of the controller: the number Windows has for it, or the one the host has given it. */
int FindSlot(SDL_Gamepad* pad, SDL_JoystickID id) {
    if (const int number = GetWindowsNumber(pad); number >= 0) {
        return number;
    }
    for (int i = 0; i < input::EXTRA_PAD_COUNT; i++) {
        if (s_Extra[i].id == id) {
            return input::GetExtraPlace(i);
        }
    }
    return -1;
}
#else
/** The host's place of the controller: it gives each new one the first that is free, in SDL's order (host/src/input.cpp). */
int FindSlot(SDL_Gamepad*, SDL_JoystickID id) {
    static SDL_JoystickID s_Slots[input::REAL_PAD_COUNT] = {};
    for (SDL_JoystickID& slot : s_Slots) {
        SDL_Gamepad* there = slot != 0 ? SDL_GetGamepadFromID(slot) : nullptr;
        slot = there != nullptr && SDL_GamepadConnected(there) ? slot : 0;
    }
    int free = -1;
    for (int i = input::REAL_PAD_COUNT - 1; i >= 0; i--) {
        if (s_Slots[i] == id) {
            return i;
        }
        free = s_Slots[i] == 0 ? i : free;
    }
    if (free >= 0) {
        s_Slots[free] = id;
    }
    return free;
}
#endif

/** The controllers that are there now. Looked for ten times a second. */
const std::vector<Device>& GetDevices() {
    static Uint64 s_Last = 0;
    static bool s_IsStarted = false;
    s_IsAsked = true;
    const Uint64 now = SDL_GetTicks();
#if defined(_WIN32)
    if (SDL_WasInit(SDL_INIT_GAMEPAD) == 0) {
        const std::lock_guard<std::mutex> lock(s_ExtraMutex);  // (the launcher's end has ended SDL)
        std::fill(std::begin(s_Extra), std::end(s_Extra), Extra());
    }
#endif
    if (s_IsStarted && now - s_Last < 100 && SDL_WasInit(SDL_INIT_GAMEPAD) != 0) {
        return s_Devices;
    }
    s_Last = now;
    s_IsStarted = s_IsStarted && SDL_WasInit(SDL_INIT_GAMEPAD) != 0;
    if (!s_IsStarted && !(s_IsStarted = Start())) {
        s_Devices.clear();
        return s_Devices;
    }
#if defined(_WIN32)
    SDL_UpdateGamepads();
#endif
    for (const Device& device : s_Devices) {
        // (after the launcher's end SDL no longer knows it, and there is nothing to close)
        if (SDL_GetGamepadFromID(device.id) == device.pad && !SDL_GamepadConnected(device.pad)) {
#if defined(_WIN32)
            const std::lock_guard<std::mutex> lock(s_ExtraMutex);
            for (Extra& extra : s_Extra) {
                extra = extra.id == device.id ? Extra() : extra;
            }
#endif
            SDL_CloseGamepad(device.pad);
        }
    }
    const std::vector<Device> before = s_Devices;
    s_Devices.clear();
    int count = 0;
    SDL_JoystickID* ids = SDL_GetGamepads(&count);
    for (int i = 0; ids != nullptr && i < count; i++) {
        const auto known = std::find_if(before.begin(), before.end(), [&](const Device& device) { return device.id == ids[i]; });
        SDL_Gamepad* pad = SDL_GetGamepadFromID(ids[i]);
        if (known == before.end() || pad == nullptr) {
            pad = SDL_OpenGamepad(ids[i]);  // (one that the host has open, too, is only counted once more)
        }
        if (pad == nullptr) {
            continue;
        }
        input::FollowLetters(pad);
        Device device = {ids[i], pad, FindSlot(pad, ids[i]), false};
#if defined(_WIN32)
        const SDL_GamepadType type = SDL_GetGamepadType(pad);
        const char* path = SDL_GetGamepadPath(pad);
        const std::string own = input::GetHostPadFile();
        device.isPlayStation = SDL_GetGamepadVendor(pad) == SONY && (type == SDL_GAMEPAD_TYPE_PS4 || type == SDL_GAMEPAD_TYPE_PS5) &&
                               path != nullptr && !own.empty() && SDL_strcasecmp(path, own.c_str()) == 0;
#endif
        s_Devices.push_back(device);
    }
    SDL_free(ids);
    const input::Controls controls = input::GetControls();
#if defined(_WIN32)
    {
        const std::lock_guard<std::mutex> lock(s_ExtraMutex);
        const auto isExtra = [&](const Device& device) {
            return GetWindowsNumber(device.pad) < 0 && !device.isPlayStation && device.id != s_TestPad &&
                   (controls.controller != input::Controller_Own || GetProduct(device.pad) != controls.ownDevice);
        };
        for (Extra& extra : s_Extra) {  // (one that the host or the player's own setup has taken over)
            const auto it = std::find_if(s_Devices.begin(), s_Devices.end(), [&](const Device& device) { return device.id == extra.id; });
            extra = it == s_Devices.end() || !isExtra(*it) ? Extra() : extra;
        }
        for (const Device& device : s_Devices) {
            if (isExtra(device) && std::none_of(std::begin(s_Extra), std::end(s_Extra), [&](const Extra& extra) { return extra.id == device.id; })) {
                const auto free = std::find_if(std::begin(s_Extra), std::end(s_Extra), [](const Extra& extra) { return extra.id == 0; });
                if (free != std::end(s_Extra)) {
                    free->id = device.id;
                    free->pad = device.pad;
                    fprintf(stderr, "[input] %s\n", SDL_GetGamepadName(device.pad));
                }
            }
        }
    }
    if (input::GetExtraPads().read == nullptr) {
        input::SetExtraPads({ReadExtra, ShakeExtra});
    }
#endif
    // One that the host doesn't read isn't listed, as choosing it would do nothing.
    s_Devices.erase(std::remove_if(s_Devices.begin(), s_Devices.end(),
                                   [&](const Device& device) {
                                       return device.slot < 0 && !device.isPlayStation && device.id != s_TestPad &&
                                              (controls.controller != input::Controller_Own || GetProduct(device.pad) != controls.ownDevice);
                                   }),
                    s_Devices.end());
    return s_Devices;
}

#if defined(_WIN32)
const int STICK_PLAY = 5000, TRIGGER_POINT = 4000;  // as the host has them for controllers of these kinds

bool ReadExtra(int index, input::PlayerState* state, int32_t (*sticks)[4], int32_t (*triggers)[2]) {
    const std::lock_guard<std::mutex> lock(s_ExtraMutex);
    SDL_Gamepad* const pad = s_Extra[index].pad;
    if (pad == nullptr || SDL_WasInit(SDL_INIT_GAMEPAD) == 0) {
        return false;
    }
    SDL_UpdateGamepads();
    if (!SDL_GamepadConnected(pad)) {
        return false;
    }
    static const SDL_GamepadButton BUTTONS_OF[input::BUTTON_COUNT] = {
        SDL_GAMEPAD_BUTTON_SOUTH, SDL_GAMEPAD_BUTTON_EAST, SDL_GAMEPAD_BUTTON_WEST, SDL_GAMEPAD_BUTTON_NORTH,
        SDL_GAMEPAD_BUTTON_LEFT_STICK, SDL_GAMEPAD_BUTTON_RIGHT_STICK, SDL_GAMEPAD_BUTTON_LEFT_SHOULDER,
        SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER, SDL_GAMEPAD_BUTTON_INVALID, SDL_GAMEPAD_BUTTON_INVALID, SDL_GAMEPAD_BUTTON_START,
        SDL_GAMEPAD_BUTTON_BACK, SDL_GAMEPAD_BUTTON_DPAD_LEFT, SDL_GAMEPAD_BUTTON_DPAD_UP, SDL_GAMEPAD_BUTTON_DPAD_RIGHT,
        SDL_GAMEPAD_BUTTON_DPAD_DOWN};
    *state = input::PlayerState();
    state->connected = true;
    for (int i = 0; i < input::BUTTON_COUNT; i++) {
        state->buttons |= BUTTONS_OF[i] != SDL_GAMEPAD_BUTTON_INVALID && SDL_GetGamepadButton(pad, BUTTONS_OF[i]) ? 1u << i : 0;
    }
    static const SDL_GamepadAxis TRIGGERS[2] = {SDL_GAMEPAD_AXIS_LEFT_TRIGGER, SDL_GAMEPAD_AXIS_RIGHT_TRIGGER};
    for (int i = 0; i < 2; i++) {
        (*triggers)[i] = std::max<int>(SDL_GetGamepadAxis(pad, TRIGGERS[i]), 0);
        state->buttons |= (*triggers)[i] > TRIGGER_POINT ? 1u << (8 + i) : 0;
    }
    static const SDL_GamepadAxis STICKS[4] = {SDL_GAMEPAD_AXIS_LEFTX, SDL_GAMEPAD_AXIS_LEFTY, SDL_GAMEPAD_AXIS_RIGHTX, SDL_GAMEPAD_AXIS_RIGHTY};
    int32_t* const to[4] = {&state->leftX, &state->leftY, &state->rightX, &state->rightY};
    for (int i = 0; i < 4; i++) {
        const int value = SDL_GetGamepadAxis(pad, STICKS[i]);
        const int raw = std::clamp(i % 2 != 0 ? -value : value, -input::STICK_MAX, input::STICK_MAX);
        const int size = std::max(std::abs(raw) - STICK_PLAY, 0) * input::STICK_MAX / (input::STICK_MAX - STICK_PLAY);
        (*sticks)[i] = raw;
        *to[i] = raw < 0 ? -size : size;
    }
    return true;
}

void ShakeExtra(int index, float low, float high) {
    const std::lock_guard<std::mutex> lock(s_ExtraMutex);
    Extra& extra = s_Extra[index];
    if (extra.pad == nullptr || SDL_WasInit(SDL_INIT_GAMEPAD) == 0 ||
        input::StallsWhenShaken(SDL_GetGamepadVendor(extra.pad), SDL_GetGamepadProduct(extra.pad))) {
        return;
    }
    const uint16_t nextLow = static_cast<uint16_t>(std::clamp(low, 0.0f, 1.0f) * 65535.0f);
    const uint16_t nextHigh = static_cast<uint16_t>(std::clamp(high, 0.0f, 1.0f) * 65535.0f);
    const bool isShaking = nextLow != 0 || nextHigh != 0;
    const Uint64 now = SDL_GetTicks();
    if (nextLow != extra.low || nextHigh != extra.high || (isShaking && now >= extra.until)) {
        SDL_RumbleGamepad(extra.pad, nextLow, nextHigh, isShaking ? 250 : 0);
        extra.low = nextLow;
        extra.high = nextHigh;
        extra.until = now + 150;
    }
}
#endif

const Device* GetDevice(int index) {
    const std::vector<Device>& devices = GetDevices();
    return index >= 0 && static_cast<size_t>(index) < devices.size() ? &devices[index] : nullptr;
}

/** The host's place of the controller that a player besides the first has, or -1. */
int GetSlotOf(u32 port) {
    return port > 0 && port < static_cast<u32>(coop::PLAYER_COUNT) ? coop::GetPlayerController(static_cast<int>(port)) : -1;
}

/** The index of the controller that a player has, or -1. */
int FindIndex(u32 port) {
    if (port == 0 && s_TestPad != 0) {
        const std::vector<Device>& all = GetDevices();
        const auto test = std::find_if(all.begin(), all.end(), [](const Device& device) { return device.id == s_TestPad; });
        if (test != all.end()) {
            return static_cast<int>(test - all.begin());
        }
    }
    const int main = port == 0 ? input::GetMainPad() : GetSlotOf(port);
    if (main < 0) {
        return -1;
    }
    const std::vector<Device>& devices = GetDevices();
    const input::Controls controls = input::GetControls();
    for (size_t i = 0; i < devices.size(); i++) {
        const bool isIt = main < input::PAD_COUNT ? devices[i].slot == main
                          : controls.controller == input::Controller_PlayStation
                              ? devices[i].isPlayStation
                              : GetProduct(devices[i].pad) == controls.ownDevice;
        if (isIt) {
            return static_cast<int>(i);
        }
    }
    return -1;
}

// ---------------------------------------------------------------------------------------------------------------------
// What the buttons do
// ---------------------------------------------------------------------------------------------------------------------

/** The GameCube's buttons as this game's (their place in input::Button), as features/paper_cut/text_buttons.cpp has them. */
const struct {
    PADButton button;
    int control;
    const char* option;  // of the folder bindings_pad
    u32 hid;             // hid::PAD_*
} BUTTONS[PAD_BUTTON_COUNT] = {
    {PAD_BUTTON_A, 0, "a", hid::PAD_A}, {PAD_BUTTON_B, 1, "b", hid::PAD_B},
    {PAD_BUTTON_X, 2, "x", hid::PAD_X}, {PAD_BUTTON_Y, 3, "y", hid::PAD_Y},
    {PAD_BUTTON_START, 10, "plus", hid::PAD_PLUS | hid::PAD_START}, {PAD_TRIGGER_Z, 8, "zl", hid::PAD_ZL},
    {PAD_TRIGGER_L, 6, "l", hid::PAD_L}, {PAD_TRIGGER_R, 7, "r", hid::PAD_R | hid::PAD_ZR},
    {PAD_BUTTON_UP, 13, "dpad_up", hid::PAD_UP}, {PAD_BUTTON_DOWN, 15, "dpad_down", hid::PAD_DOWN},
    {PAD_BUTTON_LEFT, 12, "dpad_left", hid::PAD_LEFT}, {PAD_BUTTON_RIGHT, 14, "dpad_right", hid::PAD_RIGHT},
};
const char* const OTHER_OPTIONS[] = {"zr", "minus", "stick_press", "right_stick_press"};

/** A controller's buttons by their place in input::Button, as SDL and the options call them. */
const struct {
    u32 button;  // SDL_GamepadButton; the triggers are axes
    const char* choice;
} PLACES[input::BUTTON_COUNT] = {
    {SDL_GAMEPAD_BUTTON_SOUTH, "a"}, {SDL_GAMEPAD_BUTTON_EAST, "b"}, {SDL_GAMEPAD_BUTTON_WEST, "x"}, {SDL_GAMEPAD_BUTTON_NORTH, "y"},
    {SDL_GAMEPAD_BUTTON_LEFT_STICK, "ls"}, {SDL_GAMEPAD_BUTTON_RIGHT_STICK, "rs"}, {SDL_GAMEPAD_BUTTON_LEFT_SHOULDER, "lb"},
    {SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER, "rb"}, {PAD_NATIVE_BUTTON_INVALID, "lt"}, {PAD_NATIVE_BUTTON_INVALID, "rt"},
    {SDL_GAMEPAD_BUTTON_START, "start"}, {SDL_GAMEPAD_BUTTON_BACK, "back"}, {SDL_GAMEPAD_BUTTON_DPAD_LEFT, "left"},
    {SDL_GAMEPAD_BUTTON_DPAD_UP, "up"}, {SDL_GAMEPAD_BUTTON_DPAD_RIGHT, "right"}, {SDL_GAMEPAD_BUTTON_DPAD_DOWN, "down"},
};
const int PLACE_LEFT_TRIGGER = 8, PLACE_RIGHT_TRIGGER = 9;

const char* GetOptionOf(PADButton button) {
    for (const auto& known : BUTTONS) {
        if (known.button == button) {
            return known.option;
        }
    }
    return nullptr;
}

int GetControlOf(PADButton button) {
    for (const auto& known : BUTTONS) {
        if (known.button == button) {
            return known.control;
        }
    }
    return -1;
}

bool IsTrigger(int place) { return place == PLACE_LEFT_TRIGGER || place == PLACE_RIGHT_TRIGGER; }

/** The controller's button of one of the game's for a player, by its place; -1: none. */
int GetPlace(u32 port, int control) { return port == 0 ? bindings::GetPadButton(control) : coop::GetPlayerButton(static_cast<int>(port), control); }

/** Sets the controller's button of one of the game's, by its choice in bindings_pad. */
void SetPadButton(const char* name, const std::string& choice) {
    const std::string key = std::string("bindings_pad.") + name;
    const features::Option* option = features::FindOption(key);
    for (size_t i = 0; option != nullptr && i < option->choices.size(); i++) {
        if (option->choices[i] == choice && features::GetSetting(key.c_str()) != static_cast<int>(i)) {
            features::SetSetting(key, static_cast<int>(i));
        }
    }
}

/** The first key of one of the game's controls, for SDL. */
s32 GetBoundKey(const input::Controls& controls, int control) {
    const int scancode = paper_cut::GetScancode(controls.keys[control][0]);
    return scancode != SDL_SCANCODE_UNKNOWN ? scancode : PAD_KEY_INVALID;
}

/** 1: the right stick walks and the left one is the game's right one. */
int* GetSwapSetting() {
    static int* const s_Swap = portSettingsDeclare("sticks_swapped", 0, 0, 1);
    return s_Swap;
}
void SetSwap(bool isOn) {
    if ((*GetSwapSetting() != 0) != isOn) {
        *GetSwapSetting() = isOn ? 1 : 0;
        portSettingsSave();
    }
}

/**
 * Everything on one half of the controller (settings/features/one_handed.cpp). ZR, which the game needs held with the
 * stick, is the trigger of that side, L its bumper and ZL the stick pressed in. R only shows the status bar, minus does what
 * plus does and the D-pad's shortcuts are in the menu: they are left without a button.
 */
int SetOneHanded(unsigned port, int isRight) {
    static const struct {
        const char* option;
        const char* left;
        const char* right;
    } LAYOUT[] = {
        {"a", "down", "a"},        {"b", "right", "b"},      {"x", "left", "x"},           {"y", "up", "y"},
        {"zr", "lt", "rt"},        {"l", "lb", "rb"},        {"zl", "ls", "rs"},           {"plus", "back", "start"},
        {"minus", "none", "none"}, {"r", "none", "none"},    {"dpad_up", "none", "none"},  {"dpad_down", "none", "none"},
        {"dpad_left", "none", "none"}, {"dpad_right", "none", "none"}, {"stick_press", "none", "none"}, {"right_stick_press", "none", "none"},
    };
    if (port != 0) {
        coop::SetPlayerHalf(static_cast<int>(port), isRight != 0 ? coop::HALF_RIGHT : coop::HALF_LEFT);
        return port < PORTS ? 1 : 0;
    }
    for (const auto& button : LAYOUT) {
        SetPadButton(button.option, isRight != 0 ? button.right : button.left);
    }
    SetSwap(isRight != 0);
    return 1;
}
const bool s_HasOneHanded = [] {
    gPortOneHanded = SetOneHanded;
    return true;
}();

int s_Light = -1;  // the first player's, 0xRRGGBB

// How far a stick or trigger goes before it counts, and what moves each way of the game's sticks: the first player's
// (input::Controls). The page changes the first in place and says when it is done (PADSerializeMappings).
struct Points {
    int* const isOn = portSettingsDeclare("pad_dead_zones", 1, 0, 1);
    int* const stick = portSettingsDeclare("pad_dead_zone_left", 24, 0, 50);  // in hundredths
    int* const rightStick = portSettingsDeclare("pad_dead_zone_right", 24, 0, 50);
    int* const isTriggerOn = portSettingsDeclare("pad_trigger_point", 0, 0, 1);
    int* const left = portSettingsDeclare("pad_trigger_point_left", 30, 5, 100);
    int* const right = portSettingsDeclare("pad_trigger_point_right", 30, 5, 100);
    int* ways[8];

    Points() {
        static const char* const NAMES[8] = {"pad_way_left_right", "pad_way_left_left", "pad_way_left_up", "pad_way_left_down",
                                             "pad_way_right_right", "pad_way_right_left", "pad_way_right_up", "pad_way_right_down"};
        for (int i = 0; i < 8; i++) {
            ways[i] = portSettingsDeclare(NAMES[i], input::Way_AsItIs, input::Way_AsItIs, input::Way_None);
        }
    }
} s_Points;
PADDeadZones s_Zones = {};

int ToHundredths(u16 value) { return (value * 100 + input::STICK_MAX / 2) / input::STICK_MAX; }
u16 FromHundredths(int value) { return static_cast<u16>(value * input::STICK_MAX / 100); }

/** The way of a stick that SDL's axis and its sign are; up is negative there. */
int GetWay(int axis, int sign) {
    const bool isY = axis % 2 != 0, isNegative = sign == AXIS_SIGN_NEGATIVE;
    return axis * 2 + (isNegative != isY ? 1 : 0);
}

int GetWayNow(int way) { return *s_Points.ways[way] != input::Way_AsItIs ? *s_Points.ways[way] : paper_cut::IsStickSwapped() ? way ^ 4 : way; }

void SetWay(int way, int from) {
    int now[8];
    for (int i = 0; i < 8; i++) {
        now[i] = i == way ? from : GetWayNow(i);
    }
    bool isPlain = true, isSwapped = true;
    for (int i = 0; i < 8; i++) {
        isPlain = isPlain && now[i] == i;
        isSwapped = isSwapped && now[i] == (i ^ 4);
    }
    if (isPlain || isSwapped) {
        SetSwap(isSwapped);
    }
    for (int i = 0; i < 8; i++) {
        *s_Points.ways[i] = isPlain || isSwapped || now[i] == (paper_cut::IsStickSwapped() ? i ^ 4 : i) ? static_cast<int>(input::Way_AsItIs) : now[i];
    }
    portSettingsSave();
}

// ---------------------------------------------------------------------------------------------------------------------
// The state now, and buttons that code holds
// ---------------------------------------------------------------------------------------------------------------------

s8 ToStick(f32 value) { return static_cast<s8>(std::clamp(value, -1.0f, 1.0f) * 127.0f); }

void Fill(PADStatus* status, u32 hold, const f32 (&sticks)[4]) {
    for (const auto& button : BUTTONS) {
        status->button |= (hold & button.hid) != 0 ? button.button : 0;
    }
    status->stickX = ToStick(sticks[0]);
    status->stickY = ToStick(sticks[1]);
    status->substickX = ToStick(sticks[2]);
    status->substickY = ToStick(sticks[3]);
    status->triggerLeft = (status->button & PAD_TRIGGER_L) != 0 ? 180 : 0;  // as Paper Cut gives a button pressed for them
    status->triggerRight = (status->button & PAD_TRIGGER_R) != 0 ? 180 : 0;
}

PADStatus s_Virtual = {};
bool s_HasVirtual = false;

keys::Filter s_VirtualKeys([] { return s_HasVirtual; }, [](input::PlayerState& pad) {
    for (const auto& button : BUTTONS) {
        pad.buttons |= (s_Virtual.button & button.button) != 0 ? 1u << button.control : 0;
    }
    const auto add = [](int32_t* value, s8 more) {
        *value = more != 0 ? more * input::STICK_MAX / 127 : *value;
    };
    add(&pad.leftX, s_Virtual.stickX);
    add(&pad.leftY, s_Virtual.stickY);
    add(&pad.rightX, s_Virtual.substickX);
    add(&pad.rightY, s_Virtual.substickY);
});

/** An event, as Paper Cut's window gives it to its code. */
void Send(const SDL_Event& event) {
    const int taken = &portOneSwitchEvent != nullptr ? portOneSwitchEvent(&event) : 0;
    if (taken == 2) {
        return;
    }
    if (portMapEditorState() != 0) {
        paper_cut::WithImGui([&event] { portSettingsEvent(&event); });  // (it asks there whether its panel has the mouse or the keys)
    } else {
        portSettingsEvent(&event);
    }
    if (taken == 0 && &portMenuMouseEvent != nullptr) {
        portMenuMouseEvent(&event);
    }
}

/** On Windows: SDL begins without being asked when player 1 has no controller of Windows' numbers, or friends play along. */
void LookForExtras() {
#if defined(_WIN32)
    static int s_Wait = 60;
    if (!s_IsAsked && --s_Wait <= 0) {
        s_Wait = 60;
        s_IsAsked = input::GetMainPad() < 0 || input::AreOthersWanted() || portMapEditorState() != 0;
    }
#endif
}

/** The controllers' events of the frame, for the pages and features that read them (a touchpad's finger, Start to join). */
void SendEvents() {
    LookForExtras();
    if (!s_IsAsked) {
        return;
    }
    GetDevices();
#if defined(_WIN32)
    // Nobody else asks SDL for anything here.
    SDL_UpdateGamepads();
    SDL_FlushEvents(SDL_EVENT_FIRST, SDL_EVENT_LAST);
#endif
    std::vector<SDL_Event> events;
    {
        const std::lock_guard<std::mutex> lock(s_EventsMutex);
        events.swap(s_Events);
    }
    // The settings page reads the game's buttons itself (page_host.cpp), and would get each press twice.
    const bool isPageUp = portSettingsIsOpen() != 0 || portSettingsBoxUp() != 0;
    for (const SDL_Event& event : events) {
        const bool isFinger = event.type >= SDL_EVENT_GAMEPAD_TOUCHPAD_DOWN && event.type <= SDL_EVENT_GAMEPAD_TOUCHPAD_UP;
        if (isFinger || !isPageUp) {
            Send(event);
        }
    }
}
features::EachFrame s_Frame(SendEvents);

}  // namespace

namespace pce {
namespace paper_cut {

int GetScancode(int key) {
    static const struct {
        int key, scancode;
    } KEYS[] = {
        {0x26, SDL_SCANCODE_UP}, {0x28, SDL_SCANCODE_DOWN}, {0x25, SDL_SCANCODE_LEFT}, {0x27, SDL_SCANCODE_RIGHT},
        {0x0d, SDL_SCANCODE_RETURN}, {0x20, SDL_SCANCODE_SPACE}, {0x08, SDL_SCANCODE_BACKSPACE}, {0x09, SDL_SCANCODE_TAB},
        {0x1b, SDL_SCANCODE_ESCAPE}, {0xa0, SDL_SCANCODE_LSHIFT}, {0xa1, SDL_SCANCODE_RSHIFT}, {0xa2, SDL_SCANCODE_LCTRL},
        {0xa3, SDL_SCANCODE_RCTRL}, {0xbc, SDL_SCANCODE_COMMA}, {0xbe, SDL_SCANCODE_PERIOD}, {0xbd, SDL_SCANCODE_MINUS},
        {0x2d, SDL_SCANCODE_INSERT}, {0x2e, SDL_SCANCODE_DELETE}, {0x24, SDL_SCANCODE_HOME}, {0x23, SDL_SCANCODE_END},
        {0x21, SDL_SCANCODE_PAGEUP}, {0x22, SDL_SCANCODE_PAGEDOWN}, {'0', SDL_SCANCODE_0}, {0x60, SDL_SCANCODE_KP_0},
    };
    if (key >= 'A' && key <= 'Z') {
        return SDL_SCANCODE_A + key - 'A';
    }
    if (key >= '1' && key <= '9') {
        return SDL_SCANCODE_1 + key - '1';
    }
    if (key >= 0x61 && key <= 0x69) {
        return SDL_SCANCODE_KP_1 + key - 0x61;
    }
    if (key >= 0x70 && key <= 0x7b) {
        return SDL_SCANCODE_F1 + key - 0x70;
    }
    for (const auto& known : KEYS) {
        if (known.key == key) {
            return known.scancode;
        }
    }
    return SDL_SCANCODE_UNKNOWN;
}

void PressTestPad(uint32_t buttons) {
    static uint32_t s_Held = 0;
    for (int i = 0; i < input::BUTTON_COUNT; i++) {
        if (((buttons ^ s_Held) >> i & 1) == 0 || IsTrigger(i)) {
            continue;
        }
        SDL_Event event = {};
        event.gbutton.down = (buttons >> i & 1) != 0;
        event.type = event.gbutton.down ? SDL_EVENT_GAMEPAD_BUTTON_DOWN : SDL_EVENT_GAMEPAD_BUTTON_UP;
        event.gbutton.timestamp = SDL_GetTicksNS();
        event.gbutton.button = static_cast<Uint8>(PLACES[i].button);
        const std::lock_guard<std::mutex> lock(s_EventsMutex);
        s_Events.push_back(event);
    }
    s_Held = buttons;
    s_IsAsked = true;
}

bool AttachTestPad() {
    if (s_TestPad == 0 && Start()) {
        SDL_VirtualJoystickDesc about;
        SDL_INIT_INTERFACE(&about);
        about.type = SDL_JOYSTICK_TYPE_GAMEPAD;
        about.naxes = SDL_GAMEPAD_AXIS_COUNT;
        about.nbuttons = SDL_GAMEPAD_BUTTON_COUNT;
        about.axis_mask = (1u << SDL_GAMEPAD_AXIS_COUNT) - 1;
        about.button_mask = (1u << SDL_GAMEPAD_BUTTON_COUNT) - 1;
        about.name = "Test controller";
        s_TestPad = SDL_AttachVirtualJoystick(&about);
    }
    return s_TestPad != 0;
}

bool HoldExtraPad(uint16_t vendor, uint16_t product, uint32_t buttons, int leftX, int leftY) {
    static SDL_Joystick* s_Pad = nullptr;
    if (s_Pad == nullptr && Start()) {
        SDL_VirtualJoystickDesc about;
        SDL_INIT_INTERFACE(&about);
        about.type = SDL_JOYSTICK_TYPE_GAMEPAD;
        about.vendor_id = vendor;
        about.product_id = product;
        about.naxes = SDL_GAMEPAD_AXIS_COUNT;
        about.nbuttons = SDL_GAMEPAD_BUTTON_COUNT;
        about.axis_mask = (1u << SDL_GAMEPAD_AXIS_COUNT) - 1;
        about.button_mask = (1u << SDL_GAMEPAD_BUTTON_COUNT) - 1;
        about.name = "Test controller without a number";
        s_Pad = SDL_OpenJoystick(SDL_AttachVirtualJoystick(&about));
    }
    if (s_Pad == nullptr) {
        return false;
    }
    for (int i = 0; i < SDL_GAMEPAD_BUTTON_COUNT; i++) {
        SDL_SetJoystickVirtualButton(s_Pad, i, (buttons >> i & 1) != 0);
    }
    SDL_SetJoystickVirtualAxis(s_Pad, SDL_GAMEPAD_AXIS_LEFTX, static_cast<Sint16>(leftX));
    SDL_SetJoystickVirtualAxis(s_Pad, SDL_GAMEPAD_AXIS_LEFTY, static_cast<Sint16>(leftY));
    SDL_SetJoystickVirtualAxis(s_Pad, SDL_GAMEPAD_AXIS_LEFT_TRIGGER, SDL_JOYSTICK_AXIS_MIN);
    SDL_SetJoystickVirtualAxis(s_Pad, SDL_GAMEPAD_AXIS_RIGHT_TRIGGER, SDL_JOYSTICK_AXIS_MIN);
    return true;
}

SDL_JoystickID GetPadNumber(int port) {
    if (port == 0 && input::GetMainPadState().connected) {
        return input::PAD_COUNT + 1;  // (player 1's own, of whatever kind: bindings.cpp)
    }
    const int slot = port == 0 ? input::GetMainPad() : GetSlotOf(static_cast<u32>(port));
    return slot >= 0 && slot < input::PAD_COUNT ? static_cast<SDL_JoystickID>(slot + 1) : 0;
}

bool IsStickSwapped() { return *GetSwapSetting() != 0 || input::GetControls().swapSticks; }

void ApplyPads(input::Controls* controls) {
    static const int* const s_ShakesSwitch2 = portSettingsDeclare("rumble_switch2", 0, 0, 1);  // (a line of settings.txt, without a row)
    input::SetStallingShaken(*s_ShakesSwitch2 != 0);
    controls->swapSticks = controls->swapSticks || *GetSwapSetting() != 0;
    controls->light = s_Light >= 0 ? s_Light : controls->light;
    const int sticks[2] = {*s_Points.stick, *s_Points.rightStick}, triggers[2] = {*s_Points.left, *s_Points.right};
    for (int i = 0; i < 2; i++) {
        // (24 is what suits most; each kind of controller has its own then)
        controls->stickPlay[i] = *s_Points.isOn == 0 ? 0 : sticks[i] == 24 ? -1 : FromHundredths(sticks[i]);
        controls->triggerPoint[i] = *s_Points.isTriggerOn == 0 ? -1 : FromHundredths(triggers[i]);
    }
    for (int i = 0; i < 8; i++) {
        controls->ways[i] = static_cast<int16_t>(*s_Points.ways[i]);
    }
    controls->shakesDevice = portSettings()->phoneRumble != 0;
}

void RestorePadButtons() {
    const auto restore = [](const char* name) {
        const std::string key = std::string("bindings_pad.") + name;
        const features::Option* option = features::FindOption(key);
        if (option != nullptr && features::GetSetting(key.c_str()) != option->standard) {
            features::SetSetting(key, option->standard);
        }
    };
    for (const auto& button : BUTTONS) {
        restore(button.option);
    }
    for (const char* name : OTHER_OPTIONS) {
        restore(name);
    }
    SetSwap(false);
    for (int* way : s_Points.ways) {
        *way = input::Way_AsItIs;
    }
    portSettingsSave();
}

// The window belongs to the host, so SDL has no events of the mouse in the game. They are made here, with the places of the
// hud's layer (1920 by 1080), where Paper Cut's code draws. The host tells of a click and not how long the button is held:
// it is let go in the next frame.
void SendMouse(const input::Mouse& mouse) {
    static const Uint8 BUTTONS_OF[] = {SDL_BUTTON_LEFT, SDL_BUTTON_RIGHT, SDL_BUTTON_MIDDLE};
    static uint32_t s_Held = 0;  // a bit for each of them
    const float x = (mouse.x + 1.0f) * 0.5f * hud::WIDTH, y = (1.0f - mouse.y) * 0.5f * hud::HEIGHT;
    const auto send = [&](int button, bool isDown) {
        SDL_Event event = {};
        event.type = isDown ? SDL_EVENT_MOUSE_BUTTON_DOWN : SDL_EVENT_MOUSE_BUTTON_UP;
        event.button.timestamp = SDL_GetTicksNS();
        event.button.button = BUTTONS_OF[button];
        event.button.down = isDown;
        event.button.clicks = 1;
        event.button.x = x;
        event.button.y = y;
        Send(event);
    };
    for (int i = 0; i < input::MOUSE_BUTTON_COUNT; i++) {
        if ((s_Held & 1u << i) != 0) {
            send(i, false);
        }
    }
    s_Held = 0;
    if (mouse.hasMoved && mouse.isOverPicture) {
        SDL_Event event = {};
        event.type = SDL_EVENT_MOUSE_MOTION;
        event.motion.timestamp = SDL_GetTicksNS();
        event.motion.x = x;
        event.motion.y = y;
        Send(event);
    }
    for (int i = 0; i < input::MOUSE_BUTTON_COUNT; i++) {
        if (mouse.clicks[i] > 0 && mouse.isOverPicture) {
            if (i == input::Mouse_Left && linked::IsOnKersti(x, y) && portSsKerstiAsk(PORT_KERSTI_BY_MOUSE)) {
                continue;  // (a click on her is hers)
            }
            send(i, true);
            s_Held |= 1u << i;
        }
    }
    if (mouse.wheel != 0) {
        SDL_Event event = {};
        event.type = SDL_EVENT_MOUSE_WHEEL;
        event.wheel.timestamp = SDL_GetTicksNS();
        event.wheel.y = static_cast<float>(mouse.wheel);
        event.wheel.integer_y = mouse.wheel;
        event.wheel.mouse_x = x;
        event.wheel.mouse_y = y;
        Send(event);
    }
}

}  // namespace paper_cut
}  // namespace pce

extern "C" {

// --- The list ---

u32 PADCount() { return static_cast<u32>(GetDevices().size()); }

const char* PADGetNameForControllerIndex(u32 idx) {
    const Device* device = GetDevice(static_cast<int>(idx));
    return device != nullptr ? SDL_GetGamepadName(device->pad) : nullptr;
}

SDL_Gamepad* PADGetSDLGamepadForIndex(u32 index) {
    const Device* device = GetDevice(static_cast<int>(index));
    return device != nullptr ? device->pad : nullptr;
}

BOOL PADIsGCAdapter(u32 port) {
    const Device* device = GetDevice(FindIndex(port));
    return device != nullptr && GetProduct(device->pad) == (NINTENDO << 16 | ADAPTER) ? TRUE : FALSE;
}

// --- Whose it is ---

s32 PADGetIndexForPort(u32 port) { return FindIndex(port); }

void PADSetPortForIndex(u32 index, u32 port) {
    const Device* device = GetDevice(static_cast<int>(index));
    if (device == nullptr || port >= PORTS) {
        return;
    }
    if (port != 0) {
        // (a controller that is player 1's stops being theirs: the host then gives them the next free one)
        if (device->slot >= 0) {
            coop::SetPlayerController(static_cast<int>(port), device->slot);
        }
        return;  // Missing: a controller without a number of the host can only be player 1's
    }
    for (int player = 1; player < coop::PLAYER_COUNT; player++) {
        if (device->slot >= 0 && GetSlotOf(static_cast<u32>(player)) == device->slot) {
            coop::Leave(player);
        }
    }
    // (the host itself reads a DualSense best, with its speaker and its trigger)
    const bool isDualSense = SDL_GetGamepadVendor(device->pad) == SONY && SDL_GetGamepadType(device->pad) == SDL_GAMEPAD_TYPE_PS5;
#if !defined(_WIN32)
    const int choice = device->slot + 1;
    (void)isDualSense;
#else
    const int choice = device->isPlayStation || isDualSense ? static_cast<int>(input::Controller_PlayStation)
                       : device->slot >= 0                  ? device->slot + 1
                                                            : static_cast<int>(input::Controller_Own);
#endif
    if (features::GetSetting("controllers.controller") != choice) {
        features::SetSetting("controllers.controller", choice);
    }
}

void PADClearPort(u32 port) {
    // Missing: player 1 without a controller while one is there; the host gives them the next that is free.
    if (port > 0 && port < PORTS && GetSlotOf(port) >= 0) {
        coop::Leave(static_cast<int>(port));
    }
}

// --- What does what ---

PADButtonMapping* PADGetButtonMappings(u32 port, u32* buttonCount) {
    static PADButtonMapping s_Buttons[PAD_BUTTON_COUNT];
    if (FindIndex(port) < 0) {
        *buttonCount = 0;
        return nullptr;
    }
    for (int i = 0; i < PAD_BUTTON_COUNT; i++) {
        const int place = GetPlace(port, BUTTONS[i].control);
        s_Buttons[i] = {place >= 0 && place < input::BUTTON_COUNT ? PLACES[place].button : PAD_NATIVE_BUTTON_INVALID, BUTTONS[i].button};
    }
    *buttonCount = PAD_BUTTON_COUNT;
    return s_Buttons;
}

void PADSetButtonMapping(u32 port, PADButtonMapping mapping) {
    const char* option = GetOptionOf(mapping.padButton);
    if (option == nullptr || FindIndex(port) < 0) {
        return;
    }
    if (port != 0) {
        const auto place = std::find_if(std::begin(PLACES), std::end(PLACES), [&](const auto& each) { return each.button == mapping.nativeButton; });
        if (mapping.nativeButton != PAD_NATIVE_BUTTON_INVALID && place != std::end(PLACES)) {
            coop::SetPlayerButton(static_cast<int>(port), GetControlOf(mapping.padButton), static_cast<int>(place - std::begin(PLACES)));
        }
        return;
    }
    if (mapping.nativeButton == PAD_NATIVE_BUTTON_INVALID) {
        // A trigger is told as an axis (below) and here as no button: what was read may be written back.
        if (!IsTrigger(bindings::GetPadButton(GetControlOf(mapping.padButton)))) {
            SetPadButton(option, "none");
        }
        return;
    }
    for (const auto& place : PLACES) {
        if (place.button == mapping.nativeButton) {
            SetPadButton(option, place.choice);
        }
    }
}

PADAxisMapping* PADGetAxisMappings(u32 port, u32* axisCount) {
    static PADAxisMapping s_Axes[PAD_AXIS_COUNT];
    if (FindIndex(port) < 0) {
        *axisCount = 0;
        return nullptr;
    }
    // Up is positive for the game and negative for SDL.
    const bool isSwapped = port == 0 ? paper_cut::IsStickSwapped() : coop::IsPlayerSwapped(static_cast<int>(port));
    for (int i = 0; i < 8; i++) {
        const bool isRight = (i >= 4) != isSwapped, isY = i % 4 >= 2, isNegative = i % 2 != 0;
        s_Axes[i].nativeAxis.nativeAxis = (isRight ? SDL_GAMEPAD_AXIS_RIGHTX : SDL_GAMEPAD_AXIS_LEFTX) + (isY ? 1 : 0);
        s_Axes[i].nativeAxis.sign = isNegative != isY ? AXIS_SIGN_NEGATIVE : AXIS_SIGN_POSITIVE;
        s_Axes[i].nativeButton = SDL_GAMEPAD_BUTTON_INVALID;
        s_Axes[i].padAxis = static_cast<PADAxis>(i);
        if (const int way = port == 0 ? GetWayNow(i) : -1; way >= 8) {
            const int place = way - input::Way_Button;
            s_Axes[i].nativeAxis.nativeAxis = place == PLACE_LEFT_TRIGGER    ? SDL_GAMEPAD_AXIS_LEFT_TRIGGER
                                              : place == PLACE_RIGHT_TRIGGER ? SDL_GAMEPAD_AXIS_RIGHT_TRIGGER
                                                                             : SDL_GAMEPAD_AXIS_INVALID;
            s_Axes[i].nativeAxis.sign = AXIS_SIGN_POSITIVE;
            s_Axes[i].nativeButton = place >= 0 && place < input::BUTTON_COUNT ? static_cast<s32>(PLACES[place].button) : SDL_GAMEPAD_BUTTON_INVALID;
        } else if (way >= 0) {
            s_Axes[i].nativeAxis.nativeAxis = way / 2;
            s_Axes[i].nativeAxis.sign = (way % 2 != 0) != (way / 2 % 2 != 0) ? AXIS_SIGN_NEGATIVE : AXIS_SIGN_POSITIVE;
        }
    }
    for (int i = PAD_AXIS_TRIGGER_L; i <= PAD_AXIS_TRIGGER_R; i++) {
        const int place = GetPlace(port, GetControlOf(i == PAD_AXIS_TRIGGER_L ? PAD_TRIGGER_L : PAD_TRIGGER_R));
        s_Axes[i].nativeAxis.nativeAxis = place == PLACE_LEFT_TRIGGER    ? SDL_GAMEPAD_AXIS_LEFT_TRIGGER
                                          : place == PLACE_RIGHT_TRIGGER ? SDL_GAMEPAD_AXIS_RIGHT_TRIGGER
                                                                         : SDL_GAMEPAD_AXIS_INVALID;
        s_Axes[i].nativeAxis.sign = AXIS_SIGN_POSITIVE;
        s_Axes[i].nativeButton = SDL_GAMEPAD_BUTTON_INVALID;
        s_Axes[i].padAxis = static_cast<PADAxis>(i);
    }
    *axisCount = PAD_AXIS_COUNT;
    return s_Axes;
}

void PADSetAxisMapping(u32 port, PADAxisMapping mapping) {
    if (FindIndex(port) < 0) {
        return;
    }
    const int axis = mapping.nativeAxis.nativeAxis;
    if (port != 0) {
        const int player = static_cast<int>(port);
        if (mapping.padAxis == PAD_AXIS_TRIGGER_L || mapping.padAxis == PAD_AXIS_TRIGGER_R) {
            if (axis == SDL_GAMEPAD_AXIS_LEFT_TRIGGER || axis == SDL_GAMEPAD_AXIS_RIGHT_TRIGGER) {
                coop::SetPlayerButton(player, GetControlOf(mapping.padAxis == PAD_AXIS_TRIGGER_L ? PAD_TRIGGER_L : PAD_TRIGGER_R),
                                      axis == SDL_GAMEPAD_AXIS_LEFT_TRIGGER ? PLACE_LEFT_TRIGGER : PLACE_RIGHT_TRIGGER);
            }
        } else if (mapping.padAxis == PAD_AXIS_LEFT_X_POS && (axis == SDL_GAMEPAD_AXIS_LEFTX || axis == SDL_GAMEPAD_AXIS_RIGHTX)) {
            coop::SetPlayerSwapped(player, axis == SDL_GAMEPAD_AXIS_RIGHTX);
        }
        return;
    }
    if (mapping.padAxis == PAD_AXIS_TRIGGER_L || mapping.padAxis == PAD_AXIS_TRIGGER_R) {
        const PADButton button = mapping.padAxis == PAD_AXIS_TRIGGER_L ? PAD_TRIGGER_L : PAD_TRIGGER_R;
        if (axis == SDL_GAMEPAD_AXIS_LEFT_TRIGGER || axis == SDL_GAMEPAD_AXIS_RIGHT_TRIGGER) {
            SetPadButton(GetOptionOf(button), axis == SDL_GAMEPAD_AXIS_LEFT_TRIGGER ? "lt" : "rt");
        } else if (IsTrigger(bindings::GetPadButton(GetControlOf(button)))) {
            SetPadButton(GetOptionOf(button), "none");  // (a button it is on stays)
        }
        return;
    }
    const int way = static_cast<int>(mapping.padAxis);
    if (axis >= SDL_GAMEPAD_AXIS_LEFTX && axis <= SDL_GAMEPAD_AXIS_RIGHTY) {
        SetWay(way, GetWay(axis, mapping.nativeAxis.sign));
        return;
    }
    int from = axis == SDL_GAMEPAD_AXIS_LEFT_TRIGGER    ? input::Way_Button + PLACE_LEFT_TRIGGER
               : axis == SDL_GAMEPAD_AXIS_RIGHT_TRIGGER ? input::Way_Button + PLACE_RIGHT_TRIGGER
                                                        : static_cast<int>(input::Way_None);
    for (int i = 0; i < input::BUTTON_COUNT; i++) {
        from = mapping.nativeButton != SDL_GAMEPAD_BUTTON_INVALID && !IsTrigger(i) && PLACES[i].button == static_cast<u32>(mapping.nativeButton) ? input::Way_Button + i : from;
    }
    SetWay(way, from);
}

// Each change is written down when it is made, but for the page's of the dead zones.
void PADSerializeMappings() {
    if (s_Zones.leftTriggerActivationZone == 0) {
        return;  // (nobody has looked at them)
    }
    *s_Points.isOn = s_Zones.useDeadzones ? 1 : 0;
    *s_Points.stick = ToHundredths(s_Zones.stickDeadZone);
    *s_Points.rightStick = ToHundredths(s_Zones.substickDeadZone);
    *s_Points.isTriggerOn = s_Zones.emulateTriggers ? 1 : 0;
    *s_Points.left = ToHundredths(s_Zones.leftTriggerActivationZone);
    *s_Points.right = ToHundredths(s_Zones.rightTriggerActivationZone);
    s_Zones = {};
    portSettingsSave();
}

PADKeyButtonBinding* PADGetKeyButtonBindings(u32 port, u32* buttonCount) {
    static PADKeyButtonBinding s_Keys[PAD_BUTTON_COUNT];
    if (port != static_cast<u32>(portInputHomePort())) {
        return nullptr;  // the keyboard is one player's
    }
    const input::Controls controls = input::GetControls();
    for (int i = 0; i < PAD_BUTTON_COUNT; i++) {
        s_Keys[i] = {GetBoundKey(controls, BUTTONS[i].control), BUTTONS[i].button};
    }
    *buttonCount = PAD_BUTTON_COUNT;
    return s_Keys;
}

PADKeyAxisBinding* PADGetKeyAxisBindings(u32 port, u32* axisCount) {
    static PADKeyAxisBinding s_Keys[PAD_AXIS_COUNT];
    static const int CONTROLS[] = {input::Control_StickRight, input::Control_StickLeft, input::Control_StickUp, input::Control_StickDown,
                                   input::Control_RightStickRight, input::Control_RightStickLeft, input::Control_RightStickUp,
                                   input::Control_RightStickDown};
    if (port != static_cast<u32>(portInputHomePort())) {
        return nullptr;
    }
    const input::Controls controls = input::GetControls();
    for (int i = 0; i < PAD_AXIS_COUNT; i++) {
        // (the triggers have no way of their own: L and R are buttons)
        const bool isStick = i < static_cast<int>(std::size(CONTROLS));
        s_Keys[i] = {isStick ? GetBoundKey(controls, CONTROLS[i]) : PAD_KEY_INVALID, static_cast<PADAxis>(i), 100};
    }
    *axisCount = PAD_AXIS_COUNT;
    return s_Keys;
}

// The other players' controllers have what suits their kind.
PADDeadZones* PADGetDeadZones(u32 port) {
    if (port != 0) {
        return nullptr;
    }
    if (s_Zones.leftTriggerActivationZone == 0) {  // (it stays as the page leaves it until PADSerializeMappings)
        s_Zones.useDeadzones = *s_Points.isOn != 0;
        s_Zones.stickDeadZone = FromHundredths(*s_Points.stick);
        s_Zones.substickDeadZone = FromHundredths(*s_Points.rightStick);
        s_Zones.emulateTriggers = *s_Points.isTriggerOn != 0;
        s_Zones.leftTriggerActivationZone = FromHundredths(*s_Points.left);
        s_Zones.rightTriggerActivationZone = FromHundredths(*s_Points.right);
    }
    return &s_Zones;
}

// --- The state ---

u32 PADRead(PADStatus* status) {
    u32 rumble = 0;
    for (u32 port = 0; port < PAD_CHANMAX; port++) {
        status[port] = PADStatus();
        if (port == 0 && hid::g_Manager != nullptr) {
            // The first player always plays: with the keyboard when there is no controller.
            const f32 sticks[4] = {hid::g_Manager->m_Sticks[0], hid::g_Manager->m_Sticks[1], hid::g_Manager->m_Sticks[2], hid::g_Manager->m_Sticks[3]};
            Fill(&status[port], hid::g_Manager->m_PadHold, sticks);
        } else if (port > 0 && coop::IsPlaying(static_cast<int>(port))) {
            const hid::BasePad& pad = coop::GetPlayerPad(static_cast<int>(port));
            Fill(&status[port], pad.m_Hold, pad.m_Sticks);
        } else {
            status[port].err = PAD_ERR_NO_CONTROLLER;
            continue;
        }
        const Device* device = GetDevice(FindIndex(port));
        if (device != nullptr && SDL_GetBooleanProperty(SDL_GetGamepadProperties(device->pad), SDL_PROP_GAMEPAD_CAP_RUMBLE_BOOLEAN, false)) {
            rumble |= PAD_CHAN0_BIT >> port;
        }
    }
    return rumble;
}

void PADSetVirtualStatus(u32 port, const PADStatus* status) {
    // Missing: buttons held for the other players, whose controllers nothing stands in for.
    if (port == 0 && status != nullptr) {
        s_Virtual = *status;
        s_HasVirtual = true;
    }
}

void PADClearVirtualStatus(u32 port) {
    if (port == 0) {
        s_HasVirtual = false;
    }
}

BOOL PADSetColor(u32 port, u8 red, u8 green, u8 blue) {
    const Device* device = GetDevice(FindIndex(port));
    if (device == nullptr) {
        return FALSE;
    }
    if (port == 0) {
        s_Light = red << 16 | green << 8 | blue;  // the host writes this one's (ApplyPads)
    }
    SDL_SetGamepadLED(device->pad, red, green, blue);
    return TRUE;
}

// The controller goes back to where each button was at first (port/bindings.h).
void portPadRestoreDefaults(unsigned port) {
    if (port == 0) {
        paper_cut::RestorePadButtons();
    } else {
        coop::SetPlayerHalf(static_cast<int>(port), coop::HALF_BOTH);
    }
}

// The keyboard's player: the first, or who has traded places with them.
int portInputHomePort(void) {
    for (int player = 1; player < coop::PLAYER_COUNT; player++) {
        if (coop::HasKeyboard(player)) {
            return player;
        }
    }
    return 0;
}

}  // extern "C"

// The cues that Paper Cut sends to a controller by itself (settings/features/haptics.cpp) ask first.
extern "C" int portRumbleStallsInput(unsigned int player) {
    const Device* const device = GetDevice(FindIndex(player));
    return device != nullptr && device->pad != nullptr && input::StallsWhenShaken(SDL_GetGamepadVendor(device->pad), SDL_GetGamepadProduct(device->pad)) ? 1 : 0;
}
