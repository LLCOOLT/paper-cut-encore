// The player's keyboard and controllers on Windows, given to the game through pce/input.h.
//
// Keyboard: arrows or WASD move, Z or Enter = A, X or Backspace = B, C = Y, V = X, Q/E = L/R, 1/3 = ZL/ZR,
// Tab = minus, Escape = plus, I J K L = right stick, T F G H = the direction buttons, R and Y = the sticks pressed in.
// The player can change all of it (pce/controls.h).
// Controllers: the first Xbox-style one. Its A and B sit where the console has B and A; the labels are followed.
//
// PCE_INPUT plays buttons for tests: "12.5:A 14:DOWN 15:A+B" presses each for a tenth of a second at that time.
// PCE_INPUT2 to PCE_INPUT4 do the same on controllers of their own, for the players 2 to 4.
#include "input.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <math.h>

#include <algorithm>
#include <chrono>
#include <string>
#include <thread>
#include <utility>
#include <vector>

#include "pce/controls.h"
#include "pce/input.h"
#include "pce/testing.h"
#include "pce/touch.h"
#include "pce/pads.h"

#if defined(__APPLE__)
#include <TargetConditionals.h>
#if TARGET_OS_IPHONE
extern "C" void pce_ios_haptic_knock(float strength);  // port/ios/ios_app.mm
#endif
#endif

#if defined(_WIN32)
int pce_GetKeyAtPlace(int key);  // hotkeys.cpp
#endif

namespace pce {
namespace host {
namespace {

using namespace pce::input;

const struct {
    const char* name;
    uint32_t button;
    int x, y;
} NAMES[] = {
    {"A", Button_A, 0, 0}, {"B", Button_B, 0, 0}, {"X", Button_X, 0, 0}, {"Y", Button_Y, 0, 0}, {"L", Button_L, 0, 0},
    {"R", Button_R, 0, 0}, {"ZL", Button_ZL, 0, 0}, {"ZR", Button_ZR, 0, 0}, {"PLUS", Button_Plus, 0, 0},
    {"MINUS", Button_Minus, 0, 0}, {"UP", 0, 0, 1}, {"DOWN", 0, 0, -1}, {"LEFT", 0, -1, 0}, {"RIGHT", 0, 1, 0},
};

/** A stretch of time in which a test holds buttons. */
struct Press {
    double start, end;
    uint32_t buttons;
    int x, y;
};

/** Reads "12.5:A 14-16:RIGHT 17:A+B". */
std::vector<Press> ReadPresses(const char* text) {
    std::vector<Press> presses;
    while (text != nullptr && *text != '\0') {
        char* end;
        Press press = {strtod(text, &end), 0.0, 0, 0, 0};
        if (end == text) {
            break;
        }
        press.end = *end == '-' ? strtod(end + 1, &end) : press.start + 0.1;
        while (*end == ':' || *end == '+') {
            const char* name = ++end;
            while (*end != '\0' && *end != '+' && *end != ' ') {
                end++;
            }
            const std::string word(name, static_cast<size_t>(end - name));
            for (const auto& known : NAMES) {
                if (word == known.name) {
                    press.buttons |= known.button;
                    press.x += known.x;
                    press.y += known.y;
                }
            }
        }
        presses.push_back(press);
        while (*end == ' ') {
            end++;
        }
        text = end;
    }
    return presses;
}

/** The stick by the range the player has measured: from its own centre, and a full push in every direction. */
void ApplyRange(const StickRange& range, int32_t rawX, int32_t rawY, int32_t* x, int32_t* y) {
    if (!range.isOn) {
        return;
    }
    const float wayX = static_cast<float>(rawX - range.centreX), wayY = static_cast<float>(rawY - range.centreY);
    const float way = sqrtf(wayX * wayX + wayY * wayY);
    if (way <= range.inner) {
        *x = *y = 0;
        return;
    }
    const int count = StickRange::DIRECTIONS;
    const float turn = atan2f(wayY, wayX) * count / 6.2831853f + count;
    const int before = static_cast<int>(turn);
    const float reach = range.reach[before % count] + (range.reach[(before + 1) % count] - range.reach[before % count]) * (turn - before);
    const float room = reach - range.inner;
    const float push = room < 1.0f || way >= reach ? 1.0f : (way - range.inner) / room;
    *x = static_cast<int32_t>(wayX / way * push * STICK_MAX);
    *y = static_cast<int32_t>(wayY / way * push * STICK_MAX);
}

/**
 * The buttons that count. When the player's choice of buttons changes, as it also does when a menu opens, a held one that
 * changes its job would do the new one without having been pressed: it waits until it is let go. The others stay held, such
 * as L, which keeps the partners' wheel open.
 */
class HeldButtons {
public:
    uint32_t Filter(const int8_t (&map)[BUTTON_COUNT], uint32_t held) {
        if (memcmp(m_Map, map, sizeof(m_Map)) != 0) {
            for (int i = 0; i < BUTTON_COUNT; i++) {
                if (m_Map[i] != map[i]) {
                    m_Waiting |= (m_Map[i] >= 0 ? 1u << m_Map[i] : 0) | (map[i] >= 0 ? 1u << map[i] : 0);
                }
            }
            memcpy(m_Map, map, sizeof(m_Map));
        }
        m_Waiting &= held;
        return held & ~m_Waiting;
    }

private:
    int8_t m_Map[BUTTON_COUNT] = {};
    uint32_t m_Waiting = 0;
};

/** The player's own play of the sticks and point of the triggers, in place of the ones that suit the controller's kind. */
void ApplyPoints(const Controls& controls, Pad* pad) {
    int32_t* const sticks[4] = {&pad->leftX, &pad->leftY, &pad->rightX, &pad->rightY};
    for (int i = 0; i < 4; i++) {
        if (const int32_t play = controls.stickPlay[i / 2]; play >= 0) {
            *sticks[i] = FromStick(pad->raw[i], play);
        }
    }
    static const uint32_t TRIGGERS[2] = {Button_ZL, Button_ZR};
    for (int i = 0; i < 2; i++) {
        if (controls.triggerPoint[i] >= 0 && pad->triggers[i] >= 0) {
            pad->buttons &= ~TRIGGERS[i];
            pad->buttons |= pad->triggers[i] >= controls.triggerPoint[i] && pad->triggers[i] > 0 ? TRIGGERS[i] : 0;
        }
    }
}

/** The ways of the game's sticks that the player has put on another way, or on a button. */
void ApplyWays(const Controls& controls, Pad* pad) {
    bool isAsItIs = true;
    for (const int16_t way : controls.ways) {
        isAsItIs = isAsItIs && way == Way_AsItIs;
    }
    if (isAsItIs) {
        return;
    }
    const int32_t own[4] = {pad->leftX, pad->leftY, pad->rightX, pad->rightY};
    const auto push = [&](int way) -> int32_t {
        if (way >= Way_Button && way < Way_Button + BUTTON_COUNT) {
            return (pad->buttons >> (way - Way_Button) & 1) != 0 ? STICK_MAX : 0;
        }
        return way < 0 || way >= 8 ? 0 : std::max(way % 2 == 0 ? own[way / 2] : -own[way / 2], 0);
    };
    int32_t* const sticks[4] = {&pad->leftX, &pad->leftY, &pad->rightX, &pad->rightY};
    for (int i = 0; i < 4; i++) {
        const auto from = [&](int way) { return controls.ways[way] == Way_AsItIs ? (controls.swapSticks ? way ^ 4 : way) : controls.ways[way]; };
        *sticks[i] = push(from(i * 2)) - push(from(i * 2 + 1));
    }
}

}  // namespace

int32_t FromStick(int value, int play) {
    const int size = value < 0 ? -value : value;
    if (size <= play) {
        return 0;
    }
    const int out = static_cast<int>(static_cast<int64_t>(size - play) * STICK_MAX / (32767 - play));
    const int limited = out > STICK_MAX ? STICK_MAX : out;
    return value < 0 ? -limited : limited;
}

}  // namespace host
}  // namespace pce

