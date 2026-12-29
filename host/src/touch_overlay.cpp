#if defined(_WIN32)
#undef _WIN32_WINNT
#undef WINVER
#define _WIN32_WINNT 0x0a00
#define WINVER 0x0a00
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#endif
#include "touch_overlay.h"

#include <initializer_list>

#include "pce/touch.h"

#if defined(_WIN32)

namespace pce {
namespace host {
namespace {

typedef BOOL(WINAPI* GetPointerKind)(UINT32, POINTER_INPUT_TYPE*);
typedef BOOL(WINAPI* SetFeedback)(HWND, FEEDBACK_TYPE, DWORD, UINT32, const void*);

/** Windows before 8 lacks these, so they are looked for. */
template <class Function>
Function FindFunction(const char* name) {
    return reinterpret_cast<Function>(reinterpret_cast<void*>(GetProcAddress(GetModuleHandleW(L"user32.dll"), name)));
}

bool IsTouch(UINT32 id) {
    static const GetPointerKind s_Get = FindFunction<GetPointerKind>("GetPointerType");
    POINTER_INPUT_TYPE kind;
    return s_Get != nullptr && s_Get(id, &kind) && kind == PT_TOUCH;
}

/** Windows' own rings under the fingers would lie over the controls. */
void HideRings(HWND window) {
    static bool s_IsDone = false;
    if (s_IsDone) {
        return;
    }
    s_IsDone = true;
    if (const SetFeedback set = FindFunction<SetFeedback>("SetWindowFeedbackSetting")) {
        const BOOL isOn = FALSE;
        for (FEEDBACK_TYPE kind : {FEEDBACK_TOUCH_CONTACTVISUALIZATION, FEEDBACK_TOUCH_PRESSANDHOLD}) {
            set(window, kind, 0, sizeof(isOn), &isOn);
        }
    }
}

const int MOST_FINGERS = 10;
UINT32 s_Ids[MOST_FINGERS];  // of the fingers that are down and told of
int s_Count = 0;

int FindId(UINT32 id) {
    for (int i = 0; i < s_Count; i++) {
        if (s_Ids[i] == id) {
            return i;
        }
    }
    return -1;
}

}  // namespace

bool OnTouchMessage(HWND window, UINT message, WPARAM w, LPARAM l) {
    input::TouchFinger finger;
    switch (message) {
    case WM_KILLFOCUS:
        s_Count = 0;
        finger.kind = input::TouchFinger::AllLost;
        input::PushTouchFinger(finger);
        return false;
    case WM_POINTERDOWN: finger.kind = input::TouchFinger::Down; break;
    case WM_POINTERUPDATE: finger.kind = input::TouchFinger::Move; break;
    case WM_POINTERUP: finger.kind = input::TouchFinger::Up; break;
    case WM_POINTERCAPTURECHANGED: finger.kind = input::TouchFinger::Lost; break;
    default: return false;
    }
    const UINT32 id = GET_POINTERID_WPARAM(w);
    int at = FindId(id);
    if (finger.kind == input::TouchFinger::Down) {
        // Without the controls Windows makes the mouse of a finger, as in any program.
        if (at < 0 && (!input::AreTouchControlsOn() || s_Count >= MOST_FINGERS || !IsTouch(id))) {
            return false;
        }
        HideRings(window);
        if (at < 0) {
            s_Ids[s_Count++] = id;
        }
    } else if (at < 0) {
        return false;
    } else if (finger.kind != input::TouchFinger::Move) {
        s_Ids[at] = s_Ids[--s_Count];
    }
    RECT area;
    GetClientRect(window, &area);
    POINT place = {static_cast<short>(LOWORD(l)), static_cast<short>(HIWORD(l))};
    ScreenToClient(window, &place);
    finger.id = id;
    finger.x = area.right > 0 ? static_cast<float>(place.x) / static_cast<float>(area.right) : 0.0f;
    finger.y = area.bottom > 0 ? static_cast<float>(place.y) / static_cast<float>(area.bottom) : 0.0f;
    input::PushTouchFinger(finger);
    return true;
}

}  // namespace host
}  // namespace pce

#elif defined(PCE_USE_SDL3)

namespace pce {
namespace host {

void OnTouchFingerEvent(const SDL_Event& event) {
    input::TouchFinger finger;
    switch (event.type) {
    case SDL_EVENT_FINGER_DOWN: finger.kind = input::TouchFinger::Down; break;
    case SDL_EVENT_FINGER_MOTION: finger.kind = input::TouchFinger::Move; break;
    case SDL_EVENT_FINGER_UP: finger.kind = input::TouchFinger::Up; break;
    default: finger.kind = input::TouchFinger::Lost; break;
    }
    finger.id = event.tfinger.fingerID;
    finger.x = event.tfinger.x;
    finger.y = event.tfinger.y;
    input::PushTouchFinger(finger);
}

void ResetTouchState() {
    input::TouchFinger finger;
    finger.kind = input::TouchFinger::AllLost;
    input::PushTouchFinger(finger);
}

}  // namespace host
}  // namespace pce

#endif
