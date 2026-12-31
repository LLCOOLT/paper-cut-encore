// The host's window on Windows (declared in pce/gfx.h). It lives on a thread of its own, so it answers while the game
// is busy, loads or waits for the display.

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <algorithm>
#include <atomic>
#include <condition_variable>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

#include "pce/controls.h"
#include "pce/gfx.h"
#include "pce/window.h"
#include "pce/typing.h"
#include "window.h"

namespace pce {
namespace gfx {
namespace {

std::atomic<float> s_AreaTop{0.0f}, s_AreaHeight{1.0f};
[[maybe_unused]] std::atomic<int> s_StartScreen{-1};  // -1: nobody said, the last window's

}  // namespace

void SetPictureArea(float top, float height) {
    const float from = std::clamp(top, 0.0f, 0.9f);
    s_AreaTop = from;
    s_AreaHeight = std::clamp(height, 0.1f, 1.0f - from);
}

void GetPictureArea(float* top, float* height) {
    *top = s_AreaTop;
    *height = s_AreaHeight;
}

bool GetPlaceInPicture(float width, float height, float x, float y, float* atX, float* atY) {
    const float areaHeight = height * s_AreaHeight;
    const float scale = std::min(width / 16.0f, areaHeight / 9.0f);
    if (!(scale > 0.0f)) {
        return false;
    }
    *atX = (x - width * 0.5f) / (scale * 8.0f);
    *atY = (height * s_AreaTop + areaHeight * 0.5f - y) / (scale * 4.5f);
    return true;
}

}  // namespace gfx

namespace host {

void StartOnScreen(int number) { gfx::s_StartScreen = number; }

}  // namespace host
}  // namespace pce

#if defined(_WIN32)
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <shellapi.h>

#include "touch_overlay.h"
#include "window_mouse.h"
#include "pce/touch.h"

// pce/system.h, whose console headers do not go together with windows.h.
namespace pce {
void RequestExit();
bool WaitForExitRequestHandled(int milliseconds);
}  // namespace pce