#if defined(_WIN32)
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <xinput.h>

// Used only here; each is a kind of controller.
#include "controller_speaker.h"
#include "joystick.h"
#include "playstation.h"

namespace pce {
namespace host {
namespace {

using namespace pce::input;

const struct {
    WORD pad;
    uint32_t button;
} PAD_BUTTONS[] = {
    {XINPUT_GAMEPAD_A, Button_A}, {XINPUT_GAMEPAD_B, Button_B}, {XINPUT_GAMEPAD_X, Button_X}, {XINPUT_GAMEPAD_Y, Button_Y},
    {XINPUT_GAMEPAD_LEFT_SHOULDER, Button_L}, {XINPUT_GAMEPAD_RIGHT_SHOULDER, Button_R},
    {XINPUT_GAMEPAD_START, Button_Plus}, {XINPUT_GAMEPAD_BACK, Button_Minus},
    {XINPUT_GAMEPAD_LEFT_THUMB, Button_StickL}, {XINPUT_GAMEPAD_RIGHT_THUMB, Button_StickR},
    {XINPUT_GAMEPAD_DPAD_UP, Button_Up}, {XINPUT_GAMEPAD_DPAD_DOWN, Button_Down},
    {XINPUT_GAMEPAD_DPAD_LEFT, Button_Left}, {XINPUT_GAMEPAD_DPAD_RIGHT, Button_Right},
};

bool IsOurWindowInFront() {
    if (testing::IsOn()) {
        return true;
    }
    DWORD process = 0;
    GetWindowThreadProcessId(GetForegroundWindow(), &process);
    return process == GetCurrentProcessId();
}

bool IsDown(int key) { return testing::IsOn() ? testing::IsKeyHeld(key) : (GetAsyncKeyState(pce_GetKeyAtPlace(key)) & 0x8000) != 0; }

typedef DWORD(WINAPI* GetPadState)(DWORD, XINPUT_STATE*);
typedef DWORD(WINAPI* SetPadState)(DWORD, XINPUT_VIBRATION*);

bool IsHeld(const Controls& controls, int control) {
    for (uint8_t key : controls.keys[control]) {
        if (key != 0 && IsDown(key)) {
            return true;
        }
    }
    return false;
}

/** The Xbox-style controllers. Looking for one that isn't there takes long, so it is only done now and then. */
class XboxPads {
public:
    XboxPads() {
        if (HMODULE library = LoadLibraryW(L"xinput1_4.dll")) {
            m_Get = reinterpret_cast<GetPadState>(reinterpret_cast<void*>(GetProcAddress(library, "XInputGetState")));
            m_Set = reinterpret_cast<SetPadState>(reinterpret_cast<void*>(GetProcAddress(library, "XInputSetState")));
        }
    }

    /** Reads the controller with this number from 0, or with -1 the first there is. False: there is none. */
    bool Read(int wanted, Pad* pad) {
        if (m_Get == nullptr) {
            return false;
        }
        if (wanted != m_Wanted) {
            Shake(0.0f, 0.0f);
            m_Wanted = wanted;
            m_Index = -1;
            m_UntilSearch = 0;
        }
        const uint32_t taken = GetTakenPads();
        if (m_Index >= 0 && (taken & 1u << m_Index) != 0) {
            Shake(0.0f, 0.0f);
            m_Index = -1;  // it is another player's now
        }
        XINPUT_STATE state = {};
        if (m_Index < 0 && m_UntilSearch-- <= 0) {
            m_UntilSearch = 250;
            for (int i = 0; i < XUSER_MAX_COUNT && m_Index < 0; i++) {
                const bool isFree = (taken & 1u << i) == 0;
                m_Index = isFree && (wanted < 0 || wanted == i) && m_Get(i, &state) == ERROR_SUCCESS ? i : -1;
            }
        }
        if (m_Index < 0) {
            return false;
        }
        if (m_Get(m_Index, &state) != ERROR_SUCCESS) {
            m_Index = -1;
            m_Shake = {};  // whichever comes next is at rest
            return false;
        }
        const XINPUT_GAMEPAD& g = state.Gamepad;
        for (const auto& button : PAD_BUTTONS) {
            pad->buttons |= (g.wButtons & button.pad) != 0 ? button.button : 0;
        }
        pad->buttons |= g.bLeftTrigger > XINPUT_GAMEPAD_TRIGGER_THRESHOLD ? Button_ZL : 0;
        pad->buttons |= g.bRightTrigger > XINPUT_GAMEPAD_TRIGGER_THRESHOLD ? Button_ZR : 0;
        pad->leftX = FromStick(g.sThumbLX, XINPUT_GAMEPAD_LEFT_THUMB_DEADZONE);
        pad->leftY = FromStick(g.sThumbLY, XINPUT_GAMEPAD_LEFT_THUMB_DEADZONE);
        pad->rightX = FromStick(g.sThumbRX, XINPUT_GAMEPAD_RIGHT_THUMB_DEADZONE);
        pad->rightY = FromStick(g.sThumbRY, XINPUT_GAMEPAD_RIGHT_THUMB_DEADZONE);
        pad->triggers[0] = g.bLeftTrigger * STICK_MAX / 255;
        pad->triggers[1] = g.bRightTrigger * STICK_MAX / 255;
        const SHORT raw[] = {g.sThumbLX, g.sThumbLY, g.sThumbRX, g.sThumbRY};
        for (int i = 0; i < 4; i++) {
            pad->raw[i] = raw[i];
        }
        return true;
    }

    /** Strengths are 0 to 1. Only a change is sent. */
    void Shake(float low, float high) {
        const XINPUT_VIBRATION next = {static_cast<WORD>(low * 65535.0f), static_cast<WORD>(high * 65535.0f)};
        if (m_Set != nullptr && m_Index >= 0 &&
            (next.wLeftMotorSpeed != m_Shake.wLeftMotorSpeed || next.wRightMotorSpeed != m_Shake.wRightMotorSpeed)) {
            m_Shake = next;
            m_Set(m_Index, &m_Shake);
        }
    }

    /** The controllers of players 2 to 4 shake with player 1's: the game has one shaking for everybody. */
    void ShakeTaken(float low, float high) {
        const XINPUT_VIBRATION next = {static_cast<WORD>(low * 65535.0f), static_cast<WORD>(high * 65535.0f)};
        const uint32_t taken = GetTakenPads();
        testing::NoteTakenShakes(taken, low, high);
        for (int i = 0; m_Set != nullptr && i < XUSER_MAX_COUNT; i++) {
            const XINPUT_VIBRATION wanted = (taken & 1u << i) != 0 ? next : XINPUT_VIBRATION();
            if (wanted.wLeftMotorSpeed != m_TakenShakes[i].wLeftMotorSpeed || wanted.wRightMotorSpeed != m_TakenShakes[i].wRightMotorSpeed) {
                m_TakenShakes[i] = wanted;
                m_Set(i, &m_TakenShakes[i]);
            }
        }
    }

