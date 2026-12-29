// The mouse of the window (pce/mouse.h). Only for window.cpp, whose thread calls it.
#pragma once
#include <windows.h>

#include <algorithm>

#include "pce/mouse.h"
#include "pce/window.h"

namespace pce {
namespace gfx {

const UINT_PTR MOUSE_TIMER = 2;

class WindowMouse {
public:
    /** True: the message was the mouse's and is done with. */
    bool OnMessage(HWND window, UINT message, WPARAM w, LPARAM l) {
        switch (message) {
        case WM_CREATE: SetTimer(window, MOUSE_TIMER, 30, nullptr); return false;
        case WM_TIMER:
            if (w != MOUSE_TIMER) {
                return false;
            }
            Hold(window, input::IsMouseHeld() && GetForegroundWindow() == window);
            return true;
        case WM_KILLFOCUS: Hold(window, false); return false;
        case WM_INPUT: OnRawInput(reinterpret_cast<HRAWINPUT>(l)); return false;  // Windows wants to see it too
        case WM_MOUSEMOVE:
            if (!m_IsHeld) {
                OnMove(window, static_cast<short>(LOWORD(l)), static_cast<short>(HIWORD(l)));
            }
            return false;
        case WM_MOUSELEAVE: input::MouseMoved(0.0f, 0.0f, false); return false;
        case WM_LBUTTONDOWN: input::MouseClicked(input::Mouse_Left); return false;
        case WM_RBUTTONDOWN: input::MouseClicked(input::Mouse_Right); return false;
        case WM_MBUTTONDOWN: input::MouseClicked(input::Mouse_Middle); return false;
        case WM_MOUSEWHEEL: {
            // Fine wheels send parts of a notch.
            m_Wheel += static_cast<short>(HIWORD(w));
            const int notches = m_Wheel / WHEEL_DELTA;
            m_Wheel -= notches * WHEEL_DELTA;
            input::MouseWheel(notches);
            return true;
        }
        }
        return false;
    }

private:
    void Hold(HWND window, bool isHeld) {
        if (isHeld) {
            // Again each time: the window may have moved, and other programs may let the pointer out.
            RECT area;
            GetClientRect(window, &area);
            MapWindowPoints(window, nullptr, reinterpret_cast<POINT*>(&area), 2);
            ClipCursor(&area);
        }
        if (isHeld == m_IsHeld) {
            return;
        }
        m_IsHeld = isHeld;
        const RAWINPUTDEVICE device = {1, 2, isHeld ? 0u : static_cast<DWORD>(RIDEV_REMOVE), isHeld ? window : nullptr};  // a mouse
        RegisterRawInputDevices(&device, 1, sizeof(device));
        ShowCursor(isHeld ? FALSE : TRUE);
        if (!isHeld) {
            ClipCursor(nullptr);
        }
    }

    void OnRawInput(HRAWINPUT handle) {
        RAWINPUT raw;
        UINT size = sizeof(raw);
        if (GetRawInputData(handle, RID_INPUT, &raw, &size, sizeof(RAWINPUTHEADER)) == static_cast<UINT>(-1) ||
            raw.header.dwType != RIM_TYPEMOUSE || (raw.data.mouse.usFlags & MOUSE_MOVE_ABSOLUTE) != 0) {
            return;
        }
        input::MousePushed(raw.data.mouse.lLastX, raw.data.mouse.lLastY);
    }

    void OnMove(HWND window, int x, int y) {
        TRACKMOUSEEVENT track = {sizeof(track), TME_LEAVE, window, 0};
        TrackMouseEvent(&track);
        RECT area;
        GetClientRect(window, &area);
        float atX, atY;
        if (!GetPlaceInPicture(static_cast<float>(area.right), static_cast<float>(area.bottom), static_cast<float>(x), static_cast<float>(y), &atX, &atY)) {
            return;
        }
        input::MouseMoved(atX, atY, atX >= -1.0f && atX <= 1.0f && atY >= -1.0f && atY <= 1.0f);
    }

    bool m_IsHeld = false;
    int m_Wheel = 0;
};

}  // namespace gfx
}  // namespace pce
