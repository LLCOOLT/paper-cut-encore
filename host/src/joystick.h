// Controllers that are neither Xbox-style nor from PlayStation, through the old joystick functions of Windows, which know
// every one but not what its buttons are called. The player tells that by pressing them (features/controllers).
#pragma once
#include "input.h"

#include <windows.h>

#include <mmsystem.h>

#include <stdlib.h>

#include <vector>

#include "pce/controls.h"
#include "pce/input.h"

namespace pce {
namespace host {
namespace joystick {

using namespace pce::input;

const int AXES = 6;

struct Reading {
    uint32_t buttons;
    int axes[AXES];  // -32767 to 32767
    int way;         // of the direction pad in degrees, or -1
};

bool Read(UINT id, Reading* reading) {
    JOYINFOEX info = {};
    info.dwSize = sizeof(info);
    info.dwFlags = JOY_RETURNALL;
    if (joyGetPosEx(id, &info) != JOYERR_NOERROR) {
        return false;
    }
    reading->buttons = info.dwButtons;
    const DWORD axes[AXES] = {info.dwXpos, info.dwYpos, info.dwZpos, info.dwRpos, info.dwUpos, info.dwVpos};
    for (int i = 0; i < AXES; i++) {
        const int value = static_cast<int>(axes[i]) - 32768;
        reading->axes[i] = value < -32767 ? -32767 : value;
    }
    reading->way = info.dwPOV > 35999 ? -1 : static_cast<int>(info.dwPOV / 100);
    return true;
}

uint32_t GetDevice(UINT id) {
    JOYCAPSW caps = {};
    return joyGetDevCapsW(id, &caps, sizeof(caps)) == JOYERR_NOERROR ? static_cast<uint32_t>(caps.wMid) << 16 | caps.wPid : 0;
}

/** How far the input is pressed, 0 to 32767. */
int GetValue(const Reading& reading, int input) {
    if (input >= Joystick_Pad && input < Joystick_End) {
        const int apart = reading.way < 0 ? 180 : abs((reading.way - (input - Joystick_Pad) * 90 + 540) % 360 - 180);
        return apart < 60 ? STICK_MAX : 0;
    }
    if (input >= Joystick_Axis && input < Joystick_Pad) {
        const int value = reading.axes[(input - Joystick_Axis) / 2] * ((input - Joystick_Axis) % 2 == 0 ? 1 : -1);
        return value > 0 ? value : 0;
    }
    return input >= Joystick_Button && input < Joystick_Axis && (reading.buttons >> (input - Joystick_Button) & 1) != 0 ? STICK_MAX : 0;
}

struct Candidate {
    UINT id;
    Reading rest;  // when the search began: a trigger rests at one end of its way
};

/** Reads the controller the player has set up. False: it is not there. */
inline bool Read(Pad* pad) {
    static int s_Id = -1;
    static uint32_t s_Device = 0;
    static int s_UntilSearch = 0;
    const Controls controls = GetControls();
    if (controls.ownDevice != s_Device) {
        s_Device = controls.ownDevice;
        s_Id = -1;
        s_UntilSearch = 0;
    }
    if (s_Device == 0) {
        return false;
    }
    Reading reading;
    if (s_Id < 0) {
        if (s_UntilSearch-- > 0) {
            return false;
        }
        s_UntilSearch = 250;
        for (UINT id = 0; id < joyGetNumDevs() && s_Id < 0; id++) {
            s_Id = Read(id, &reading) && GetDevice(id) == s_Device ? static_cast<int>(id) : -1;
        }
        if (s_Id < 0) {
            return false;
        }
    }
    if (!Read(static_cast<UINT>(s_Id), &reading)) {
        s_Id = -1;
        return false;
    }
    for (int i = 0; i < BUTTON_COUNT; i++) {
        pad->buttons |= GetValue(reading, controls.own[i]) > STICK_MAX / 2 ? 1u << i : 0;
    }
    const auto stick = [&](int less, int more, int32_t* raw) {
        *raw = GetValue(reading, controls.own[more]) - GetValue(reading, controls.own[less]);
        return FromStick(*raw, 5000);
    };
    pad->leftX = stick(Control_StickLeft, Control_StickRight, &pad->raw[0]);
    pad->leftY = stick(Control_StickDown, Control_StickUp, &pad->raw[1]);
    pad->rightX = stick(Control_RightStickLeft, Control_RightStickRight, &pad->raw[2]);
    pad->rightY = stick(Control_RightStickDown, Control_RightStickUp, &pad->raw[3]);
    return true;
}

/** Looks for the next press while a controller is being set up. */
inline void Capture() {
    static bool s_WasCapturing = false;
    static std::vector<Candidate> s_Candidates;
    const bool isCapturing = IsCapturing();
    if (isCapturing && !s_WasCapturing) {
        s_Candidates.clear();
        for (UINT id = 0; id < joyGetNumDevs(); id++) {
            Candidate candidate = {id, {}};
            if (Read(id, &candidate.rest)) {
                s_Candidates.push_back(candidate);
            }
        }
    }
    s_WasCapturing = isCapturing;
    if (!isCapturing) {
        return;
    }
    for (Candidate& candidate : s_Candidates) {
        Reading now;
        if (!Read(candidate.id, &now)) {
            continue;
        }
        for (int input = Joystick_Button; input < Joystick_End; input++) {
            const bool isAxis = input >= Joystick_Axis && input < Joystick_Pad;
            const int rest = GetValue(candidate.rest, input), value = GetValue(now, input);
            // What was held when the search began doesn't count, and it has to be let go first.
            if (value > (isAxis ? 24000 : 0) && value - rest > (isAxis ? 16000 : 0)) {
                SetCaptured(input, GetDevice(candidate.id));
                return;
            }
        }
        candidate.rest.buttons &= now.buttons;
        candidate.rest.way = now.way < 0 ? -1 : candidate.rest.way;
    }
}

}  // namespace joystick
}  // namespace host
}  // namespace pce