    /** The number of the one in use, or -1. */
    int GetIndex() const { return m_Index; }
    GetPadState GetReader() const { return m_Get; }

private:
    GetPadState m_Get = nullptr;
    SetPadState m_Set = nullptr;
    int m_Wanted = -1;
    int m_Index = -1;  // the one in use
    int m_UntilSearch = 0;
    XINPUT_VIBRATION m_Shake = {};
    XINPUT_VIBRATION m_TakenShakes[XUSER_MAX_COUNT] = {};
};

/** Turns a swipe over the touchpad into short pushes of the stick, one for each stretch of the way. */
class SwipeStick {
public:
    void Update(bool isOn, int32_t* x, int32_t* y) {
        int movedX, movedY;
        playstation::TakeSwipe(&movedX, &movedY);
        if (!isOn) {
            m_X = m_Y = m_Rest = 0;
            return;
        }
        m_X += movedX;
        m_Y += movedY;
        if (m_Rest > 0) {
            m_Rest--;
        } else if (abs(m_X) >= STRETCH || abs(m_Y) >= STRETCH) {
            const bool isAcross = abs(m_X) > abs(m_Y);
            int& way = isAcross ? m_X : m_Y;
            m_PushX = isAcross ? (way > 0 ? STICK_MAX : -STICK_MAX) : 0;
            m_PushY = isAcross ? 0 : (way > 0 ? -STICK_MAX : STICK_MAX);
            way -= way > 0 ? STRETCH : -STRETCH;
            m_Rest = PUSH + PAUSE;
        }
        if (m_Rest > PAUSE) {
            *x = m_PushX;
            *y = m_PushY;
        }
    }

private:
    static const int STRETCH = 130;          // of the touchpad's 1080 from top to bottom
    static const int PUSH = 12, PAUSE = 12;  // rounds of the input thread, about 50 ms each: the game looks every 33 ms
    int m_X = 0, m_Y = 0, m_Rest = 0;
    int32_t m_PushX = 0, m_PushY = 0;
};

void ReadPad(const XINPUT_GAMEPAD& g, PlayerState* state) {
    for (const auto& button : PAD_BUTTONS) {
        state->buttons |= (g.wButtons & button.pad) != 0 ? button.button : 0;
    }
    state->buttons |= g.bLeftTrigger > XINPUT_GAMEPAD_TRIGGER_THRESHOLD ? Button_ZL : 0;
    state->buttons |= g.bRightTrigger > XINPUT_GAMEPAD_TRIGGER_THRESHOLD ? Button_ZR : 0;
    state->leftX = FromStick(g.sThumbLX, XINPUT_GAMEPAD_LEFT_THUMB_DEADZONE);
    state->leftY = FromStick(g.sThumbLY, XINPUT_GAMEPAD_LEFT_THUMB_DEADZONE);
    state->rightX = FromStick(g.sThumbRX, XINPUT_GAMEPAD_RIGHT_THUMB_DEADZONE);
    state->rightY = FromStick(g.sThumbRY, XINPUT_GAMEPAD_RIGHT_THUMB_DEADZONE);
}

/**
 * Tells the game what every controller holds, for more players than one (pce/pads.h). Asking for one that isn't there
 * takes long, so only one of those is asked for at a time, and seldom.
 */
class AllPads {
public:
    /** A controller that has no number of Windows' (PlayStation, or the one of another kind that was set up) and that player 1 doesn't use. */
    struct Other {
        bool isThere = false;
        Pad pad = {};
    };
    static const int OTHER_COUNT = 2 + EXTRA_PAD_COUNT;

    bool IsPlace(int pad) const { return std::find(m_Places, m_Places + OTHER_COUNT, pad) != m_Places + OTHER_COUNT; }

    /** The place that one of those has among the numbered ones, or -1. */
    int GetPlace(int other) const { return m_Places[other]; }

