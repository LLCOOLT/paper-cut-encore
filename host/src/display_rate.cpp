// The rate of the display that the window is on.

#include "display_rate.h"

#include <atomic>
#include <chrono>

#include "pce/window.h"
#include "vulkan/renderer.h"

#if defined(_WIN32)
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#elif defined(PCE_USE_SDL3)
#include <SDL3/SDL_video.h>
#endif

namespace pce {
namespace host {

static float Ask() {
    void* window = vk::Renderer::Get().window;
    if (window == nullptr) {
        return 0.0f;
    }
    float rate = 0.0f;
#if defined(_WIN32)
    MONITORINFOEXW monitor = {};
    monitor.cbSize = sizeof(monitor);
    DEVMODEW mode = {};
    mode.dmSize = sizeof(mode);
    if (GetMonitorInfoW(MonitorFromWindow(static_cast<HWND>(window), MONITOR_DEFAULTTONEAREST), &monitor) &&
        EnumDisplaySettingsW(monitor.szDevice, ENUM_CURRENT_SETTINGS, &mode) && mode.dmDisplayFrequency > 1) {
        rate = static_cast<float>(mode.dmDisplayFrequency);
    }
#elif defined(PCE_USE_SDL3)
    const SDL_DisplayMode* mode = SDL_GetCurrentDisplayMode(SDL_GetDisplayForWindow(static_cast<SDL_Window*>(window)));
    rate = mode != nullptr ? mode->refresh_rate : 0.0f;
#endif
    // The system tells 59 for 59.94, and 59.94 of 60 a second would lose a picture every few seconds for nothing.
    for (const float usual : {30.0f, 60.0f, 90.0f, 120.0f, 144.0f, 165.0f, 240.0f}) {
        rate = rate > usual - 1.1f && rate < usual + 0.6f ? usual : rate;
    }
    return rate;
}

float GetDisplayRate() {
    using Clock = std::chrono::steady_clock;
    static std::atomic<float> s_Rate{0.0f};
    static std::atomic<int64_t> s_Next{0};
    const int64_t now = std::chrono::duration_cast<std::chrono::milliseconds>(Clock::now().time_since_epoch()).count();
    int64_t next = s_Next;
    if (now >= next && s_Next.compare_exchange_strong(next, now + 3000)) {
        s_Rate = Ask();
    }
    return s_Rate;
}

}  // namespace host
}  // namespace pce
