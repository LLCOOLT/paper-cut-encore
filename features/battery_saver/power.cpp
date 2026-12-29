#include "battery_saver.h"

#ifdef _WIN32
// From the headers of Windows, which don't go together with the ones the game's files are built with.
struct PowerStatus {
    unsigned char line, battery, percent, saver;
    unsigned long seconds, secondsWhenFull;
};
extern "C" __declspec(dllimport) int __stdcall GetSystemPowerStatus(PowerStatus* status);
#elif defined(PCE_USE_SDL3)
#include <SDL3/SDL_power.h>
#endif

bool battery_saver::IsOnBattery() {
#ifdef _WIN32
    PowerStatus status = {};
    return GetSystemPowerStatus(&status) != 0 && status.line == 0;
#elif defined(PCE_USE_SDL3)
    int seconds = 0, percent = 0;
    return SDL_GetPowerInfo(&seconds, &percent) == SDL_POWERSTATE_ON_BATTERY;
#else
    return false;
#endif
}

int battery_saver::GetBatteryPercent() {
#ifdef _WIN32
    PowerStatus status = {};
    const unsigned char NO_BATTERY = 128;
    if (GetSystemPowerStatus(&status) == 0 || (status.battery & NO_BATTERY) != 0 || status.percent > 100) {
        return -1;
    }
    return status.percent;
#elif defined(PCE_USE_SDL3)
    int seconds = 0, percent = -1;
    const SDL_PowerState state = SDL_GetPowerInfo(&seconds, &percent);
    if (state == SDL_POWERSTATE_NO_BATTERY || state == SDL_POWERSTATE_UNKNOWN || state == SDL_POWERSTATE_ERROR ||
        percent < 0 || percent > 100) {
        return -1;
    }
    return percent;
#else
    return -1;
#endif
}