    void update(GetPadState getPad, double seconds, bool inFront, const Other (&others)[OTHER_COUNT]) {
        for (int k = 0; k < OTHER_COUNT; k++) {
            int& place = m_Places[k];
            if (!others[k].isThere) {
                if (place >= 0) {
                    SetPad(place, PlayerState());
                    place = -1;
                }
                continue;
            }
            for (int i = REAL_PAD_COUNT - 1; i >= 0 && place < 0; i--) {
                place = !m_IsThere[i] && !IsPlace(i) ? i : -1;  // (from the last: Windows gives the first ones first)
            }
            if (place < 0) {
                continue;
            }
            PlayerState state = {};
            state.connected = true;
            if (inFront) {
                const Pad& pad = others[k].pad;
                state.buttons = pad.buttons;
                state.leftX = pad.leftX, state.leftY = pad.leftY, state.rightX = pad.rightX, state.rightY = pad.rightY;
            }
            SetPad(place, state);
        }
        if (getPad != nullptr) {
            const bool looks = m_UntilSearch-- <= 0;
            if (looks) {
                m_UntilSearch = 125;
                m_Searched = (m_Searched + 1) % REAL_PAD_COUNT;
            }
            for (int i = 0; i < REAL_PAD_COUNT; i++) {
                if (IsPlace(i) || (!m_IsThere[i] && !(looks && i == m_Searched))) {
                    continue;
                }
                XINPUT_STATE pad = {};
                PlayerState state = {};
                m_IsThere[i] = getPad(i, &pad) == ERROR_SUCCESS;
                state.connected = m_IsThere[i];
                if (m_IsThere[i] && inFront) {
                    ReadPad(pad.Gamepad, &state);
                }
                SetPad(i, state);
            }
        }
        for (int i = 0; i < TEST_PAD_COUNT; i++) {
            if (m_Presses[i].empty()) {
                continue;
            }
            PlayerState state = {};
            state.connected = true;
            for (const Press& press : m_Presses[i]) {
                if (seconds >= press.start && seconds < press.end) {
                    state.buttons |= press.buttons;
                    state.leftX += press.x * STICK_MAX;
                    state.leftY += press.y * STICK_MAX;
                }
            }
            SetPad(REAL_PAD_COUNT + i, state);
        }
    }

private:
    bool m_IsThere[REAL_PAD_COUNT] = {};
    int m_Places[OTHER_COUNT] = {-1, -1, -1, -1, -1, -1};
    int m_Searched = -1;
    int m_UntilSearch = 0;
    const std::vector<Press> m_Presses[TEST_PAD_COUNT] = {
        ReadPresses(getenv("PCE_INPUT2")), ReadPresses(getenv("PCE_INPUT3")), ReadPresses(getenv("PCE_INPUT4"))};
};

void Run(std::vector<Press> presses) {
    XboxPads xbox;
    SwipeStick swipe;
    HeldButtons held;
    const auto start = std::chrono::steady_clock::now();
    AllPads all;
    const auto readExtra = [](int extra, Pad* pad) {
        const ExtraPads extras = GetExtraPads();
        PlayerState state = {};
        if (extras.read == nullptr || !extras.read(extra, &state, &pad->raw, &pad->triggers)) {
            return false;
        }
        pad->buttons = state.buttons;
        pad->leftX = state.leftX, pad->leftY = state.leftY, pad->rightX = state.rightX, pad->rightY = state.rightY;
        return true;
    };
    for (;;) {
        PlayerState state = {};
        state.connected = true;
        state.style = Style_Pro;
        int x = 0, y = 0, rightX = 0, rightY = 0;
        const bool inFront = IsOurWindowInFront();
        const Controls controls = GetControls();
        // A controller doesn't count as somebody being there: without this the screen goes dark in the middle of playing.
        if (static uint32_t s_Round = 0; ++s_Round % 5000 == 0 && inFront && !testing::IsOn()) {  // (about every half minute)
            SetThreadExecutionState(ES_DISPLAY_REQUIRED | ES_SYSTEM_REQUIRED);
        }
        if (inFront && !IsDown(VK_MENU)) {
            for (int i = 0; i < BUTTON_COUNT; i++) {
                state.buttons |= IsHeld(controls, i) ? 1u << i : 0;
            }
            x = IsHeld(controls, Control_StickRight) - IsHeld(controls, Control_StickLeft);
            y = IsHeld(controls, Control_StickUp) - IsHeld(controls, Control_StickDown);
            rightX = IsHeld(controls, Control_RightStickRight) - IsHeld(controls, Control_RightStickLeft);
            rightY = IsHeld(controls, Control_RightStickUp) - IsHeld(controls, Control_RightStickDown);
        }
        const double seconds = std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count();
        for (const Press& press : presses) {
            if (seconds >= press.start && seconds < press.end) {
                state.buttons |= press.buttons;
                x += press.x;
                y += press.y;
            }
        }
        const auto direction = [](int value, bool isDiagonal) {
            return (value > 0) * (isDiagonal ? 23170 : STICK_MAX) - (value < 0) * (isDiagonal ? 23170 : STICK_MAX);
        };
        state.leftX = direction(x, x != 0 && y != 0);
        state.leftY = direction(y, x != 0 && y != 0);
        state.rightX = direction(rightX, rightX != 0 && rightY != 0);
        state.rightY = direction(rightY, rightX != 0 && rightY != 0);

        Pad pad = {};
        const bool isPlayStation = controls.controller == Controller_PlayStation;
        playstation::Want(isPlayStation || controls.light >= 0 || controls.hasSpeaker || AreOthersWanted());
        speaker::Want(controls.hasSpeaker);
        bool isThere;
        AllPads::Other others[AllPads::OTHER_COUNT];
        for (int k = 0; k < EXTRA_PAD_COUNT; k++) {
            others[2 + k].isThere = readExtra(k, &others[2 + k].pad);
        }
        int extra = -1;  // the one that player 1 plays on
        if (isPlayStation || controls.controller == Controller_Own) {
            xbox.Shake(0.0f, 0.0f);  // it may have been shaking when another was chosen
        }
        if (isPlayStation) {
            isThere = playstation::Read(&pad);
        } else if (controls.controller == Controller_Own) {
            isThere = joystick::Read(&pad);
        } else {
            isThere = xbox.Read(controls.controller - 1, &pad);
            for (int k = 0; k < EXTRA_PAD_COUNT && !isThere; k++) {
                const int place = all.GetPlace(2 + k);
                if (others[2 + k].isThere && place >= 0 && (GetTakenPads() & 1u << place) == 0 &&
                    (controls.controller == Controller_First || controls.controller - 1 == place)) {
                    extra = k;
                    pad = others[2 + k].pad;
                    isThere = true;
                }
            }
            float low = 0.0f, high = 0.0f;
            if (inFront || controls.worksInBackground) {
                GetPulse(&low, &high);
            }
            xbox.Shake(low, high);
            if (testing::IsOn()) {
                testing::NoteShake(low, high);
            }
        }
        float takenLow = 0.0f, takenHigh = 0.0f;
        if (GetTakenPads() != 0 && (inFront || controls.worksInBackground)) {
            GetPulse(&takenLow, &takenHigh);
        }
        xbox.ShakeTaken(takenLow, takenHigh);
        if (const ExtraPads extras = GetExtraPads(); extras.shake != nullptr) {
            float low = 0.0f, high = 0.0f;
            if (inFront || controls.worksInBackground) {
                GetPulse(&low, &high);
            }
            for (int k = 0; k < EXTRA_PAD_COUNT; k++) {
                const int place = all.GetPlace(2 + k);
                const bool isPlayed = k == extra || (place >= 0 && (GetTakenPads() & 1u << place) != 0);
                extras.shake(k, isPlayed ? low : 0.0f, isPlayed ? high : 0.0f);
            }
        }
        int testSticks[4];
        if (uint32_t testButtons = 0; testing::GetPad(&testButtons, &testSticks)) {
            isThere = true;
            pad.buttons = testButtons;
            std::copy(testSticks, testSticks + 4, pad.raw);
            const int plays[4] = {XINPUT_GAMEPAD_LEFT_THUMB_DEADZONE, XINPUT_GAMEPAD_LEFT_THUMB_DEADZONE, XINPUT_GAMEPAD_RIGHT_THUMB_DEADZONE,
                                  XINPUT_GAMEPAD_RIGHT_THUMB_DEADZONE};
            int32_t* const sticks[4] = {&pad.leftX, &pad.leftY, &pad.rightX, &pad.rightY};
            for (int k = 0; k < 4; k++) {
                *sticks[k] = FromStick(pad.raw[k], plays[k]);
            }
        }
        joystick::Capture();
        SetRawSticks(pad.raw);
        PlayerState own = {};
        own.connected = isThere;
        if (isThere && (inFront || controls.worksInBackground)) {
            own.buttons = pad.buttons;
            own.leftX = pad.leftX, own.leftY = pad.leftY, own.rightX = pad.rightX, own.rightY = pad.rightY;
        }
        SetMainPadState(own);
        if (isThere && (inFront || controls.worksInBackground)) {
            ApplyPoints(controls, &pad);
            ApplyRange(controls.sticks[0], pad.raw[0], pad.raw[1], &pad.leftX, &pad.leftY);
            ApplyRange(controls.sticks[1], pad.raw[2], pad.raw[3], &pad.rightX, &pad.rightY);
            pad.buttons = held.Filter(controls.buttons, pad.buttons | GetStickPlaces(pad.leftX, pad.leftY, pad.rightX, pad.rightY));
            ApplyWays(controls, &pad);  // (it knows of swapSticks, too)
            if (controls.swapSticks && std::all_of(controls.ways, controls.ways + 8, [](int16_t way) { return way == Way_AsItIs; })) {
                std::swap(pad.leftX, pad.rightX);
                std::swap(pad.leftY, pad.rightY);
            }
            for (int i = 0; i < BUTTON_COUNT; i++) {
                const int button = controls.buttons[i];
                state.buttons |= button >= 0 && (pad.buttons & 1u << button) != 0 ? 1u << i : 0;
            }
            if (isPlayStation) {
                swipe.Update(IsTouchpadStick() && pad.leftX == 0 && pad.leftY == 0, &pad.leftX, &pad.leftY);
            }
            if (pad.leftX != 0 || pad.leftY != 0) {
                state.leftX = pad.leftX;
                state.leftY = pad.leftY;
            }
            if (pad.rightX != 0 || pad.rightY != 0) {
                state.rightX = pad.rightX;
                state.rightY = pad.rightY;
            }
        }
        if (state.buttons != 0 || state.leftX != 0 || state.leftY != 0 || state.rightX != 0 || state.rightY != 0) {
            SetOtherInputUsed();
        }
        SetPlayerState(0, state);
        // On a controller of another kind player 1 leaves all of these to the others.
        SetMainPad(isPlayStation || controls.controller == Controller_Own ? PAD_COUNT : extra >= 0 ? all.GetPlace(2 + extra) : xbox.GetIndex());
        if (AreOthersWanted() && !testing::IsOn()) {
            others[0].isThere = !isPlayStation && playstation::Read(&others[0].pad);
            others[1].isThere = controls.controller != Controller_Own && controls.ownDevice != 0 && joystick::Read(&others[1].pad);
        }
        all.update(xbox.GetReader(), seconds, inFront || controls.worksInBackground, others);
        for (int k = 0; k < EXTRA_PAD_COUNT; k++) {
            SetExtraPlace(k, all.GetPlace(2 + k));
        }
        const int place = all.GetPlace(0);
        playstation::ShakeForOther(place >= 0 && (GetTakenPads() & 1u << place) != 0);
        std::this_thread::sleep_for(std::chrono::milliseconds(4));
    }
}

}  // namespace

void StartInput() {
    SetVibrationCallback([](const Vibration& vibration) {
        if (vibration.player == 0) {
            SetGameRumble(vibration.isRight, vibration.lowAmplitude, vibration.highAmplitude);
        }
    });
    std::thread(Run, ReadPresses(getenv("PCE_INPUT"))).detach();
}

}  // namespace host
}  // namespace pce