namespace pce {
namespace gfx {
namespace {

const UINT MESSAGE_CLOSE = WM_APP + 1, MESSAGE_ASK = WM_APP + 2, MESSAGE_CONFIRM = WM_APP + 3;
const UINT MESSAGE_SETTINGS = WM_APP + 4, MESSAGE_RESIZE = WM_APP + 5, MESSAGE_CENTER = WM_APP + 6, MESSAGE_TOGGLE = WM_APP + 7;
const UINT_PTR EXIT_TIMER = 1;

std::mutex s_Mutex;
std::condition_variable s_Changed;
HWND s_Window = nullptr;
bool s_IsStarted = false;  // the thread has made the window, or could not
std::thread s_Thread;
std::atomic<bool> s_IsClosing{false};  // the player has closed it
bool s_StartsFullScreen = false;      // set before the thread starts
WINDOWPLACEMENT s_Placement = {sizeof(WINDOWPLACEMENT)};  // from before full screen; only the window's thread uses it
WindowSettings s_Settings;            // s_Mutex; the mode is that of the next line
std::atomic<int> s_Mode{WINDOW_FRAMED};
std::atomic<int> s_FullScreenMode{WINDOW_BORDERLESS};  // which of the two Alt+Enter and F11 go to: the last one there was
std::atomic<bool> s_IsLaunchersMode{false};  // the launcher asked for full screen: that is for this time only
std::wstring s_PlaceFile;             // set before the thread starts; empty: the place is not kept

std::wstring Wide(const std::string& text) {
    std::wstring wide(MultiByteToWideChar(CP_UTF8, 0, text.c_str(), -1, nullptr, 0), L'\0');
    MultiByteToWideChar(CP_UTF8, 0, text.c_str(), -1, &wide[0], static_cast<int>(wide.size()));
    return wide;
}

WindowSettings GetSettings() {
    std::lock_guard<std::mutex> lock(s_Mutex);
    return s_Settings;
}

/** A window without a frame over the whole display, or back to the one with a frame. */
void SetFrame(HWND window, bool hasFrame) {
    const LONG_PTR style = GetWindowLongPtrW(window, GWL_STYLE);
    if (((style & WS_OVERLAPPEDWINDOW) != 0) == hasFrame) {
        return;
    }
    if (!hasFrame) {
        MONITORINFO monitor = {sizeof(MONITORINFO)};
        GetWindowPlacement(window, &s_Placement);
        GetMonitorInfoW(MonitorFromWindow(window, MONITOR_DEFAULTTONEAREST), &monitor);
        const RECT& r = monitor.rcMonitor;
        SetWindowLongPtrW(window, GWL_STYLE, style & ~static_cast<LONG_PTR>(WS_OVERLAPPEDWINDOW));
        SetWindowPos(window, HWND_TOP, r.left, r.top, r.right - r.left, r.bottom - r.top, SWP_NOOWNERZORDER | SWP_FRAMECHANGED);
    } else {
        SetWindowLongPtrW(window, GWL_STYLE, style | WS_OVERLAPPEDWINDOW);
        SetWindowPlacement(window, &s_Placement);
        SetWindowPos(window, nullptr, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOZORDER | SWP_NOOWNERZORDER | SWP_FRAMECHANGED);
    }
}

/** The displays in the order of the system's numbers for them. */
std::vector<MONITORINFOEXW> GetScreens() {
    std::vector<MONITORINFOEXW> screens;
    EnumDisplayMonitors(nullptr, nullptr, [](HMONITOR monitor, HDC, LPRECT, LPARAM list) -> BOOL {
        MONITORINFOEXW info = {};
        info.cbSize = sizeof(info);
        if (GetMonitorInfoW(monitor, &info)) {
            reinterpret_cast<std::vector<MONITORINFOEXW>*>(list)->push_back(info);
        }
        return TRUE;
    }, reinterpret_cast<LPARAM>(&screens));
    const auto number = [](const MONITORINFOEXW& screen) { return _wtoi(screen.szDevice + wcscspn(screen.szDevice, L"0123456789")); };
    std::sort(screens.begin(), screens.end(), [&](const MONITORINFOEXW& a, const MONITORINFOEXW& b) { return number(a) < number(b); });
    return screens;
}

/** Puts a window with a frame in the middle of `area`, `width` by `height` with its frame. */
void PutInMiddle(HWND window, const RECT& area, int width, int height) {
    SetWindowPos(window, nullptr, (area.left + area.right - width) / 2, (area.top + area.bottom - height) / 2, width, height,
                 SWP_NOZORDER | SWP_NOOWNERZORDER | SWP_NOACTIVATE);
}

RECT GetWorkArea(HWND window) {
    MONITORINFO monitor = {sizeof(MONITORINFO)};
    GetMonitorInfoW(MonitorFromWindow(window, MONITOR_DEFAULTTONEAREST), &monitor);
    return monitor.rcWork;
}

/** Moves a new window to the screen that it is to open on, if it isn't there. */
void MoveToScreen(HWND window, int number) {
    const std::vector<MONITORINFOEXW> screens = GetScreens();
    if (number < 1 || number > static_cast<int>(screens.size())) {
        return;  // where it was; also when that screen isn't connected now
    }
    MONITORINFO now = {sizeof(MONITORINFO)};
    GetMonitorInfoW(MonitorFromWindow(window, MONITOR_DEFAULTTONEAREST), &now);
    const RECT& area = screens[number - 1].rcWork;
    if (EqualRect(&now.rcWork, &area)) {
        return;
    }
    const bool isMaximized = IsZoomed(window) != FALSE;
    if (isMaximized) {
        ShowWindow(window, SW_RESTORE);
    }
    RECT r;
    GetWindowRect(window, &r);
    PutInMiddle(window, area, std::min(r.right - r.left, area.right - area.left), std::min(r.bottom - r.top, area.bottom - area.top));
    if (isMaximized) {
        ShowWindow(window, SW_MAXIMIZE);
    }
}

/** Writes down where the window is and its settings, for the next start; in full screen, where it was before. */
void SavePlace(HWND window) {
    WINDOWPLACEMENT placement = s_Placement;
    if ((GetWindowLongPtrW(window, GWL_STYLE) & WS_OVERLAPPEDWINDOW) != 0) {
        GetWindowPlacement(window, &placement);
    }
    const RECT& r = placement.rcNormalPosition;
    FILE* file = s_PlaceFile.empty() || r.right <= r.left ? nullptr : _wfopen(s_PlaceFile.c_str(), L"w");
    if (file == nullptr) {
        return;
    }
    // A window closed while minimized opens as it was before that.
    const bool isMaximized = placement.showCmd == SW_SHOWMAXIMIZED ||
                             (placement.showCmd == SW_SHOWMINIMIZED && (placement.flags & WPF_RESTORETOMAXIMIZED) != 0);
    fprintf(file, "%ld %ld %ld %ld %d\n", r.left, r.top, r.right - r.left, r.bottom - r.top, isMaximized ? 1 : 0);
    const WindowSettings settings = GetSettings();
    fprintf(file, "%d %d %d %d %d\n", s_IsLaunchersMode ? static_cast<int>(WINDOW_FRAMED) : s_Mode.load(), s_FullScreenMode.load(), settings.screen, settings.isRemembered ? 1 : 0, settings.isOnTop ? 1 : 0);
    fclose(file);
}

/** Alt+Enter, and the player's own key for it. */
void ToggleFullScreen(HWND window) {
    const bool isFramed = s_Mode == WINDOW_FRAMED;
    s_IsLaunchersMode = false;
    SetFrame(window, !isFramed);
    s_Mode = isFramed ? s_FullScreenMode.load() : static_cast<int>(WINDOW_FRAMED);
    WindowResized();  // the swap chain has to be told, also where the size stays
    SavePlace(window);
}

void ApplySettings(HWND window) {
    SetFrame(window, s_Mode == WINDOW_FRAMED);
    SetWindowPos(window, GetSettings().isOnTop ? HWND_TOPMOST : HWND_NOTOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
    WindowResized();
    SavePlace(window);
}

/** What the last window kept, before the new one is made. A file of an older version has no settings. */
void ReadSettings() {
    FILE* file = s_PlaceFile.empty() ? nullptr : _wfopen(s_PlaceFile.c_str(), L"r");
    if (file == nullptr) {
        return;
    }
    int mode, fullScreenMode, screen, isRemembered, isOnTop;
    const bool isRead = fscanf(file, "%*d %*d %*d %*d %*d %d %d %d %d %d", &mode, &fullScreenMode, &screen, &isRemembered, &isOnTop) == 5;
    fclose(file);
    if (!isRead) {
        return;
    }
    s_FullScreenMode = fullScreenMode == WINDOW_FULL_SCREEN ? WINDOW_FULL_SCREEN : WINDOW_BORDERLESS;
    s_Mode = mode == WINDOW_FRAMED ? static_cast<int>(WINDOW_FRAMED) : s_FullScreenMode.load();
    std::lock_guard<std::mutex> lock(s_Mutex);
    s_Settings.screen = screen;
    s_Settings.isRemembered = isRemembered != 0;
    s_Settings.isOnTop = isOnTop != 0;
}

/** Makes the picture's part this large. */
void Resize(HWND window, int width, int height) {
    if (s_Mode != WINDOW_FRAMED) {
        s_IsLaunchersMode = false;
        s_Mode = WINDOW_FRAMED;
        ApplySettings(window);
    }
    if (IsZoomed(window)) {
        ShowWindow(window, SW_RESTORE);
    }
    RECT outer, inner;
    GetWindowRect(window, &outer);
    GetClientRect(window, &inner);
    const int frameWidth = (outer.right - outer.left) - inner.right, frameHeight = (outer.bottom - outer.top) - inner.bottom;
    const RECT area = GetWorkArea(window);
    const double share = std::min({1.0, static_cast<double>(area.right - area.left - frameWidth) / width,
                                   static_cast<double>(area.bottom - area.top - frameHeight) / height});
    PutInMiddle(window, area, static_cast<int>(width * share) + frameWidth, static_cast<int>(height * share) + frameHeight);
    SavePlace(window);
}

void Center(HWND window) {
    if (s_Mode != WINDOW_FRAMED || IsZoomed(window)) {
        return;
    }
    RECT r;
    GetWindowRect(window, &r);
    PutInMiddle(window, GetWorkArea(window), r.right - r.left, r.bottom - r.top);
    SavePlace(window);
}

/** Puts a new window where the last one was. False: nothing is kept, or no display is there any more. */
bool RestorePlace(HWND window) {
    FILE* file = s_PlaceFile.empty() ? nullptr : _wfopen(s_PlaceFile.c_str(), L"r");
    if (file == nullptr) {
        return false;
    }
    long left, top, width, height;
    int isMaximized;
    const bool isRead = fscanf(file, "%ld %ld %ld %ld %d", &left, &top, &width, &height, &isMaximized) == 5;
    fclose(file);
    if (!isRead || width < 160 || height < 90 || width > 32767 || height > 32767 || labs(left) > 100000 || labs(top) > 100000) {
        return false;
    }
    // The title bar has to be on a display, or the window could not be moved.
    const RECT bar = {left + 40, top, left + width - 40, top + 30};
    if (MonitorFromRect(&bar, MONITOR_DEFAULTTONULL) == nullptr) {
        return false;
    }
    WINDOWPLACEMENT placement = {sizeof(WINDOWPLACEMENT)};
    placement.rcNormalPosition = {left, top, left + width, top + height};
    placement.showCmd = isMaximized != 0 ? SW_SHOWMAXIMIZED : SW_SHOWNORMAL;
    return SetWindowPlacement(window, &placement) != FALSE;
}

std::string Narrow(const std::wstring& text) {
    std::string narrow(WideCharToMultiByte(CP_UTF8, 0, text.c_str(), -1, nullptr, 0, nullptr, nullptr), '\0');
    WideCharToMultiByte(CP_UTF8, 0, text.c_str(), -1, &narrow[0], static_cast<int>(narrow.size()), nullptr, nullptr);
    narrow.resize(strlen(narrow.c_str()));
    return narrow;
}

struct TextQuestion {
    std::wstring title, text;
    int maxLength;
};

const int ID_TEXT = 100;

INT_PTR CALLBACK OnTextDialog(HWND dialog, UINT message, WPARAM w, LPARAM l) {
    switch (message) {
    case WM_INITDIALOG: {
        TextQuestion* question = reinterpret_cast<TextQuestion*>(l);
        SetWindowLongPtrW(dialog, GWLP_USERDATA, l);
        SetWindowTextW(dialog, question->title.c_str());
        SendDlgItemMessageW(dialog, ID_TEXT, EM_SETLIMITTEXT, question->maxLength, 0);
        SetDlgItemTextW(dialog, ID_TEXT, question->text.c_str());
        return TRUE;  // the first control, the text, has the focus
    }
    case WM_COMMAND:
        if (LOWORD(w) == IDOK) {
            TextQuestion* question = reinterpret_cast<TextQuestion*>(GetWindowLongPtrW(dialog, GWLP_USERDATA));
            std::vector<wchar_t> text(question->maxLength + 2);
            GetDlgItemTextW(dialog, ID_TEXT, text.data(), static_cast<int>(text.size()));
            question->text = text.data();
            EndDialog(dialog, 1);
            return TRUE;
        }
        if (LOWORD(w) == IDCANCEL) {
            EndDialog(dialog, 0);
            return TRUE;
        }
        break;
    }
    return FALSE;
}

/** A dialog's description in memory, as a resource file would hold it: 16-bit words. */
class DialogTemplate {
public:
    DialogTemplate(int width, int height, int controls) {
        AddLong(DS_CENTER | DS_MODALFRAME | DS_SHELLFONT | WS_POPUP | WS_CAPTION | WS_SYSMENU);
        AddLong(0);
        Add({static_cast<WORD>(controls), 0, 0, static_cast<WORD>(width), static_cast<WORD>(height), 0, 0, 0, 10});
        AddText(L"MS Shell Dlg");
    }
    void AddControl(WORD type, DWORD style, int x, int y, int width, int height, int id, const wchar_t* text) {
        m_Words.resize((m_Words.size() + 1) & ~size_t(1));  // each begins at a multiple of 4 bytes
        AddLong(WS_CHILD | WS_VISIBLE | WS_TABSTOP | style);
        AddLong(0);
        Add({static_cast<WORD>(x), static_cast<WORD>(y), static_cast<WORD>(width), static_cast<WORD>(height),
             static_cast<WORD>(id), 0xffff, type});
        AddText(text);
        Add({0});
    }
    const DLGTEMPLATE* Get() const { return reinterpret_cast<const DLGTEMPLATE*>(m_Words.data()); }

private:
    void Add(std::initializer_list<WORD> words) { m_Words.insert(m_Words.end(), words); }
    void AddLong(DWORD value) { Add({LOWORD(value), HIWORD(value)}); }
    void AddText(const wchar_t* text) { m_Words.insert(m_Words.end(), text, text + wcslen(text) + 1); }

    std::vector<WORD> m_Words;
};

LRESULT AskInDialog(HWND window, TextQuestion* question) {
    const WORD BUTTON = 0x80, EDIT = 0x81;
    DialogTemplate dialog(180, 46, 3);
    dialog.AddControl(EDIT, WS_BORDER | ES_AUTOHSCROLL, 7, 7, 166, 13, ID_TEXT, L"");
    dialog.AddControl(BUTTON, BS_DEFPUSHBUTTON, 69, 26, 50, 14, IDOK, L"OK");
    dialog.AddControl(BUTTON, BS_PUSHBUTTON, 123, 26, 50, 14, IDCANCEL, L"Cancel");
    return DialogBoxIndirectParamW(GetModuleHandleW(nullptr), dialog.Get(), window, OnTextDialog,
                                   reinterpret_cast<LPARAM>(question)) == 1;
}

void EndProcess() {
    fflush(nullptr);
    _exit(0);  // no destructors: the game's threads are still there
}

std::atomic<void (*)(const char* path)> s_Drop{nullptr};  // files dropped on the window

LRESULT CALLBACK OnMessage(HWND window, UINT message, WPARAM w, LPARAM l) {
    static WindowMouse s_Mouse;
    if (host::OnTouchMessage(window, message, w, l)) {
        return 0;
    }
    if (s_Mouse.OnMessage(window, message, w, l)) {
        return 0;
    }
    switch (message) {
    case WM_EXITSIZEMOVE: SavePlace(window); return 0;
    case WM_DROPFILES: {
        const HDROP drop = reinterpret_cast<HDROP>(w);
        for (UINT i = 0, count = DragQueryFileW(drop, 0xffffffff, nullptr, 0); i < count; i++) {
            std::wstring path(DragQueryFileW(drop, i, nullptr, 0) + 1, L'\0');
            path.resize(DragQueryFileW(drop, i, &path[0], static_cast<UINT>(path.size())));
            if (void (*const take)(const char*) = s_Drop.load()) {
                take(Narrow(path.c_str()).c_str());
            }
        }
        DragFinish(drop);
        return 0;
    }
    case WM_CLOSE:
        SavePlace(window);
        if (s_IsClosing) {
            EndProcess();  // closed a second time: the player does not want to wait
        }
        // The game saves first. Its main loop never returns, so the process is ended here.
        s_IsClosing = true;
        RequestExit();
        SetTimer(window, EXIT_TIMER, 30, nullptr);
        return 0;
    case WM_TIMER:
        if (w == EXIT_TIMER && WaitForExitRequestHandled(0)) {
            EndProcess();
        }
        return 0;
    case MESSAGE_CLOSE: DestroyWindow(window); return 0;
    case MESSAGE_ASK: return AskInDialog(window, reinterpret_cast<TextQuestion*>(l));
    case MESSAGE_CONFIRM:
        return MessageBoxW(window, reinterpret_cast<const wchar_t*>(l), L"Paper Cut Encore", MB_OKCANCEL) == IDOK;
    case MESSAGE_SETTINGS: ApplySettings(window); return 0;
    case MESSAGE_RESIZE: Resize(window, static_cast<int>(w), static_cast<int>(l)); return 0;
    case MESSAGE_CENTER: Center(window); return 0;
    case MESSAGE_TOGGLE: ToggleFullScreen(window); return 0;
    case WM_DESTROY: PostQuitMessage(0); return 0;
    case WM_SIZE: WindowResized(); return 0;
    case WM_ERASEBKGND: return 1;  // the pictures cover everything
    case WM_KEYDOWN:
    case WM_SYSKEYDOWN:  // F10 comes as one, and Enter with Alt
        // The other keys are the player's to choose (features/paper_cut/bindings.cpp).
        if (w == VK_RETURN && message == WM_SYSKEYDOWN) {
            if ((l & 1 << 30) == 0) {
                ToggleFullScreen(window);
            }
            return 0;
        }
        if (w == VK_F10) {
            return 0;  // Windows would look for the window's menu bar and hold the game
        }
        break;
    case WM_CHAR: {
        // (a letter beyond the first 65536 comes as two)
        static wchar_t s_First = 0;
        const wchar_t letter = static_cast<wchar_t>(w);
        if (IS_HIGH_SURROGATE(letter)) {
            s_First = letter;
        } else if (letter >= 0x20 && letter != 0x7f) {
            const wchar_t both[2] = {s_First, letter};
            const bool isPair = IS_LOW_SURROGATE(letter);
            char text[8] = "";
            WideCharToMultiByte(CP_UTF8, 0, isPair ? both : &letter, isPair ? 2 : 1, text, sizeof(text) - 1, nullptr, nullptr);
            input::TypeText(text);
        }
        return 0;
    }
    case WM_SYSCHAR:
        if (w == VK_RETURN) {
            return 0;  // no beep
        }
        break;
    }
    return DefWindowProcW(window, message, w, l);
}

void Run(std::string title, int width, int height) {
    // Sizes in real pixels. Windows before 10 (1703) lacks the function and enlarges the picture instead.
    typedef BOOL(WINAPI * SetAwareness)(HANDLE);
    if (auto set = reinterpret_cast<SetAwareness>(
            reinterpret_cast<void*>(GetProcAddress(GetModuleHandleW(L"user32.dll"), "SetProcessDpiAwarenessContext")))) {
        set(reinterpret_cast<HANDLE>(static_cast<intptr_t>(-4)));  // for each monitor, version 2
    }
    WNDCLASSW type = {};
    type.lpfnWndProc = OnMessage;
    type.hInstance = GetModuleHandleW(nullptr);
    type.hCursor = LoadCursorW(nullptr, reinterpret_cast<LPCWSTR>(IDC_ARROW));
    type.hbrBackground = static_cast<HBRUSH>(GetStockObject(BLACK_BRUSH));
    type.hIcon = LoadIconW(type.hInstance, MAKEINTRESOURCEW(1));  // (port/windows/paper-cut-encore.rc)
    type.lpszClassName = L"PaperCutEncore";
    RegisterClassW(&type);
    ReadSettings();
    if (s_StartScreen >= 0) {
        std::lock_guard<std::mutex> lock(s_Mutex);
        s_Settings.screen = s_StartScreen;
    }
    RECT area = {0, 0, width, height};
    AdjustWindowRect(&area, WS_OVERLAPPEDWINDOW, FALSE);
    HWND window = CreateWindowExW(0, type.lpszClassName, Wide(title).c_str(), WS_OVERLAPPEDWINDOW, CW_USEDEFAULT, CW_USEDEFAULT,
                                  area.right - area.left, area.bottom - area.top, nullptr, nullptr, type.hInstance, nullptr);
    if (window != nullptr) {
        DragAcceptFiles(window, TRUE);
        const WindowSettings settings = GetSettings();
        if (!settings.isRemembered || !RestorePlace(window)) {
            ShowWindow(window, SW_SHOW);
        }
        MoveToScreen(window, settings.screen);
        if (s_StartsFullScreen && s_Mode == WINDOW_FRAMED) {
            s_Mode = s_FullScreenMode.load();
            s_IsLaunchersMode = true;
        }
        SetFrame(window, s_Mode == WINDOW_FRAMED);
        if (settings.isOnTop) {
            SetWindowPos(window, HWND_TOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
        }
        SetWindow(window);
    }
    {
        std::lock_guard<std::mutex> lock(s_Mutex);
        s_Window = window;
        s_IsStarted = true;
    }
    s_Changed.notify_all();
    MSG message;
    while (window != nullptr && GetMessageW(&message, nullptr, 0, 0) > 0) {
        TranslateMessage(&message);
        DispatchMessageW(&message);
    }
}

}  // namespace

bool OpenWindow(const std::string& title, int width, int height) {
    std::unique_lock<std::mutex> lock(s_Mutex);
    if (s_Window != nullptr) {
        return true;
    }
    if (s_Thread.joinable()) {
        s_Thread.join();  // one that could not make a window has ended
    }
    s_IsStarted = false;
    s_Thread = std::thread(Run, title, width, height);
    s_Changed.wait(lock, [] { return s_IsStarted; });
    return s_Window != nullptr;
}

void CloseWindow() {
    HWND window;
    {
        std::lock_guard<std::mutex> lock(s_Mutex);
        window = s_Window;
        s_Window = nullptr;
    }
    if (window == nullptr) {
        return;
    }
    ::PostMessageW(window, MESSAGE_CLOSE, 0, 0);
    s_Thread.join();
    SetWindow(nullptr);
}

static HWND GetWindowNow() {
    std::lock_guard<std::mutex> lock(s_Mutex);
    return s_Window;
}

// --- pce/window.h ---

void SetWindowSettings(const WindowSettings& settings) {
    {
        std::lock_guard<std::mutex> lock(s_Mutex);
        s_Settings = settings;
    }
    if (settings.mode != WINDOW_FRAMED) {
        s_FullScreenMode = settings.mode;
    }
    if (s_Mode.exchange(settings.mode) != settings.mode) {
        s_IsLaunchersMode = false;
    }
    if (HWND window = GetWindowNow()) {
        ::PostMessageW(window, MESSAGE_SETTINGS, 0, 0);
    }
}

WindowMode GetWindowMode() { return static_cast<WindowMode>(s_Mode.load()); }

void ResizeWindow(int width, int height) {
    if (HWND window = GetWindowNow()) {
        ::PostMessageW(window, MESSAGE_RESIZE, static_cast<WPARAM>(width), static_cast<LPARAM>(height));
    }
}

void CenterWindow() {
    if (HWND window = GetWindowNow()) {
        ::PostMessageW(window, MESSAGE_CENTER, 0, 0);
    }
}

void ToggleFullScreen() {
    if (HWND window = GetWindowNow()) {
        ::PostMessageW(window, MESSAGE_TOGGLE, 0, 0);
    }
}

bool IsWindowInFront() {
    if (GetWindowNow() == nullptr) {
        return true;
    }
    // Its dialogs count too, so the process is compared and not the window.
    DWORD process = 0;
    GetWindowThreadProcessId(GetForegroundWindow(), &process);
    return process == GetCurrentProcessId();
}

bool IsWindowClosing() { return s_IsClosing; }

void RunOnMainThread(const std::function<void()>& fn) { fn(); }
bool GetWindowPixelSize(int*, int*) { return false; }

/** Has the window's thread, which owns the dialogs, answer; 0 without a window. */
static LRESULT Ask(UINT message, const void* what) {
    HWND window;
    {
        std::lock_guard<std::mutex> lock(s_Mutex);
        window = s_Window;
    }
    return window == nullptr ? 0 : SendMessageW(window, message, 0, reinterpret_cast<LPARAM>(what));
}

}  // namespace gfx

namespace host {

bool AskText(const std::string& question, int maxLength, std::string* text) {
    gfx::TextQuestion asked = {gfx::Wide(question.empty() ? "Paper Cut Encore" : question), gfx::Wide(*text), maxLength};
    if (gfx::Ask(gfx::MESSAGE_ASK, &asked) == 0) {
        return false;
    }
    *text = gfx::Narrow(asked.text);
    return true;
}

void StartFullScreen() { gfx::s_StartsFullScreen = true; }

void KeepWindowPlace(const std::string& path) { gfx::s_PlaceFile = path.empty() ? L"" : gfx::Wide(path); }

bool Confirm(const std::string& message) { return gfx::Ask(gfx::MESSAGE_CONFIRM, gfx::Wide(message).c_str()) != 0; }

bool LendWindow(const std::function<void()>& use) {  // (only a test asks for it here, and the game's window stays)
    use();
    return true;
}
bool IsAppBackgrounded() { return false; }
int GetReturnCount() { return 0; }

void SetBackgroundDrainCallback(void (*)()) {}

void SetBackgroundSave(void (*)(), bool (*)()) {}
void SetKeepsRunning(bool) {}
bool IsWindowUnseen() { return false; }

void SetDropCallback(void (*fn)(const char* path)) { gfx::s_Drop.store(fn); }

}  // namespace host
}  // namespace pce

#elif defined(PCE_USE_SDL3)

#if defined(__APPLE__)
#include <TargetConditionals.h>
#endif
#include <unistd.h>
#include <SDL3/SDL.h>
#include <SDL3/SDL_events.h>
#include <SDL3/SDL_video.h>
#include <condition_variable>
#include <deque>

#include "paper_cut/ask_window.h"
#include "pce/audio.h"
#include "pce/input.h"
#include "pce/mouse.h"
#include "pce/touch.h"
#include "input.h"
#include "touch_overlay.h"
#include "window_place.h"
#if defined(__ANDROID__)
#include <SDL3/SDL_system.h>
#include <jni.h>
#endif

#if defined(__APPLE__) && defined(TARGET_OS_IPHONE) && TARGET_OS_IPHONE
extern "C" bool pce_ios_is_backgrounded();
extern "C" void pce_ios_ask_begin(const char* question, const char* text, int maxLength);  // no text: OK and Cancel only
extern "C" int pce_ios_ask_poll(char* out, size_t size);  // -1: still open, 0: cancelled, 1: answered
#endif

extern const unsigned char portIcon64[];  // the program's picture, 64 x 64, red to alpha (cmake/paper_cut.cmake)

namespace pce {
void RequestExit();
bool WaitForExitRequestHandled(int milliseconds);
}  // namespace pce

namespace pce {
namespace gfx {
namespace {

std::mutex s_Mutex;
SDL_Window* s_Window = nullptr;
std::atomic<bool> s_InFront{true};
std::atomic<bool> s_Backgrounded{false};
std::atomic<int> s_Returns{0};
std::atomic<bool> s_KeepsRunning{false};  // SetKeepsRunning
std::atomic<bool> s_IsUnseen{false};      // IsWindowUnseen
std::atomic<void (*)()> s_BackgroundDrain{nullptr};
std::atomic<void (*)(const char* path)> s_Drop{nullptr};  // files dropped on the window
std::atomic<void (*)()> s_BackgroundSave{nullptr};
std::atomic<bool (*)()> s_IsBackgroundSaved{nullptr};
std::atomic<bool> s_IsClosing{false};
std::atomic<bool> s_IsLent{false};  // another window has the thread (LendWindow)
std::atomic<bool> s_StartsFullScreen{false};
std::atomic<int> s_Mode{WINDOW_FRAMED};
std::atomic<int> s_PixelWidth{0};
std::atomic<int> s_PixelHeight{0};
std::atomic<bool> s_LoopActive{false};
std::thread::id s_MainThreadId;
struct MainTask {
    const std::function<void()>* fn = nullptr;
    std::mutex doneMutex;
    std::condition_variable doneCv;
    bool done = false;
};
std::mutex s_MainTaskMutex;
std::deque<MainTask*> s_MainTasks;
WindowSettings s_Settings;
std::string s_PlaceFile;  // empty: the place is not kept
// The kind of full screen that ToggleFullScreen takes: the one last chosen.
std::atomic<WindowMode> s_FullScreenMode{WINDOW_BORDERLESS};
std::atomic<bool> s_IsLaunchersMode{false};  // full screen for this start alone, as a launcher asked for it
WindowPlace s_Place;                         // the main thread's, as is the time
Uint64 s_PlaceChangedAt = 0;                 // when the window was moved or sized last; 0: nothing to write

#if defined(__ANDROID__) || (defined(__APPLE__) && defined(TARGET_OS_IPHONE) && TARGET_OS_IPHONE)
const bool HAS_PLACE = false;  // an app has the whole screen
#else
const bool HAS_PLACE = true;
#endif

void DrainMainTasks() {
    for (;;) {
        MainTask* task = nullptr;
        {
            std::lock_guard<std::mutex> lock(s_MainTaskMutex);
            if (s_MainTasks.empty()) {
                return;
            }
            task = s_MainTasks.front();
            s_MainTasks.pop_front();
        }
        if (task->fn != nullptr && *task->fn) {
            (*task->fn)();
        }
        {
            std::lock_guard<std::mutex> doneLock(task->doneMutex);
            task->done = true;
        }
        task->doneCv.notify_one();
    }
}

/** Writes down where the window is and its settings, for the next start. */
void SavePlace(SDL_Window* window) {
    s_PlaceChangedAt = 0;
    if (!HAS_PLACE || window == nullptr) {
        return;
    }
    NotePlace(window, &s_Place);
    WindowSettings settings;
    std::string path;
    {
        std::lock_guard<std::mutex> lock(s_Mutex);
        settings = s_Settings;
        path = s_PlaceFile;
    }
    settings.mode = s_IsLaunchersMode.load() ? WINDOW_FRAMED : static_cast<WindowMode>(s_Mode.load());
    WritePlace(path, s_Place, settings, s_FullScreenMode.load());
}

/** Alt+Enter, and the player's own key for it. */
void SwitchFullScreen(SDL_Window* window) {
    if (!HAS_PLACE || window == nullptr) {
        return;
    }
    const WindowMode mode = s_Mode.load() == WINDOW_FRAMED ? s_FullScreenMode.load() : WINDOW_FRAMED;
    NotePlace(window, &s_Place);
    s_IsLaunchersMode.store(false);
    s_Mode.store(mode);
    ApplyMode(window, mode);
    SavePlace(window);
}

/** The system changed it: the green button of a Mac's window, a key of the desktop. */
void FollowFullScreen(SDL_Window* window) {
    const SDL_WindowFlags flags = SDL_GetWindowFlags(window);
    const bool isFull = (flags & SDL_WINDOW_FULLSCREEN) != 0;
    if (!HAS_PLACE || (flags & SDL_WINDOW_MINIMIZED) != 0 || isFull == (s_Mode.load() != WINDOW_FRAMED)) {
        return;
    }
    s_IsLaunchersMode.store(false);
    s_Mode.store(isFull ? s_FullScreenMode.load() : WINDOW_FRAMED);
    SavePlace(window);
}

/** The page in the game has a line to type in, or no longer: letters arrive only while the system is told so, and a phone shows
 * its keyboard then. */
void FollowTyping(SDL_Window* window) {
    float top = 0.0f, height = 0.0f;
    const bool isWanted = window != nullptr && input::IsTypingWanted(&top, &height);
    if (window == nullptr || isWanted == SDL_TextInputActive(window)) {
        return;
    }
    if (isWanted) {
        int w = 0, h = 0;
        SDL_GetWindowSize(window, &w, &h);
        const SDL_Rect line = {0, static_cast<int>(top * h), w, std::max(1, static_cast<int>(height * h))};
        SDL_SetTextInputArea(window, &line, 0);  // the keyboard doesn't cover it
        SDL_StartTextInput(window);
    } else {
        SDL_StopTextInput(window);
    }
}

/** On a phone's keyboard a key is down and up within a moment, so nobody who asks what is held sees it: it is typed. */
bool TypeControlKey(SDL_Keycode key) {
    if (SDL_HasKeyboard() || !SDL_TextInputActive(s_Window)) {
        return false;
    }
    if (key == SDLK_BACKSPACE || key == SDLK_RETURN || key == SDLK_KP_ENTER) {
        input::TypeText(key == SDLK_BACKSPACE ? "\b" : "\n");
        return true;
    }
    return false;
}

void UpdatePixelSize(SDL_Window* window) {
    int width = 0, height = 0;
    if (window != nullptr && SDL_GetWindowSizeInPixels(window, &width, &height) && width > 0 && height > 0) {
        s_PixelWidth.store(width);
        s_PixelHeight.store(height);
    }
}

}  // namespace

bool OpenWindow(const std::string& title, int width, int height) {
    SDL_Window* created = nullptr;
    {
        std::lock_guard<std::mutex> lock(s_Mutex);
        if (s_Window != nullptr) {
            return true;
        }
        s_InFront.store(true);
        s_IsClosing.store(false);
#if defined(__ANDROID__) || (defined(__APPLE__) && defined(TARGET_OS_IPHONE) && TARGET_OS_IPHONE)
        // (features/mobile_display lets a tablet turn afterwards; Android looks at this when the window is made)
        SDL_SetHint(SDL_HINT_ORIENTATIONS, "LandscapeLeft LandscapeRight");
#endif
#if defined(__ANDROID__) || (defined(__APPLE__) && defined(TARGET_OS_IPHONE) && TARGET_OS_IPHONE)
        // Prevent SDL from synthesizing mouse clicks from touches when --game bypasses the launcher.
        SDL_SetHint(SDL_HINT_TOUCH_MOUSE_EVENTS, "0");
#endif
#if defined(__ANDROID__)
        SDL_SetHint(SDL_HINT_ANDROID_TRAP_BACK_BUTTON, "1");  // it is no way out of the app
#endif
        if (!SDL_InitSubSystem(SDL_INIT_VIDEO)) {
            fprintf(stderr, "[window] SDL_InitSubSystem(VIDEO) failed: %s\n", SDL_GetError());
            return false;
        }
        SDL_WindowFlags flags = SDL_WINDOW_VULKAN | SDL_WINDOW_RESIZABLE | SDL_WINDOW_HIGH_PIXEL_DENSITY;
#if defined(__ANDROID__) || (defined(__APPLE__) && defined(TARGET_OS_IPHONE) && TARGET_OS_IPHONE)
        flags |= SDL_WINDOW_FULLSCREEN;
        s_Mode.store(WINDOW_FULL_SCREEN);
#else
        WindowMode fullScreenMode = s_FullScreenMode.load();
        ReadPlace(s_PlaceFile, &s_Place, &s_Settings, &fullScreenMode);
        s_FullScreenMode.store(fullScreenMode);
        if (s_StartScreen >= 0) {
            s_Settings.screen = s_StartScreen;
        }
        const bool isPlaced = s_Settings.isRemembered && s_Place.width > 0 && IsOnScreen(s_Place);
        if (isPlaced) {
            width = s_Place.width;
            height = s_Place.height;
        }
        s_IsLaunchersMode.store(s_StartsFullScreen.load() && s_Settings.mode == WINDOW_FRAMED);
        const WindowMode mode = s_IsLaunchersMode.load() ? fullScreenMode : s_Settings.mode;
        s_Mode.store(mode);
        flags |= SDL_WINDOW_HIDDEN;  // until it is where it belongs
#endif
        s_Window = SDL_CreateWindow(title.c_str(), width, height, flags);
        if (s_Window == nullptr) {
            fprintf(stderr, "[window] SDL_CreateWindow failed: %s\n", SDL_GetError());
            return false;
        }
#if !defined(__ANDROID__) && !defined(__APPLE__)
        // (a window manager without the program's menu entry shows this one)
        if (SDL_Surface* icon = SDL_CreateSurfaceFrom(64, 64, SDL_PIXELFORMAT_RGBA32, const_cast<unsigned char*>(portIcon64), 64 * 4)) {
            SDL_SetWindowIcon(s_Window, icon);
            SDL_DestroySurface(icon);
        }
#endif
#if !defined(__ANDROID__) && !(defined(__APPLE__) && defined(TARGET_OS_IPHONE) && TARGET_OS_IPHONE)
        if (isPlaced) {
            SDL_SetWindowPosition(s_Window, s_Place.x, s_Place.y);
            if (s_Place.isMaximized) {
                SDL_MaximizeWindow(s_Window);
            }
        }
        MoveToScreen(s_Window, s_Settings.screen);
        if (s_Settings.isOnTop) {
            SDL_SetWindowAlwaysOnTop(s_Window, true);
        }
        SDL_ShowWindow(s_Window);
        NotePlace(s_Window, &s_Place);
        if (mode != WINDOW_FRAMED) {
            ApplyMode(s_Window, mode);
        }
#endif
        SDL_DisableScreenSaver();
        created = s_Window;
        SetWindow(s_Window);
    }
    UpdatePixelSize(created);
    return true;
}

void CloseWindow() {
    SDL_Window* window = nullptr;
    {
        std::lock_guard<std::mutex> lock(s_Mutex);
        window = s_Window;
        s_Window = nullptr;
    }
    if (window != nullptr) {
        SetWindow(nullptr);
        if (s_PlaceChangedAt != 0) {
            SavePlace(window);
        }
        SDL_DestroyWindow(window);
    }
}

void SetWindowSettings(const WindowSettings& settings) {
    SDL_Window* window = nullptr;
    {
        std::lock_guard<std::mutex> lock(s_Mutex);
        s_Settings = settings;
        window = s_Window;
    }
    if (settings.mode != WINDOW_FRAMED) {
        s_FullScreenMode.store(settings.mode);
    }
    if (s_Mode.exchange(settings.mode) != settings.mode) {
        s_IsLaunchersMode.store(false);
    }
    if (window != nullptr && HAS_PLACE) {
        RunOnMainThread([&] {
            NotePlace(window, &s_Place);
            ApplyMode(window, settings.mode);
            SDL_SetWindowAlwaysOnTop(window, settings.isOnTop);
            SavePlace(window);
        });
    }
}

WindowMode GetWindowMode() { return static_cast<WindowMode>(s_Mode.load()); }

void ResizeWindow(int width, int height) {
    SDL_Window* window = nullptr;
    {
        std::lock_guard<std::mutex> lock(s_Mutex);
        window = s_Window;
    }
    if (window != nullptr && HAS_PLACE) {
        RunOnMainThread([&] {
            if (s_Mode.exchange(WINDOW_FRAMED) != WINDOW_FRAMED) {
                s_IsLaunchersMode.store(false);
                ApplyMode(window, WINDOW_FRAMED);
                SDL_SyncWindow(window);  // the size before full screen would come back over the new one
            }
            ResizeInScreen(window, width, height);
            SavePlace(window);
        });
        WindowResized();
    }
}

void CenterWindow() {
    SDL_Window* window = nullptr;
    {
        std::lock_guard<std::mutex> lock(s_Mutex);
        window = s_Window;
    }
    if (window != nullptr && HAS_PLACE) {
        RunOnMainThread([&] {
            CenterOnScreen(window);
            SavePlace(window);
        });
    }
}

void ToggleFullScreen() {
    SDL_Window* window = nullptr;
    {
        std::lock_guard<std::mutex> lock(s_Mutex);
        window = s_Window;
    }
    if (window != nullptr) {
        RunOnMainThread([&] { SwitchFullScreen(window); });
    }
}

bool IsWindowInFront() { return s_InFront.load(); }
bool IsWindowClosing() { return s_IsClosing.load(); }

void RunOnMainThread(const std::function<void()>& fn) {
    if (!fn) {
        return;
    }
    if (!s_LoopActive.load() || std::this_thread::get_id() == s_MainThreadId) {
        fn();
        return;
    }
    MainTask task;
    task.fn = &fn;
    {
        std::lock_guard<std::mutex> lock(s_MainTaskMutex);
        if (!s_LoopActive.load()) {
            fn();
            return;
        }
        s_MainTasks.push_back(&task);
    }
    SDL_Event wake = {};
    wake.type = SDL_EVENT_USER;
    SDL_PushEvent(&wake);
    std::unique_lock<std::mutex> doneLock(task.doneMutex);
    while (!task.done) {
        task.doneCv.wait_for(doneLock, std::chrono::milliseconds(5));
        if (!task.done && !s_LoopActive.load()) {
            doneLock.unlock();
            DrainMainTasks();
            doneLock.lock();
        }
    }
}

/** The game's thread may wait for this one meanwhile (RunOnMainThread), so its tasks go on. */
void SaveForBackground() {
    void (*const ask)() = s_BackgroundSave.load();
    bool (*const isDone)() = s_IsBackgroundSaved.load();
    if (ask == nullptr || isDone == nullptr) {
        return;
    }
    ask();
    const Uint64 end = SDL_GetTicks() + 1000;  // (the system allows some seconds)
    while (!isDone() && SDL_GetTicks() < end) {
        DrainMainTasks();
        SDL_Delay(4);
    }
}

bool GetWindowPixelSize(int* width, int* height) {
    const int pw = s_PixelWidth.load();
    const int ph = s_PixelHeight.load();
    if (pw <= 0 || ph <= 0) {
        return false;
    }
    if (width != nullptr) *width = pw;
    if (height != nullptr) *height = ph;
    return true;
}

}  // namespace gfx

namespace host {

#if defined(__ANDROID__)
/** The system's own window, made by the activity (askBegin, askPoll and askAnswer in PaperCutEncoreActivity.java). */
static bool AskSystem(const std::string& question, int maxLength, std::string* text) {
    auto* env = static_cast<JNIEnv*>(SDL_GetAndroidJNIEnv());
    auto activity = env != nullptr ? static_cast<jobject>(SDL_GetAndroidActivity()) : nullptr;
    if (activity == nullptr) {
        return false;
    }
    const auto failed = [env] {
        const bool isThrown = env->ExceptionCheck();
        env->ExceptionClear();
        return isThrown;
    };
    jclass type = env->GetObjectClass(activity);
    const jmethodID begin = env->GetMethodID(type, "askBegin", "([B[BI)V");
    const jmethodID poll = failed() ? nullptr : env->GetMethodID(type, "askPoll", "()I");
    const jmethodID answer = failed() ? nullptr : env->GetMethodID(type, "askAnswer", "()[B");
    int state = 0;
    if (!failed() && begin != nullptr && poll != nullptr && answer != nullptr) {
        // As bytes: Java's own form of a text differs from UTF-8 for the letters beyond the first 65536.
        const auto bytes = [env](const std::string& from) {
            jbyteArray to = env->NewByteArray(static_cast<jsize>(from.size()));
            env->SetByteArrayRegion(to, 0, static_cast<jsize>(from.size()), reinterpret_cast<const jbyte*>(from.data()));
            return to;
        };
        jbyteArray asked = bytes(question), first = text != nullptr ? bytes(*text) : nullptr;
        env->CallVoidMethod(activity, begin, asked, first, static_cast<jint>(maxLength));
        do {
            SDL_Delay(20);
            state = failed() ? 0 : env->CallIntMethod(activity, poll);
        } while (state < 0 && !failed() && !gfx::s_IsClosing);
        if (state == 1 && text != nullptr) {
            auto got = static_cast<jbyteArray>(env->CallObjectMethod(activity, answer));
            if (!failed() && got != nullptr) {
                text->resize(static_cast<size_t>(env->GetArrayLength(got)));
                env->GetByteArrayRegion(got, 0, static_cast<jsize>(text->size()), reinterpret_cast<jbyte*>(&(*text)[0]));
                env->DeleteLocalRef(got);
            }
        }
        env->DeleteLocalRef(asked);
        if (first != nullptr) {
            env->DeleteLocalRef(first);
        }
    }
    env->DeleteLocalRef(type);
    env->DeleteLocalRef(activity);
    return state == 1;
}
#elif defined(__APPLE__) && defined(TARGET_OS_IPHONE) && TARGET_OS_IPHONE
static bool AskSystem(const std::string& question, int maxLength, std::string* text) {
    pce_ios_ask_begin(question.c_str(), text != nullptr ? text->c_str() : nullptr, maxLength);
    std::vector<char> answer(4096);
    int state;
    while ((state = pce_ios_ask_poll(answer.data(), answer.size())) < 0) {
        SDL_Delay(20);
    }
    if (state == 1 && text != nullptr) {
        *text = answer.data();
    }
    return state == 1;
}
#else
static bool AskSystem(const std::string& question, int maxLength, std::string* text) {
    bool isYes = false;
    gfx::RunOnMainThread([&] { isYes = ShowAskWindow(gfx::s_Window, question, maxLength, text); });
    return isYes;
}
#endif

bool AskText(const std::string& question, int maxLength, std::string* text) {
    std::string typed = *text;
    if (!AskSystem(question.empty() ? "Paper Cut Encore" : question, maxLength, &typed)) {
        return false;
    }
    *text = typed;
    return true;
}

void StartFullScreen() { gfx::s_StartsFullScreen.store(true); }

void KeepWindowPlace(const std::string& path) {
    std::lock_guard<std::mutex> lock(gfx::s_Mutex);
    gfx::s_PlaceFile = path;
}

bool Confirm(const std::string& message) {
    return AskSystem(message, 0, nullptr);
}

static std::string s_Title;  // of the game's window, for when it is opened again
static int s_Width = 0, s_Height = 0;

void RunWindowHostLoop(const std::string& title, int width, int height, bool isFast, void (*gameEntry)()) {
    s_Title = title;
    s_Width = width;
    s_Height = height;
    gfx::s_MainThreadId = std::this_thread::get_id();
    gfx::s_LoopActive.store(true);
    if (!isFast && !gfx::OpenWindow(title, width, height)) {
        fprintf(stderr, "No window; going on without one\n");
    }
#if defined(__APPLE__) && defined(TARGET_OS_IPHONE) && TARGET_OS_IPHONE
    gfx::s_Backgrounded.store(pce_ios_is_backgrounded());
#endif
    auto lifecycleWatch = [](void*, SDL_Event* ev) -> bool {
#if defined(__APPLE__) && defined(TARGET_OS_IPHONE) && TARGET_OS_IPHONE
        // An iPhone says "will" for a mere Control Centre or a call's banner as well: "did" follows only when the app is really left.
        const bool isLeft = ev->type == SDL_EVENT_DID_ENTER_BACKGROUND ||
                            (ev->type == SDL_EVENT_WILL_ENTER_BACKGROUND && !gfx::s_KeepsRunning.load());
#else
        const bool isLeft = ev->type == SDL_EVENT_WILL_ENTER_BACKGROUND || ev->type == SDL_EVENT_DID_ENTER_BACKGROUND;
#endif
        // First of all: the game's thread stops with s_Backgrounded, and the system may end the program without another word.
        if (isLeft && !gfx::s_Backgrounded.load() && !gfx::s_IsLent.load()) {
            gfx::SaveForBackground();
        }
        if (isLeft) {
            gfx::s_Backgrounded.store(true);
            gfx::s_InFront.store(false);
            if (auto drain = gfx::s_BackgroundDrain.load()) {
                drain();
            }
        } else if (ev->type == SDL_EVENT_DID_ENTER_FOREGROUND) {
            gfx::s_Returns++;  // (first: the game's thread goes on with the next line)
            gfx::s_Backgrounded.store(false);
            gfx::s_InFront.store(true);
        }
        return true;
    };
    SDL_AddEventWatch(lifecycleWatch, nullptr);
    std::atomic<bool> gameDone{false};
    std::thread gameThread([&] {
        gameEntry();
        gameDone.store(true);
        SDL_Event wake = {};
        wake.type = SDL_EVENT_USER;
        SDL_PushEvent(&wake);
    });
    SDL_Event event;
    while (!gameDone.load()) {
        gfx::DrainMainTasks();
        gfx::FollowTyping(gfx::s_Window);
#if defined(__APPLE__) && !(defined(TARGET_OS_IPHONE) && TARGET_OS_IPHONE)
        gfx::s_IsUnseen.store(gfx::s_Window != nullptr &&
                              (SDL_GetWindowFlags(gfx::s_Window) & (SDL_WINDOW_MINIMIZED | SDL_WINDOW_HIDDEN | SDL_WINDOW_OCCLUDED)) != 0);
#endif
        if (gfx::s_PlaceChangedAt != 0 && SDL_GetTicks() - gfx::s_PlaceChangedAt > 600) {
            gfx::SavePlace(gfx::s_Window);  // it stands still
        }
        if (!SDL_WaitEventTimeout(&event, 16)) {
            gfx::DrainMainTasks();
            if (gfx::s_Window != nullptr) {
                gfx::UpdatePixelSize(gfx::s_Window);
            }
            continue;
        }
        gfx::DrainMainTasks();
        do {
            switch (event.type) {
                case SDL_EVENT_QUIT:
                    if (gfx::s_IsClosing.exchange(true)) {
                        _exit(0);
                    }
                    RequestExit();
                    break;
                case SDL_EVENT_WINDOW_CLOSE_REQUESTED:
                    if (gfx::s_Window != nullptr && event.window.windowID != SDL_GetWindowID(gfx::s_Window)) {
                        break;
                    }
                    if (gfx::s_IsClosing.exchange(true)) {
                        _exit(0);
                    }
                    RequestExit();
                    break;
                case SDL_EVENT_WINDOW_FOCUS_GAINED:
                    if (gfx::s_Window != nullptr && event.window.windowID != SDL_GetWindowID(gfx::s_Window)) {
                        break;
                    }
                    gfx::s_InFront.store(true);
                    break;
                case SDL_EVENT_WINDOW_FOCUS_LOST:
                    if (gfx::s_Window != nullptr && event.window.windowID != SDL_GetWindowID(gfx::s_Window)) {
                        break;
                    }
                    gfx::s_InFront.store(false);
                    ResetTouchState();
                    break;
                case SDL_EVENT_WINDOW_PIXEL_SIZE_CHANGED:
                case SDL_EVENT_WINDOW_RESIZED:
                    if (gfx::s_Window != nullptr && event.window.windowID != SDL_GetWindowID(gfx::s_Window)) {
                        break;
                    }
                    gfx::UpdatePixelSize(gfx::s_Window);
                    gfx::WindowResized();
                    gfx::s_PlaceChangedAt = SDL_GetTicks();
                    break;
                case SDL_EVENT_WINDOW_MOVED:
                case SDL_EVENT_WINDOW_MAXIMIZED:
                case SDL_EVENT_WINDOW_RESTORED:
                    if (gfx::s_Window != nullptr && event.window.windowID == SDL_GetWindowID(gfx::s_Window)) {
                        gfx::s_PlaceChangedAt = SDL_GetTicks();
                    }
                    break;
                case SDL_EVENT_WINDOW_ENTER_FULLSCREEN:
                case SDL_EVENT_WINDOW_LEAVE_FULLSCREEN:
                    if (gfx::s_Window != nullptr && event.window.windowID == SDL_GetWindowID(gfx::s_Window)) {
                        gfx::FollowFullScreen(gfx::s_Window);
                    }
                    break;
                case SDL_EVENT_WINDOW_SAFE_AREA_CHANGED:
                    if (gfx::s_Window != nullptr && event.window.windowID != SDL_GetWindowID(gfx::s_Window)) {
                        break;
                    }
                    gfx::UpdatePixelSize(gfx::s_Window);
                    break;
                case SDL_EVENT_WILL_ENTER_BACKGROUND:
                case SDL_EVENT_DID_ENTER_BACKGROUND:
                    // (lifecycleWatch has held the game, unless it goes on behind what lies over it)
                    if (gfx::s_Backgrounded.load()) {
                        gfx::s_InFront.store(false);
                        audio::SetPaused(true);
                    }
                    ResetTouchState();
                    break;
                case SDL_EVENT_DID_ENTER_FOREGROUND:
                    gfx::s_Backgrounded.store(false);
                    gfx::s_InFront.store(true);
                    audio::SetPaused(false);
                    gfx::UpdatePixelSize(gfx::s_Window);
                    break;
                case SDL_EVENT_KEY_DOWN: {
                    if (event.key.key == SDLK_AC_BACK) {  // (Android's; the window has asked to be told in OpenWindow)
                        if (!event.key.repeat && input::IsBackKeyOn()) {
                            TapBack();
                        }
                        break;
                    }
                    if (gfx::TypeControlKey(event.key.key)) {
                        break;
                    }
                    // The other keys are the player's to choose (features/paper_cut/bindings.cpp).
                    if (!event.key.repeat && event.key.key == SDLK_RETURN && (event.key.mod & SDL_KMOD_ALT) != 0) {
                        gfx::SwitchFullScreen(gfx::s_Window);
                    }
                    break;
                }
                case SDL_EVENT_DROP_FILE:
                    if (void (*const take)(const char*) = gfx::s_Drop.load(); take != nullptr && event.drop.data != nullptr) {
                        take(event.drop.data);
                    }
                    break;
                case SDL_EVENT_TEXT_INPUT: input::TypeText(event.text.text); break;
                case SDL_EVENT_MOUSE_MOTION: {
                    if (event.motion.which == SDL_TOUCH_MOUSEID) {
                        break;
                    }
                    int w = width, h = height;
                    if (gfx::s_Window != nullptr) {
                        SDL_GetWindowSize(gfx::s_Window, &w, &h);
                    }
                    const float fw = static_cast<float>(std::max(w, 1));
                    const float fh = static_cast<float>(std::max(h, 1));
                    float atX, atY;
                    if (gfx::GetPlaceInPicture(fw, fh, event.motion.x, event.motion.y, &atX, &atY)) {
                        input::MouseMoved(atX, atY, atX >= -1.0f && atX <= 1.0f && atY >= -1.0f && atY <= 1.0f);
                    }
                    break;
                }
                case SDL_EVENT_MOUSE_BUTTON_DOWN: {
                    if (event.button.which == SDL_TOUCH_MOUSEID) {
                        break;
                    }
                    if (event.button.button == SDL_BUTTON_LEFT) {
                        input::MouseClicked(input::Mouse_Left);
                    } else if (event.button.button == SDL_BUTTON_RIGHT) {
                        input::MouseClicked(input::Mouse_Right);
                    } else if (event.button.button == SDL_BUTTON_MIDDLE) {
                        input::MouseClicked(input::Mouse_Middle);
                    }
                    break;
                }
                case SDL_EVENT_MOUSE_WHEEL: {
                    if (event.wheel.which == SDL_TOUCH_MOUSEID) {
                        break;
                    }
                    input::MouseWheel(event.wheel.y > 0.0f ? 1 : (event.wheel.y < 0.0f ? -1 : 0));
                    break;
                }
                case SDL_EVENT_FINGER_DOWN:
                case SDL_EVENT_FINGER_MOTION:
                case SDL_EVENT_FINGER_UP:
                case SDL_EVENT_FINGER_CANCELED: {
                    if (event.type == SDL_EVENT_FINGER_DOWN || event.type == SDL_EVENT_FINGER_MOTION) {
                        gfx::s_InFront.store(true);
                    }
                    OnTouchFingerEvent(event);
                    break;
                }
                default:
                    break;
            }
        } while (SDL_PollEvent(&event));
        gfx::DrainMainTasks();
    }
    gfx::s_LoopActive.store(false);
    SDL_RemoveEventWatch(lifecycleWatch, nullptr);
    gfx::DrainMainTasks();
    if (gameThread.joinable()) {
        gameThread.join();
    }
    gfx::DrainMainTasks();
    gfx::CloseWindow();
}

bool LendWindow(const std::function<void()>& use) {
    bool isThere = true;
    gfx::RunOnMainThread([&] {
        const bool hadWindow = gfx::s_Window != nullptr;
        gfx::s_IsLent.store(true);
        gfx::CloseWindow();
        use();
        ResetTouchState();  // (no finger of that time holds a button of the game)
        gfx::s_IsLent.store(false);
        gfx::s_InFront.store(true);
        isThere = !hadWindow || gfx::OpenWindow(s_Title, s_Width, s_Height);
    });
    return isThere;
}

bool IsAppBackgrounded() { return gfx::s_Backgrounded.load(); }
int GetReturnCount() { return gfx::s_Returns.load(); }
void SetKeepsRunning(bool keepsRunning) { gfx::s_KeepsRunning.store(keepsRunning); }
bool IsWindowUnseen() { return gfx::s_IsUnseen.load(); }

void SetBackgroundDrainCallback(void (*fn)()) { gfx::s_BackgroundDrain.store(fn); }

void SetBackgroundSave(void (*ask)(), bool (*isDone)()) {
    gfx::s_IsBackgroundSaved.store(isDone);
    gfx::s_BackgroundSave.store(ask);
}

void SetDropCallback(void (*fn)(const char* path)) { gfx::s_Drop.store(fn); }

}  // namespace host
}  // namespace pce

#else

namespace pce {
namespace gfx {
bool OpenWindow(const std::string&, int, int) { return false; }  // SDL's, on the other systems
void CloseWindow() {}
void SetWindowSettings(const WindowSettings&) {}
WindowMode GetWindowMode() { return WINDOW_FRAMED; }
void ResizeWindow(int, int) {}
void CenterWindow() {}
void ToggleFullScreen() {}
bool IsWindowInFront() { return true; }
bool IsWindowClosing() { return false; }
void RunOnMainThread(const std::function<void()>& fn) { fn(); }
bool GetWindowPixelSize(int*, int*) { return false; }
}  // namespace gfx
namespace host {
bool AskText(const std::string&, int, std::string*) { return false; }
void StartFullScreen() {}
void KeepWindowPlace(const std::string&) {}
bool Confirm(const std::string&) { return true; }
bool LendWindow(const std::function<void()>& use) {  // (only a test asks for it here, and the game's window stays)
    use();
    return true;
}
bool IsAppBackgrounded() { return false; }
int GetReturnCount() { return 0; }
void SetBackgroundDrainCallback(void (*)()) {}
void SetBackgroundSave(void (*)(), bool (*)()) {}
void SetKeepsRunning(bool) {}
bool IsWindowUnseen() { return false; }
void SetDropCallback(void (*)(const char* path)) {}
}  // namespace host
}  // namespace pce

#endif
