#include "companion_window.h"

#include <algorithm>
#include <atomic>
#include <cmath>
#include <condition_variable>
#include <cstdio>
#include <mutex>
#include <string>
#include <thread>

#include "pce/window.h"

#if defined(__ANDROID__) || (defined(__APPLE__) && defined(TARGET_OS_IPHONE) && TARGET_OS_IPHONE)
#define PCE_COMPANION_MOBILE 1
#endif

#if defined(PCE_COMPANION_MOBILE)

namespace pce {
namespace companion {
bool IsSupported() { return false; }
bool Open(const std::string&, int, int) { return false; }
void Close() {}
bool IsOpen() { return false; }
void Update(const Snapshot&) {}
bool TakeCloseRequested() { return false; }
}  // namespace companion
}  // namespace pce

#elif defined(_WIN32)

#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>

namespace pce {
namespace companion {
namespace {

const wchar_t WINDOW_CLASS[] = L"PaperCutEncoreCompanion";
const UINT MSG_REFRESH = WM_APP + 1;
const UINT MSG_CLOSE_WIN = WM_APP + 2;

std::mutex s_Mutex;
std::condition_variable s_Ready;
HWND s_Hwnd = nullptr;
std::thread s_Thread;
bool s_ThreadStarted = false;
bool s_InitDone = false;
std::atomic<bool> s_IsOpen{false};
std::atomic<bool> s_CloseRequested{false};
Snapshot s_Snapshot;
std::string s_Title = "Paper Cut Encore - Companion";
int s_Width = 960;
int s_Height = 640;

COLORREF ToColorRef(uint32_t rgba) {
    return RGB((rgba >> 24) & 0xff, (rgba >> 16) & 0xff, (rgba >> 8) & 0xff);
}

std::wstring ToWide(const std::string& utf8) {
    if (utf8.empty()) {
        return L"";
    }
    const int needed = MultiByteToWideChar(CP_UTF8, 0, utf8.c_str(), -1, nullptr, 0);
    if (needed <= 1) {
        return L"";
    }
    std::wstring wide(static_cast<size_t>(needed - 1), L'\0');
    MultiByteToWideChar(CP_UTF8, 0, utf8.c_str(), -1, &wide[0], needed);
    return wide;
}

void FillRoundCard(HDC dc, int x, int y, int w, int h, COLORREF fill, COLORREF border, int radius = 12) {
    HBRUSH brush = CreateSolidBrush(fill);
    HPEN pen = CreatePen(PS_SOLID, 2, border);
    HGDIOBJ oldBrush = SelectObject(dc, brush);
    HGDIOBJ oldPen = SelectObject(dc, pen);
    RoundRect(dc, x, y, x + w, y + h, radius, radius);
    SelectObject(dc, oldBrush);
    SelectObject(dc, oldPen);
    DeleteObject(brush);
    DeleteObject(pen);
}

void DrawStatBar(HDC dc, int x, int y, int w, int h, const wchar_t* label, int cur, int maxVal, COLORREF color) {
    FillRoundCard(dc, x, y, w, h, RGB(26, 20, 36), RGB(84, 72, 108), 8);
    const double ratio = maxVal > 0 ? std::clamp(static_cast<double>(cur) / static_cast<double>(maxVal), 0.0, 1.0) : 0.0;
    const int fillW = static_cast<int>((w - 4) * ratio);
    if (fillW > 2) {
        FillRoundCard(dc, x + 2, y + 2, fillW, h - 4, color, color, 6);
    }
    wchar_t text[64] = {};
    swprintf(text, 64, L"%ls %d/%d", label, cur, maxVal);
    SetTextColor(dc, RGB(255, 250, 240));
    RECT rc = {x + 8, y, x + w - 8, y + h};
    DrawTextW(dc, text, -1, &rc, DT_SINGLELINE | DT_VCENTER | DT_LEFT);
}

void DrawRadar(HDC dc, int x, int y, int w, int h, const Snapshot& snap) {
    FillRoundCard(dc, x, y, w, h, RGB(20, 24, 34), RGB(108, 128, 168), 10);
    const int cx = x + w / 2;
    const int cy = y + h / 2;
    HPEN gridPen = CreatePen(PS_SOLID, 1, RGB(46, 56, 76));
    HGDIOBJ oldPen = SelectObject(dc, gridPen);
    MoveToEx(dc, x + 10, cy, nullptr);
    LineTo(dc, x + w - 10, cy);
    MoveToEx(dc, cx, y + 10, nullptr);
    LineTo(dc, cx, y + h - 10);
    SelectObject(dc, oldPen);
    DeleteObject(gridPen);

    const float scale = std::min(w, h) / 140.0f;
    for (const MapMarker& m : snap.markers) {
        const float dx = (m.x - snap.mapX) * scale;
        const float dz = (m.z - snap.mapZ) * scale;
        const int px = std::clamp(cx + static_cast<int>(dx), x + 8, x + w - 8);
        const int py = std::clamp(cy + static_cast<int>(dz), y + 8, y + h - 8);
        HBRUSH b = CreateSolidBrush(ToColorRef(m.color));
        HPEN p = CreatePen(PS_SOLID, 1, RGB(255, 255, 255));
        HGDIOBJ ob = SelectObject(dc, b);
        HGDIOBJ op = SelectObject(dc, p);
        Ellipse(dc, px - 5, py - 5, px + 5, py + 5);
        SelectObject(dc, ob);
        SelectObject(dc, op);
        DeleteObject(b);
        DeleteObject(p);
    }

    // Center marker for Mario.
    HBRUSH marioBrush = CreateSolidBrush(RGB(255, 96, 84));
    HPEN marioPen = CreatePen(PS_SOLID, 2, RGB(255, 248, 232));
    HGDIOBJ ob = SelectObject(dc, marioBrush);
    HGDIOBJ op = SelectObject(dc, marioPen);
    Ellipse(dc, cx - 6, cy - 6, cx + 6, cy + 6);
    SelectObject(dc, ob);
    SelectObject(dc, op);
    DeleteObject(marioBrush);
    DeleteObject(marioPen);

    RECT labelRc = {x + 10, y + 6, x + w - 10, y + 26};
    SetTextColor(dc, RGB(180, 200, 240));
    wchar_t coords[64] = {};
    swprintf(coords, 64, L"Radar (%.0f, %.0f)", snap.mapX, snap.mapZ);
    DrawTextW(dc, coords, -1, &labelRc, DT_SINGLELINE | DT_LEFT);
}

void PaintSnapshot(HDC dc, int width, int height, const Snapshot& snap) {
    RECT bg = {0, 0, width, height};
    HBRUSH bgBrush = CreateSolidBrush(RGB(22, 18, 32));
    FillRect(dc, &bg, bgBrush);
    DeleteObject(bgBrush);
    SetBkMode(dc, TRANSPARENT);

    HFONT titleFont = CreateFontW(22, 0, 0, 0, FW_BOLD, FALSE, FALSE, FALSE, DEFAULT_CHARSET, OUT_DEFAULT_PRECIS,
                                  CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY, DEFAULT_PITCH, L"Segoe UI");
    HFONT headFont = CreateFontW(17, 0, 0, 0, FW_BOLD, FALSE, FALSE, FALSE, DEFAULT_CHARSET, OUT_DEFAULT_PRECIS,
                                 CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY, DEFAULT_PITCH, L"Segoe UI");
    HFONT bodyFont = CreateFontW(15, 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE, DEFAULT_CHARSET, OUT_DEFAULT_PRECIS,
                                 CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY, DEFAULT_PITCH, L"Segoe UI");
    HFONT boldFont = CreateFontW(15, 0, 0, 0, FW_BOLD, FALSE, FALSE, FALSE, DEFAULT_CHARSET, OUT_DEFAULT_PRECIS,
                                 CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY, DEFAULT_PITCH, L"Segoe UI");

    const int pad = 16;
    const int headerH = 98;
    FillRoundCard(dc, pad, pad, std::max(100, width - pad * 2), headerH, RGB(34, 28, 48), RGB(116, 98, 152), 14);

    HGDIOBJ oldFont = SelectObject(dc, titleFont);
    SetTextColor(dc, RGB(255, 232, 140));
    RECT tr = {pad + 16, pad + 10, width - pad - 180, pad + 40};
    DrawTextW(dc, ToWide(snap.title.empty() ? "Paper Cut Encore" : snap.title).c_str(), -1, &tr,
              DT_SINGLELINE | DT_LEFT | DT_END_ELLIPSIS);

    SelectObject(dc, headFont);
    SetTextColor(dc, RGB(156, 224, 255));
    RECT mr = {width - pad - 200, pad + 12, width - pad - 16, pad + 38};
    DrawTextW(dc, ToWide(snap.modeLabel).c_str(), -1, &mr, DT_SINGLELINE | DT_RIGHT);

    SelectObject(dc, bodyFont);
    SetTextColor(dc, RGB(214, 206, 232));
    RECT sr = {pad + 16, pad + 38, width - pad - 16, pad + 58};
    DrawTextW(dc, ToWide(snap.subtitle).c_str(), -1, &sr, DT_SINGLELINE | DT_LEFT | DT_END_ELLIPSIS);

    const int barW = std::max(110, (width - pad * 2 - 48) / 4);
    const int barY = pad + 62;
    DrawStatBar(dc, pad + 16, barY, barW, 24, L"HP", snap.hp, std::max(1, snap.maxHp), RGB(216, 68, 80));
    DrawStatBar(dc, pad + 24 + barW, barY, barW, 24, L"FP", snap.fp, std::max(1, snap.maxFp), RGB(232, 148, 56));
    DrawStatBar(dc, pad + 32 + barW * 2, barY, barW, 24, L"SP", snap.ap, std::max(1, snap.maxAp), RGB(84, 165, 255));

    wchar_t wallet[96] = {};
    swprintf(wallet, 96, L"Coins %d  |  Star %d  |  Shine %d", snap.coins, snap.starPieces, snap.shines);
    RECT wr = {pad + 40 + barW * 3, barY, width - pad - 16, barY + 24};
    SetTextColor(dc, RGB(255, 230, 128));
    DrawTextW(dc, wallet, -1, &wr, DT_SINGLELINE | DT_VCENTER | DT_LEFT | DT_END_ELLIPSIS);

    const int bodyTop = pad + headerH + 14;
    const int bodyH = std::max(120, height - bodyTop - pad);
    const int radarW = snap.hasMapPos ? std::min(260, std::max(160, width / 4)) : 0;
    const int panelsW = std::max(180, width - pad * 2 - (radarW > 0 ? radarW + 12 : 0));

    if (snap.hasMapPos) {
        DrawRadar(dc, pad + panelsW + 12, bodyTop, radarW, bodyH, snap);
    }

    const size_t count = snap.panels.size();
    if (count > 0) {
        const int cols = (snap.splitView || count >= 2) ? 2 : 1;
        const int rows = static_cast<int>((count + cols - 1) / cols);
        const int gap = 12;
        const int cardW = std::max(100, (panelsW - gap * (cols - 1)) / cols);
        const int cardH = std::max(80, (bodyH - gap * (rows - 1)) / rows);

        for (size_t i = 0; i < count; i++) {
            const int col = static_cast<int>(i % cols);
            const int row = static_cast<int>(i / cols);
            const int cx = pad + col * (cardW + gap);
            const int cy = bodyTop + row * (cardH + gap);
            const COLORREF border = (snap.splitView && col == 1) ? RGB(84, 165, 255) : RGB(108, 92, 144);
            FillRoundCard(dc, cx, cy, cardW, cardH, RGB(32, 26, 46), border, 12);

            SelectObject(dc, headFont);
            SetTextColor(dc, (snap.splitView && col == 1) ? RGB(130, 200, 255) : RGB(255, 224, 132));
            RECT hr = {cx + 12, cy + 8, cx + cardW - 12, cy + 32};
            DrawTextW(dc, ToWide(snap.panels[i].heading).c_str(), -1, &hr, DT_SINGLELINE | DT_LEFT | DT_END_ELLIPSIS);

            int ly = cy + 36;
            for (const Line& line : snap.panels[i].lines) {
                if (ly + 18 > cy + cardH - 8) {
                    break;
                }
                SelectObject(dc, line.bold ? boldFont : bodyFont);
                SetTextColor(dc, ToColorRef(line.color));
                RECT lr = {cx + 12, ly, cx + cardW - 12, ly + 20};
                DrawTextW(dc, ToWide(line.text).c_str(), -1, &lr, DT_SINGLELINE | DT_LEFT | DT_END_ELLIPSIS);
                ly += 20;
            }
        }
    }

    SelectObject(dc, oldFont);
    DeleteObject(titleFont);
    DeleteObject(headFont);
    DeleteObject(bodyFont);
    DeleteObject(boldFont);
}

LRESULT CALLBACK CompanionWndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    switch (msg) {
        case MSG_REFRESH:
            InvalidateRect(hwnd, nullptr, FALSE);
            return 0;
        case MSG_CLOSE_WIN:
            DestroyWindow(hwnd);
            return 0;
        case WM_PAINT: {
            PAINTSTRUCT ps;
            HDC dc = BeginPaint(hwnd, &ps);
            RECT client;
            GetClientRect(hwnd, &client);
            const int w = std::max(1, static_cast<int>(client.right - client.left));
            const int h = std::max(1, static_cast<int>(client.bottom - client.top));
            HDC memDc = CreateCompatibleDC(dc);
            HBITMAP bmp = CreateCompatibleBitmap(dc, w, h);
            HGDIOBJ oldBmp = SelectObject(memDc, bmp);
            Snapshot copy;
            {
                std::lock_guard<std::mutex> lock(s_Mutex);
                copy = s_Snapshot;
            }
            PaintSnapshot(memDc, w, h, copy);
            BitBlt(dc, 0, 0, w, h, memDc, 0, 0, SRCCOPY);
            SelectObject(memDc, oldBmp);
            DeleteObject(bmp);
            DeleteDC(memDc);
            EndPaint(hwnd, &ps);
            return 0;
        }
        case WM_ERASEBKGND:
            return 1;
        case WM_CLOSE:
            s_CloseRequested.store(true);
            DestroyWindow(hwnd);
            return 0;
        case WM_DESTROY:
            s_IsOpen.store(false);
            PostQuitMessage(0);
            return 0;
        default:
            return DefWindowProcW(hwnd, msg, wParam, lParam);
    }
}

void RunWindowThread() {
    HINSTANCE instance = GetModuleHandleW(nullptr);
    WNDCLASSEXW wc = {};
    wc.cbSize = sizeof(wc);
    wc.lpfnWndProc = CompanionWndProc;
    wc.hInstance = instance;
    wc.lpszClassName = WINDOW_CLASS;
    wc.hCursor = LoadCursorW(nullptr, reinterpret_cast<LPCWSTR>(IDC_ARROW));
    wc.hbrBackground = nullptr;
    RegisterClassExW(&wc);

    std::wstring title;
    int width = 960, height = 640;
    {
        std::lock_guard<std::mutex> lock(s_Mutex);
        title = ToWide(s_Title);
        width = s_Width;
        height = s_Height;
    }

    RECT rc = {0, 0, width, height};
    AdjustWindowRect(&rc, WS_OVERLAPPEDWINDOW, FALSE);
    HWND hwnd = CreateWindowExW(0, WINDOW_CLASS, title.c_str(), WS_OVERLAPPEDWINDOW | WS_VISIBLE, CW_USEDEFAULT,
                                CW_USEDEFAULT, rc.right - rc.left, rc.bottom - rc.top, nullptr, nullptr, instance,
                                nullptr);
    {
        std::lock_guard<std::mutex> lock(s_Mutex);
        s_Hwnd = hwnd;
        s_InitDone = true;
        s_IsOpen.store(hwnd != nullptr);
    }
    s_Ready.notify_all();

    if (hwnd != nullptr) {
        MSG msg;
        while (GetMessageW(&msg, nullptr, 0, 0) > 0) {
            TranslateMessage(&msg);
            DispatchMessageW(&msg);
        }
    }

    {
        std::lock_guard<std::mutex> lock(s_Mutex);
        s_Hwnd = nullptr;
        s_IsOpen.store(false);
    }
}

}  // namespace

bool IsSupported() { return true; }

bool Open(const std::string& title, int width, int height) {
    if (s_IsOpen.load()) {
        return true;
    }
    Close();
    s_CloseRequested.store(false);
    {
        std::lock_guard<std::mutex> lock(s_Mutex);
        s_Title = title;
        s_Width = std::max(480, width);
        s_Height = std::max(320, height);
        s_InitDone = false;
    }
    s_Thread = std::thread(RunWindowThread);
    s_ThreadStarted = true;
    std::unique_lock<std::mutex> lock(s_Mutex);
    s_Ready.wait(lock, [] { return s_InitDone; });
    return s_IsOpen.load();
}

void Close() {
    HWND hwnd = nullptr;
    {
        std::lock_guard<std::mutex> lock(s_Mutex);
        hwnd = s_Hwnd;
    }
    if (hwnd != nullptr) {
        PostMessageW(hwnd, MSG_CLOSE_WIN, 0, 0);
    }
    if (s_ThreadStarted && s_Thread.joinable()) {
        s_Thread.join();
    }
    s_ThreadStarted = false;
    s_IsOpen.store(false);
}

bool IsOpen() { return s_IsOpen.load(); }

void Update(const Snapshot& snapshot) {
    HWND hwnd = nullptr;
    {
        std::lock_guard<std::mutex> lock(s_Mutex);
        s_Snapshot = snapshot;
        hwnd = s_Hwnd;
    }
    if (hwnd != nullptr) {
        PostMessageW(hwnd, MSG_REFRESH, 0, 0);
    }
}

bool TakeCloseRequested() { return s_CloseRequested.exchange(false); }

}  // namespace companion
}  // namespace pce