#elif defined(PCE_USE_SDL3)

#include <SDL3/SDL_events.h>
#include <SDL3/SDL_gamepad.h>
#include <SDL3/SDL_haptic.h>
#include <SDL3/SDL_init.h>
#include <SDL3/SDL_keyboard.h>
#include <SDL3/SDL_scancode.h>

#include <algorithm>
#include <atomic>
#include <mutex>

#include "pce/gfx.h"
#include "pce/sdl_pad.h"
#include "pce/window.h"

namespace pce {
namespace host {
namespace {

using namespace pce::input;

const int STICK_PLAY = 4000;
const Sint16 TRIGGER_THRESHOLD = 8000;

SDL_Scancode VkToScancode(int vk) {
    if (vk >= 'A' && vk <= 'Z') return static_cast<SDL_Scancode>(SDL_SCANCODE_A + (vk - 'A'));
    if (vk == '0') return SDL_SCANCODE_0;
    if (vk >= '1' && vk <= '9') return static_cast<SDL_Scancode>(SDL_SCANCODE_1 + (vk - '1'));
    if (vk >= 0x70 && vk <= 0x7B) return static_cast<SDL_Scancode>(SDL_SCANCODE_F1 + (vk - 0x70));
    if (vk >= 0x7C && vk <= 0x87) return static_cast<SDL_Scancode>(SDL_SCANCODE_F13 + (vk - 0x7C));
    if (vk == 0x60) return SDL_SCANCODE_KP_0;
    if (vk >= 0x61 && vk <= 0x69) return static_cast<SDL_Scancode>(SDL_SCANCODE_KP_1 + (vk - 0x61));
    switch (vk) {
    case 0x08: return SDL_SCANCODE_BACKSPACE;
    case 0x09: return SDL_SCANCODE_TAB;
    case 0x0D: return SDL_SCANCODE_RETURN;
    case 0x1B: return SDL_SCANCODE_ESCAPE;
    case 0x20: return SDL_SCANCODE_SPACE;
    case 0x21: return SDL_SCANCODE_PAGEUP;
    case 0x22: return SDL_SCANCODE_PAGEDOWN;
    case 0x23: return SDL_SCANCODE_END;
    case 0x24: return SDL_SCANCODE_HOME;
    case 0x25: return SDL_SCANCODE_LEFT;
    case 0x26: return SDL_SCANCODE_UP;
    case 0x27: return SDL_SCANCODE_RIGHT;
    case 0x28: return SDL_SCANCODE_DOWN;
    case 0x2D: return SDL_SCANCODE_INSERT;
    case 0x2E: return SDL_SCANCODE_DELETE;
    case 0x6A: return SDL_SCANCODE_KP_MULTIPLY;
    case 0x6B: return SDL_SCANCODE_KP_PLUS;
    case 0x6C: return SDL_SCANCODE_KP_COMMA;
    case 0x6D: return SDL_SCANCODE_KP_MINUS;
    case 0x6E: return SDL_SCANCODE_KP_PERIOD;
    case 0x6F: return SDL_SCANCODE_KP_DIVIDE;
    case 0xA0: return SDL_SCANCODE_LSHIFT;
    case 0xA1: return SDL_SCANCODE_RSHIFT;
    case 0xA2: return SDL_SCANCODE_LCTRL;
    case 0xA3: return SDL_SCANCODE_RCTRL;
    case 0xA4: return SDL_SCANCODE_LALT;
    case 0xA5: return SDL_SCANCODE_RALT;
    case 0xBA: return SDL_SCANCODE_SEMICOLON;
    case 0xBB: return SDL_SCANCODE_EQUALS;
    case 0xBC: return SDL_SCANCODE_COMMA;
    case 0xBD: return SDL_SCANCODE_MINUS;
    case 0xBE: return SDL_SCANCODE_PERIOD;
    case 0xBF: return SDL_SCANCODE_SLASH;
    case 0xC0: return SDL_SCANCODE_GRAVE;
    case 0xDB: return SDL_SCANCODE_LEFTBRACKET;
    case 0xDC: return SDL_SCANCODE_BACKSLASH;
    case 0xDD: return SDL_SCANCODE_RIGHTBRACKET;
    case 0xDE: return SDL_SCANCODE_APOSTROPHE;
    default: return SDL_SCANCODE_UNKNOWN;
    }
}

bool IsVkDown(const bool* keys, int numKeys, int vk) {
    auto down = [&](SDL_Scancode sc) { return sc != SDL_SCANCODE_UNKNOWN && static_cast<int>(sc) < numKeys && keys[sc]; };
    switch (vk) {
    case 0x10: return down(SDL_SCANCODE_LSHIFT) || down(SDL_SCANCODE_RSHIFT);
    case 0x11: return down(SDL_SCANCODE_LCTRL) || down(SDL_SCANCODE_RCTRL);
    case 0x12: return down(SDL_SCANCODE_LALT) || down(SDL_SCANCODE_RALT);
    default: return down(VkToScancode(vk));
    }
}

bool IsKeyDown(const bool* keys, int numKeys, int vk) {
    if (testing::IsOn()) {
        return testing::IsKeyHeld(vk);
    }
    return keys != nullptr && IsVkDown(keys, numKeys, vk);
}

bool IsHeld(const Controls& controls, int control, const bool* keys, int numKeys) {
    for (uint8_t key : controls.keys[control]) {
        if (key != 0 && IsKeyDown(keys, numKeys, key)) {
            return true;
        }
    }
    return false;
}

bool IsOurWindowInFront() { return testing::IsOn() || gfx::IsWindowInFront(); }

/** Turns a swipe over a gamepad touchpad into short pushes of the left stick. */
class TouchpadSwipe {
public:
    void Update(bool isOn, bool hasFinger, int movedX, int movedY, int32_t* x, int32_t* y) {
        if (!isOn || !hasFinger) {
            if (!isOn) {
                m_X = m_Y = m_Rest = 0;
            }
            return;
        }
        m_X += movedX;
        m_Y += movedY;
        if (m_Rest > 0) {
            m_Rest--;
        } else if (abs(m_X) >= STRETCH || abs(m_Y) >= STRETCH) {
            const bool isAcross = abs(m_X) > abs(m_Y);
            int& way = isAcross ? m_X : m_Y;
            m_PushX = isAcross ? (way > 0 ? STICK_MAX : -STICK_MAX) : 0;
            m_PushY = isAcross ? 0 : (way > 0 ? -STICK_MAX : STICK_MAX);
            way -= way > 0 ? STRETCH : -STRETCH;
            m_Rest = PUSH + PAUSE;
        }
        if (m_Rest > PAUSE) {
            *x = m_PushX;
            *y = m_PushY;
        }
    }

private:
    static const int STRETCH = 130;
    static const int PUSH = 12, PAUSE = 12;
    int m_X = 0, m_Y = 0, m_Rest = 0;
    int32_t m_PushX = 0, m_PushY = 0;
};

std::atomic<bool> s_IsBackTapped{false};
double s_BackUntil = 0.0;

struct TouchSample {
    bool hasTouchpad = false;
    bool hasFinger = false;
    float x = 0.0f;
    float y = 0.0f;
};

void ReadRawGamepad(SDL_Gamepad* pad, Pad* out, TouchSample* touch) {
    static const struct {
        SDL_GamepadButton btn;
        uint32_t outBtn;
    } MAP[] = {
        {SDL_GAMEPAD_BUTTON_SOUTH, Button_A},
        {SDL_GAMEPAD_BUTTON_EAST, Button_B},
        {SDL_GAMEPAD_BUTTON_WEST, Button_X},
        {SDL_GAMEPAD_BUTTON_NORTH, Button_Y},
        {SDL_GAMEPAD_BUTTON_LEFT_SHOULDER, Button_L},
        {SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER, Button_R},
        {SDL_GAMEPAD_BUTTON_START, Button_Plus},
        {SDL_GAMEPAD_BUTTON_BACK, Button_Minus},
        {SDL_GAMEPAD_BUTTON_LEFT_STICK, Button_StickL},
        {SDL_GAMEPAD_BUTTON_RIGHT_STICK, Button_StickR},
        {SDL_GAMEPAD_BUTTON_DPAD_UP, Button_Up},
        {SDL_GAMEPAD_BUTTON_DPAD_DOWN, Button_Down},
        {SDL_GAMEPAD_BUTTON_DPAD_LEFT, Button_Left},
        {SDL_GAMEPAD_BUTTON_DPAD_RIGHT, Button_Right},
    };
    for (const auto& entry : MAP) {
        if (SDL_GetGamepadButton(pad, entry.btn)) {
            out->buttons |= entry.outBtn;
        }
    }
    const Sint16 zl = SDL_GetGamepadAxis(pad, SDL_GAMEPAD_AXIS_LEFT_TRIGGER);
    const Sint16 zr = SDL_GetGamepadAxis(pad, SDL_GAMEPAD_AXIS_RIGHT_TRIGGER);
    if (zl > TRIGGER_THRESHOLD) out->buttons |= Button_ZL;
    if (zr > TRIGGER_THRESHOLD) out->buttons |= Button_ZR;
    out->triggers[0] = std::max<int>(zl, 0);
    out->triggers[1] = std::max<int>(zr, 0);

    const int lx = std::clamp(static_cast<int>(SDL_GetGamepadAxis(pad, SDL_GAMEPAD_AXIS_LEFTX)), -STICK_MAX, STICK_MAX);
    const int ly = std::clamp(-static_cast<int>(SDL_GetGamepadAxis(pad, SDL_GAMEPAD_AXIS_LEFTY)), -STICK_MAX, STICK_MAX);
    const int rx = std::clamp(static_cast<int>(SDL_GetGamepadAxis(pad, SDL_GAMEPAD_AXIS_RIGHTX)), -STICK_MAX, STICK_MAX);
    const int ry = std::clamp(-static_cast<int>(SDL_GetGamepadAxis(pad, SDL_GAMEPAD_AXIS_RIGHTY)), -STICK_MAX, STICK_MAX);
    out->raw[0] = lx;
    out->raw[1] = ly;
    out->raw[2] = rx;
    out->raw[3] = ry;
    out->leftX = FromStick(lx, STICK_PLAY);
    out->leftY = FromStick(ly, STICK_PLAY);
    out->rightX = FromStick(rx, STICK_PLAY);
    out->rightY = FromStick(ry, STICK_PLAY);

    if (touch != nullptr && SDL_GetNumGamepadTouchpads(pad) > 0 && SDL_GetNumGamepadTouchpadFingers(pad, 0) > 0) {
        bool down = false;
        float fx = 0.0f, fy = 0.0f, pressure = 0.0f;
        touch->hasTouchpad = true;
        if (SDL_GetGamepadTouchpadFinger(pad, 0, 0, &down, &fx, &fy, &pressure) && down) {
            touch->hasFinger = true;
            touch->x = fx;
            touch->y = fy;
        }
    }
}

class SdlPads {
public:
    void Refresh() {
        std::lock_guard<std::mutex> lock(m_Mutex);
        int count = 0;
        SDL_JoystickID* ids = SDL_GetGamepads(&count);
        for (int slot = 0; slot < REAL_PAD_COUNT; slot++) {
            if (m_Pads[slot] != nullptr && !SDL_GamepadConnected(m_Pads[slot])) {
                SDL_CloseGamepad(m_Pads[slot]);
                m_Pads[slot] = nullptr;
                m_Ids[slot] = 0;
                m_LedColor[slot] = -1;
                m_RumbleLow[slot] = 0;
                m_RumbleHigh[slot] = 0;
                m_RumbleTicks[slot] = 0;
            }
        }
        for (int i = 0; ids != nullptr && i < count; i++) {
            bool already = false;
            for (int slot = 0; slot < REAL_PAD_COUNT; slot++) {
                if (m_Pads[slot] != nullptr && m_Ids[slot] == ids[i]) {
                    already = true;
                    break;
                }
            }
            if (already) {
                continue;
            }
            for (int slot = 0; slot < REAL_PAD_COUNT; slot++) {
                if (m_Pads[slot] == nullptr) {
                    m_Pads[slot] = SDL_OpenGamepad(ids[i]);
                    if (m_Pads[slot] != nullptr) {
                        FollowLetters(m_Pads[slot]);
                        m_Ids[slot] = ids[i];
                        m_LedColor[slot] = -1;
                        m_RumbleLow[slot] = 0;
                        m_RumbleHigh[slot] = 0;
                        m_RumbleTicks[slot] = 0;
                    }
                    break;
                }
            }
        }
        if (ids != nullptr) {
            SDL_free(ids);
        }
    }

    /** Picks player 1's active SDL slot (honoring controls.controller and GetTakenPads()) and reads it. */
    bool ReadMain(int controller, int light, Pad* out, TouchSample* touch) {
        std::lock_guard<std::mutex> lock(m_Mutex);
        const int wanted = (controller == Controller_PlayStation || controller == Controller_Own) ? -1 : (controller - 1);
        if (wanted != m_Wanted) {
            ShakeLocked(m_MainSlot, 0.0f, 0.0f);
            m_Wanted = wanted;
            m_MainSlot = -1;
            m_MainId = 0;
        }
        const uint32_t taken = GetTakenPads();
        if (m_MainSlot >= 0 &&
            (m_Pads[m_MainSlot] == nullptr || m_Ids[m_MainSlot] != m_MainId || !SDL_GamepadConnected(m_Pads[m_MainSlot]) ||
             (taken & (1u << m_MainSlot)) != 0)) {
            ShakeLocked(m_MainSlot, 0.0f, 0.0f);
            m_MainSlot = -1;
            m_MainId = 0;
        }
        if (m_MainSlot < 0) {
            for (int i = 0; i < REAL_PAD_COUNT; i++) {
                const bool isFree = (taken & (1u << i)) == 0;
                if (isFree && (wanted < 0 || wanted == i) && m_Pads[i] != nullptr && SDL_GamepadConnected(m_Pads[i])) {
                    m_MainSlot = i;
                    m_MainId = m_Ids[i];
                    break;
                }
            }
        }
        if (m_MainSlot < 0) {
            return false;
        }
        SDL_Gamepad* pad = m_Pads[m_MainSlot];
        if (light >= 0) {
            if (m_LedColor[m_MainSlot] != light) {
                SDL_SetGamepadLED(pad, static_cast<Uint8>((light >> 16) & 0xff), static_cast<Uint8>((light >> 8) & 0xff),
                                  static_cast<Uint8>(light & 0xff));
                m_LedColor[m_MainSlot] = light;
            }
        } else {
            m_LedColor[m_MainSlot] = -1;
        }
        ReadRawGamepad(pad, out, touch);
        return true;
    }