#elif defined(PCE_USE_SDL3)

#include <SDL3/SDL.h>

namespace pce {
namespace companion {
namespace {

std::mutex s_Mutex;
SDL_Window* s_Window = nullptr;
SDL_Renderer* s_Renderer = nullptr;
std::atomic<bool> s_IsOpen{false};
std::atomic<bool> s_CloseRequested{false};
Snapshot s_Snapshot;

void SetColor(SDL_Renderer* renderer, uint32_t rgba) {
    SDL_SetRenderDrawColor(renderer, static_cast<Uint8>((rgba >> 24) & 0xff), static_cast<Uint8>((rgba >> 16) & 0xff),
                           static_cast<Uint8>((rgba >> 8) & 0xff), static_cast<Uint8>(rgba & 0xff));
}

void DrawBarSdl(SDL_Renderer* renderer, float x, float y, float w, float h, const char* label, int cur, int maxVal,
                uint32_t fill) {
    SDL_FRect bg = {x, y, w, h};
    SetColor(renderer, 0x1a1424ff);
    SDL_RenderFillRect(renderer, &bg);
    const float ratio = maxVal > 0 ? std::clamp(static_cast<float>(cur) / static_cast<float>(maxVal), 0.0f, 1.0f) : 0.0f;
    if (ratio > 0.0f) {
        SDL_FRect fg = {x + 2.0f, y + 2.0f, std::max(2.0f, (w - 4.0f) * ratio), h - 4.0f};
        SetColor(renderer, fill);
        SDL_RenderFillRect(renderer, &fg);
    }
    SetColor(renderer, 0x54486cff);
    SDL_RenderRect(renderer, &bg);
    char buf[64] = {};
    snprintf(buf, sizeof(buf), "%s %d/%d", label, cur, maxVal);
    SetColor(renderer, 0xfff8e8ff);
    SDL_RenderDebugText(renderer, x + 6.0f, y + 7.0f, buf);
}

void RenderSdlLocked(const Snapshot& snap) {
    if (s_Renderer == nullptr || s_Window == nullptr) {
        return;
    }
    int width = 960, height = 640;
    SDL_GetWindowSizeInPixels(s_Window, &width, &height);
    const float w = static_cast<float>(std::max(320, width));
    const float h = static_cast<float>(std::max(240, height));

    SetColor(s_Renderer, 0x161220ff);
    SDL_RenderClear(s_Renderer);

    const float pad = 16.0f;
    const float headerH = 92.0f;
    SDL_FRect header = {pad, pad, w - pad * 2.0f, headerH};
    SetColor(s_Renderer, 0x221c30ff);
    SDL_RenderFillRect(s_Renderer, &header);
    SetColor(s_Renderer, 0x746298ff);
    SDL_RenderRect(s_Renderer, &header);

    SetColor(s_Renderer, 0xffe88cff);
    SDL_RenderDebugText(s_Renderer, pad + 12.0f, pad + 12.0f, snap.title.c_str());
    SetColor(s_Renderer, 0x9ce0ffff);
    SDL_RenderDebugText(s_Renderer, w - pad - 180.0f, pad + 12.0f, snap.modeLabel.c_str());
    SetColor(s_Renderer, 0xd6cee8ff);
    SDL_RenderDebugText(s_Renderer, pad + 12.0f, pad + 32.0f, snap.subtitle.c_str());

    const float barW = std::max(100.0f, (w - pad * 2.0f - 48.0f) / 4.0f);
    DrawBarSdl(s_Renderer, pad + 12.0f, pad + 54.0f, barW, 24.0f, "HP", snap.hp, std::max(1, snap.maxHp), 0xd84450ff);
    DrawBarSdl(s_Renderer, pad + 20.0f + barW, pad + 54.0f, barW, 24.0f, "FP", snap.fp, std::max(1, snap.maxFp), 0xe89438ff);
    DrawBarSdl(s_Renderer, pad + 28.0f + barW * 2.0f, pad + 54.0f, barW, 24.0f, "SP", snap.ap, std::max(1, snap.maxAp), 0x54a5ffff);
    char wallet[64] = {};
    snprintf(wallet, sizeof(wallet), "C:%d St:%d Sh:%d", snap.coins, snap.starPieces, snap.shines);
    SetColor(s_Renderer, 0xffe680ff);
    SDL_RenderDebugText(s_Renderer, pad + 36.0f + barW * 3.0f, pad + 61.0f, wallet);

    const float bodyTop = pad + headerH + 12.0f;
    const float bodyH = std::max(100.0f, h - bodyTop - pad);
    const float radarW = snap.hasMapPos ? std::min(240.0f, std::max(140.0f, w * 0.25f)) : 0.0f;
    const float panelsW = std::max(160.0f, w - pad * 2.0f - (radarW > 0.0f ? radarW + 12.0f : 0.0f));

    if (snap.hasMapPos) {
        const float rx = pad + panelsW + 12.0f;
        SDL_FRect radar = {rx, bodyTop, radarW, bodyH};
        SetColor(s_Renderer, 0x141822ff);
        SDL_RenderFillRect(s_Renderer, &radar);
        SetColor(s_Renderer, 0x6c80a8ff);
        SDL_RenderRect(s_Renderer, &radar);
        const float cx = rx + radarW * 0.5f;
        const float cy = bodyTop + bodyH * 0.5f;
        const float scale = std::min(radarW, bodyH) / 140.0f;
        for (const MapMarker& m : snap.markers) {
            const float px = std::clamp(cx + (m.x - snap.mapX) * scale, rx + 6.0f, rx + radarW - 6.0f);
            const float py = std::clamp(cy + (m.z - snap.mapZ) * scale, bodyTop + 6.0f, bodyTop + bodyH - 6.0f);
            SDL_FRect dot = {px - 4.0f, py - 4.0f, 8.0f, 8.0f};
            SetColor(s_Renderer, m.color);
            SDL_RenderFillRect(s_Renderer, &dot);
        }
        SDL_FRect me = {cx - 5.0f, cy - 5.0f, 10.0f, 10.0f};
        SetColor(s_Renderer, 0xff6054ff);
        SDL_RenderFillRect(s_Renderer, &me);
    }

    const size_t count = snap.panels.size();
    if (count > 0) {
        const int cols = (snap.splitView || count >= 2) ? 2 : 1;
        const int rows = static_cast<int>((count + cols - 1) / cols);
        const float gap = 12.0f;
        const float cardW = std::max(80.0f, (panelsW - gap * (cols - 1)) / cols);
        const float cardH = std::max(60.0f, (bodyH - gap * (rows - 1)) / rows);
        for (size_t i = 0; i < count; i++) {
            const int col = static_cast<int>(i % cols);
            const int row = static_cast<int>(i / cols);
            const float cx = pad + col * (cardW + gap);
            const float cy = bodyTop + row * (cardH + gap);
            SDL_FRect card = {cx, cy, cardW, cardH};
            SetColor(s_Renderer, 0x201a2eff);
            SDL_RenderFillRect(s_Renderer, &card);
            SetColor(s_Renderer, (snap.splitView && col == 1) ? 0x54a5ffff : 0x6c5c90ff);
            SDL_RenderRect(s_Renderer, &card);
            SetColor(s_Renderer, (snap.splitView && col == 1) ? 0x82c8ffff : 0xffe084ff);
            SDL_RenderDebugText(s_Renderer, cx + 10.0f, cy + 10.0f, snap.panels[i].heading.c_str());
            float ly = cy + 28.0f;
            for (const Line& line : snap.panels[i].lines) {
                if (ly + 14.0f > cy + cardH - 6.0f) {
                    break;
                }
                SetColor(s_Renderer, line.color);
                SDL_RenderDebugText(s_Renderer, cx + 10.0f, ly, line.text.c_str());
                ly += 14.0f;
            }
        }
    }

    SDL_RenderPresent(s_Renderer);
}

}  // namespace

bool IsSupported() { return true; }

bool Open(const std::string& title, int width, int height) {
    if (s_IsOpen.load()) {
        return true;
    }
    bool ok = false;
    s_CloseRequested.store(false);
    pce::gfx::RunOnMainThread([&] {
        if (s_Window != nullptr) {
            ok = true;
            return;
        }
        SDL_Window* win = nullptr;
        SDL_Renderer* ren = nullptr;
        if (SDL_CreateWindowAndRenderer(title.c_str(), std::max(480, width), std::max(320, height),
                                        SDL_WINDOW_RESIZABLE, &win, &ren)) {
            s_Window = win;
            s_Renderer = ren;
            s_IsOpen.store(true);
            ok = true;
        } else {
            fprintf(stderr, "[companion] SDL_CreateWindowAndRenderer failed: %s\n", SDL_GetError());
        }
    });
    return ok;
}

void Close() {
    if (!s_IsOpen.load() && s_Window == nullptr) {
        return;
    }
    pce::gfx::RunOnMainThread([&] {
        if (s_Renderer != nullptr) {
            SDL_DestroyRenderer(s_Renderer);
            s_Renderer = nullptr;
        }
        if (s_Window != nullptr) {
            SDL_DestroyWindow(s_Window);
            s_Window = nullptr;
        }
        s_IsOpen.store(false);
    });
}

bool IsOpen() { return s_IsOpen.load(); }

void Update(const Snapshot& snapshot) {
    if (!s_IsOpen.load()) {
        return;
    }
    {
        std::lock_guard<std::mutex> lock(s_Mutex);
        s_Snapshot = snapshot;
    }
    pce::gfx::RunOnMainThread([&] {
        if (!s_IsOpen.load() || s_Window == nullptr) {
            return;
        }
        Snapshot copy;
        {
            std::lock_guard<std::mutex> lock(s_Mutex);
            copy = s_Snapshot;
        }
        RenderSdlLocked(copy);
    });
}

bool TakeCloseRequested() { return s_CloseRequested.exchange(false); }

}  // namespace companion
}  // namespace pce

#else

namespace pce {
namespace companion {
bool IsSupported() { return false; }
bool Open(const std::string&, int, int) { return false; }
void Close() {}
bool IsOpen() { return false; }
void Update(const Snapshot&) {}
bool TakeCloseRequested() { return false; }
}  // namespace companion
}  // namespace pce

#endif