    /** Reads one slot directly into a raw unremapped PlayerState for pce/pads.h. */
    void ReadSlotForAll(int slot, bool readValues, PlayerState* out) {
        *out = PlayerState{};
        std::lock_guard<std::mutex> lock(m_Mutex);
        SDL_Gamepad* pad = (slot >= 0 && slot < REAL_PAD_COUNT) ? m_Pads[slot] : nullptr;
        if (pad == nullptr || !SDL_GamepadConnected(pad)) {
            return;
        }
        out->connected = true;
        out->style = Style_Pro;
        if (!readValues) {
            return;
        }
        Pad raw = {};
        ReadRawGamepad(pad, &raw, nullptr);
        out->buttons = raw.buttons;
        out->leftX = raw.leftX;
        out->leftY = raw.leftY;
        out->rightX = raw.rightX;
        out->rightY = raw.rightY;
    }

    void ShakeMain(float low, float high) {
        std::lock_guard<std::mutex> lock(m_Mutex);
        ShakeLocked(m_MainSlot, low, high);
        SDL_Gamepad* const pad = m_MainSlot >= 0 && m_MainSlot < REAL_PAD_COUNT ? m_Pads[m_MainSlot] : nullptr;
        const bool hasMotors = pad != nullptr && SDL_GetBooleanProperty(SDL_GetGamepadProperties(pad), SDL_PROP_GAMEPAD_CAP_RUMBLE_BOOLEAN, false);
        ShakeDevice(!hasMotors && GetControls().shakesDevice, low * 0.6f + high * 0.4f);
        testing::NoteTakenShakes(GetTakenPads(), low, high);
        // The controllers of players 2 to 4 shake with player 1's: the game has one shaking for everybody.
        for (int slot = 0; slot < REAL_PAD_COUNT; slot++) {
            const bool isTaken = (GetTakenPads() & 1u << slot) != 0;
            if (slot != m_MainSlot && (isTaken || m_RumbleLow[slot] != 0 || m_RumbleHigh[slot] != 0)) {
                ShakeLocked(slot, isTaken ? low : 0.0f, isTaken ? high : 0.0f);
            }
        }
    }

    int GetMainSlot() {
        std::lock_guard<std::mutex> lock(m_Mutex);
        return m_MainSlot;
    }

private:
    /** The phone's or handheld's own motor. */
    void ShakeDevice(bool isOn, float strength) {
        SetDeviceShaking(isOn);
#if defined(__ANDROID__)
        static SDL_Haptic* s_Motor = nullptr;
        static bool s_IsFound = false, s_WasOn = false;
        static int s_Ticks = 0;
        const bool isShaking = isOn && strength > 0.0f;
        if (isShaking && !s_IsFound) {
            s_IsFound = true;
            int count = 0;
            SDL_HapticID* const motors = SDL_InitSubSystem(SDL_INIT_HAPTIC) ? SDL_GetHaptics(&count) : nullptr;
            for (int i = 0; motors != nullptr && i < count && s_Motor == nullptr; i++) {
                const char* const name = SDL_GetHapticNameForID(motors[i]);
                if (name != nullptr && strcmp(name, "VIBRATOR_SERVICE") == 0) {
                    s_Motor = SDL_OpenHaptic(motors[i]);
                }
            }
            SDL_free(motors);
            if (s_Motor != nullptr && !SDL_InitHapticRumble(s_Motor)) {
                SDL_CloseHaptic(s_Motor);
                s_Motor = nullptr;
            }
        }
        if (s_Motor != nullptr && isShaking && (!s_WasOn || ++s_Ticks >= 25)) {
            SDL_PlayHapticRumble(s_Motor, std::min(strength, 1.0f), 250);
            s_Ticks = 0;
        } else if (s_Motor != nullptr && !isShaking && s_WasOn) {
            SDL_StopHapticRumble(s_Motor);
        }
        s_WasOn = isShaking;
#elif defined(__APPLE__) && TARGET_OS_IPHONE
        // An iPhone has knocks rather than a motor: a row of them, as strong as the shaking.
        static int s_Ticks = 0;
        if (isOn && strength > 0.0f && s_Ticks++ % 5 == 0) {
            pce_ios_haptic_knock(std::min(strength, 1.0f));
        } else if (!isOn || strength <= 0.0f) {
            s_Ticks = 0;
        }
#else
        (void)strength;
#endif
    }

    void ShakeLocked(int slot, float low, float high) {
        if (slot < 0 || slot >= REAL_PAD_COUNT || m_Pads[slot] == nullptr || !SDL_GamepadConnected(m_Pads[slot]) ||
            StallsWhenShaken(SDL_GetGamepadVendor(m_Pads[slot]), SDL_GetGamepadProduct(m_Pads[slot]))) {
            return;
        }
        const Uint16 nextLow = static_cast<Uint16>(std::clamp(low, 0.0f, 1.0f) * 65535.0f);
        const Uint16 nextHigh = static_cast<Uint16>(std::clamp(high, 0.0f, 1.0f) * 65535.0f);
        const bool isChanged = nextLow != m_RumbleLow[slot] || nextHigh != m_RumbleHigh[slot];
        if (nextLow == 0 && nextHigh == 0) {
            if (isChanged) {
                SDL_RumbleGamepad(m_Pads[slot], 0, 0, 0);
                m_RumbleLow[slot] = 0;
                m_RumbleHigh[slot] = 0;
                m_RumbleTicks[slot] = 0;
            }
            return;
        }
        // Keep active rumble alive across the 250ms SDL duration when strength stays constant.
        if (isChanged || ++m_RumbleTicks[slot] >= 25) {
            SDL_RumbleGamepad(m_Pads[slot], nextLow, nextHigh, 250);
            m_RumbleLow[slot] = nextLow;
            m_RumbleHigh[slot] = nextHigh;
            m_RumbleTicks[slot] = 0;
        }
    }

    std::mutex m_Mutex;
    SDL_Gamepad* m_Pads[REAL_PAD_COUNT] = {};
    SDL_JoystickID m_Ids[REAL_PAD_COUNT] = {};
    int m_LedColor[REAL_PAD_COUNT] = {-1, -1, -1, -1};
    Uint16 m_RumbleLow[REAL_PAD_COUNT] = {};
    Uint16 m_RumbleHigh[REAL_PAD_COUNT] = {};
    int m_RumbleTicks[REAL_PAD_COUNT] = {};
    int m_Wanted = -1;
    int m_MainSlot = -1;
    SDL_JoystickID m_MainId = 0;
};

void Run(std::vector<Press> presses) {
    SdlPads pads;
    HeldButtons held;
    TouchpadSwipe swipe;
    bool hadFinger = false;
    float lastFingerX = 0.0f, lastFingerY = 0.0f;
    const std::vector<Press> extra[TEST_PAD_COUNT] = {
        ReadPresses(getenv("PCE_INPUT2")),
        ReadPresses(getenv("PCE_INPUT3")),
        ReadPresses(getenv("PCE_INPUT4")),
    };
    const auto start = std::chrono::steady_clock::now();
    uint32_t tick = 0;
    for (;;) {
        if ((tick++ & 63) == 0) {
            pads.Refresh();
        }
        const double seconds = std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count();
        const bool inFront = IsOurWindowInFront();
        const Controls controls = GetControls();

        PlayerState state = {};
        state.connected = true;
        state.style = Style_Pro;
        int x = 0, y = 0, rightX = 0, rightY = 0;
        if (inFront) {
            int numKeys = 0;
            const bool* keys = testing::IsOn() ? nullptr : SDL_GetKeyboardState(&numKeys);
            if (!IsKeyDown(keys, numKeys, 0x12)) {
                for (int i = 0; i < BUTTON_COUNT; i++) {
                    state.buttons |= IsHeld(controls, i, keys, numKeys) ? 1u << i : 0;
                }
                x = IsHeld(controls, Control_StickRight, keys, numKeys) - IsHeld(controls, Control_StickLeft, keys, numKeys);
                y = IsHeld(controls, Control_StickUp, keys, numKeys) - IsHeld(controls, Control_StickDown, keys, numKeys);
                rightX = IsHeld(controls, Control_RightStickRight, keys, numKeys) -
                         IsHeld(controls, Control_RightStickLeft, keys, numKeys);
                rightY =
                    IsHeld(controls, Control_RightStickUp, keys, numKeys) - IsHeld(controls, Control_RightStickDown, keys, numKeys);
            }
        }
        for (const Press& press : presses) {
            if (seconds >= press.start && seconds < press.end) {
                state.buttons |= press.buttons;
                x += press.x;
                y += press.y;
            }
        }
        const auto direction = [](int value, bool isDiagonal) {
            return (value > 0) * (isDiagonal ? 23170 : STICK_MAX) - (value < 0) * (isDiagonal ? 23170 : STICK_MAX);
        };
        state.leftX = direction(x, x != 0 && y != 0);
        state.leftY = direction(y, x != 0 && y != 0);
        state.rightX = direction(rightX, rightX != 0 && rightY != 0);
        state.rightY = direction(rightY, rightX != 0 && rightY != 0);

        Pad pad = {};
        TouchSample touch = {};
        bool isThere = pads.ReadMain(controls.controller, controls.light, &pad, &touch);
        int movedX = 0, movedY = 0;
        if (touch.hasFinger && hadFinger) {
            movedX = static_cast<int>((touch.x - lastFingerX) * 1920.0f);
            movedY = static_cast<int>((touch.y - lastFingerY) * 1080.0f);
        }
        hadFinger = touch.hasFinger;
        lastFingerX = touch.x;
        lastFingerY = touch.y;

        float low = 0.0f, high = 0.0f;
        if (inFront || controls.worksInBackground) {
            GetPulse(&low, &high);
        }
        pads.ShakeMain(low, high);
        if (testing::IsOn()) {
            testing::NoteShake(low, high);
        }

        int testSticks[4];
        if (uint32_t testButtons = 0; testing::GetPad(&testButtons, &testSticks)) {
            isThere = true;
            pad.buttons = testButtons;
            std::copy(testSticks, testSticks + 4, pad.raw);
            int32_t* const sticks[4] = {&pad.leftX, &pad.leftY, &pad.rightX, &pad.rightY};
            for (int k = 0; k < 4; k++) {
                *sticks[k] = FromStick(pad.raw[k], STICK_PLAY);
            }
        }
        SetRawSticks(pad.raw);
        PlayerState own = {};
        own.connected = isThere;
        if (isThere && (inFront || controls.worksInBackground)) {
            own.buttons = pad.buttons;
            own.leftX = pad.leftX, own.leftY = pad.leftY, own.rightX = pad.rightX, own.rightY = pad.rightY;
        }
        SetMainPadState(own);
        if (isThere && (inFront || controls.worksInBackground)) {
            ApplyPoints(controls, &pad);
            ApplyRange(controls.sticks[0], pad.raw[0], pad.raw[1], &pad.leftX, &pad.leftY);
            ApplyRange(controls.sticks[1], pad.raw[2], pad.raw[3], &pad.rightX, &pad.rightY);
            pad.buttons = held.Filter(controls.buttons, pad.buttons | GetStickPlaces(pad.leftX, pad.leftY, pad.rightX, pad.rightY));
            ApplyWays(controls, &pad);  // (it knows of swapSticks, too)
            if (controls.swapSticks && std::all_of(controls.ways, controls.ways + 8, [](int16_t way) { return way == Way_AsItIs; })) {
                std::swap(pad.leftX, pad.rightX);
                std::swap(pad.leftY, pad.rightY);
            }
            for (int i = 0; i < BUTTON_COUNT; i++) {
                const int button = controls.buttons[i];
                state.buttons |= button >= 0 && (pad.buttons & 1u << button) != 0 ? 1u << i : 0;
            }
            swipe.Update(touch.hasTouchpad && IsTouchpadStick() && pad.leftX == 0 && pad.leftY == 0, touch.hasFinger, movedX, movedY,
                         &pad.leftX, &pad.leftY);
            if (pad.leftX != 0 || pad.leftY != 0) {
                state.leftX = pad.leftX;
                state.leftY = pad.leftY;
            }
            if (pad.rightX != 0 || pad.rightY != 0) {
                state.rightX = pad.rightX;
                state.rightY = pad.rightY;
            }
        }
        if (state.buttons != 0 || state.leftX != 0 || state.leftY != 0 || state.rightX != 0 || state.rightY != 0) {
            SetOtherInputUsed();
        }
        if (seconds < s_BackUntil) {
            state.buttons |= Button_B;
        } else if (s_IsBackTapped.exchange(false)) {
            s_BackUntil = seconds + 0.1;
        }
        SetPlayerState(0, state);
        SetMainPad(pads.GetMainSlot());

        for (int i = 0; i < REAL_PAD_COUNT; i++) {
            PlayerState padState = {};
            pads.ReadSlotForAll(i, inFront || controls.worksInBackground, &padState);
            SetPad(i, padState);
        }
        for (int i = 0; i < TEST_PAD_COUNT; i++) {
            if (extra[i].empty()) {
                continue;
            }
            PlayerState testState = {};
            testState.connected = true;
            testState.style = Style_Pro;
            for (const Press& press : extra[i]) {
                if (seconds >= press.start && seconds < press.end) {
                    testState.buttons |= press.buttons;
                    testState.leftX += press.x * STICK_MAX;
                    testState.leftY += press.y * STICK_MAX;
                }
            }
            SetPad(REAL_PAD_COUNT + i, testState);
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(4));
    }
}

}  // namespace

void TapBack() { s_IsBackTapped = true; }

void StartInput() {
    SetVibrationCallback([](const Vibration& vibration) {
        if (vibration.player == 0) {
            SetGameRumble(vibration.isRight, vibration.lowAmplitude, vibration.highAmplitude);
        }
    });
    std::thread(Run, ReadPresses(getenv("PCE_INPUT"))).detach();
}

}  // namespace host
}  // namespace pce

#else

namespace pce {
namespace host {
void StartInput() {}
}  // namespace host
}  // namespace pce

#endif
