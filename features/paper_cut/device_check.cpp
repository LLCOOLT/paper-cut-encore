// What Paper Cut's Device check (extern/paper_cut, port/device_check.h) asks of this game: when there is play to measure,
// and which of this game's settings cost the graphics card most.
#include "port/device_check.h"

#include <iterator>

#include "framework/settings.h"
#include "hud/hud.h"
#include "photo_mode/photo_mode.h"
#include "port/replay.h"
#include "port/settings.h"
#include "port/statesync.h"

namespace {

using namespace pce;

/** A setting of Paper Cut's or an option of this game's own: its value without the cost, and a bit for each that costs less still. */
const struct {
    const char* key;
    int light;
    unsigned lighter;
} COSTLY[] = {
    {"picture_size", 0, 1u << 1 | 1u << 2}, {"pictures_a_second", 0, 0}, {"stereo_3d", 0, 0},
    {"post_filter", 0, 0},                  {"aniso", 0, 0},             {"picture_quality.quality", 2, 0},
};
const size_t COUNT = std::size(COSTLY);

int s_Own[COUNT];
bool s_IsCostly[COUNT];

int Begin() {
    int isAny = 0;
    for (size_t i = 0; i < COUNT; i++) {
        const int* const setting = portSettingsFind(COSTLY[i].key);
        s_Own[i] = setting != nullptr ? *setting : features::GetSetting(COSTLY[i].key);
        s_IsCostly[i] = (setting != nullptr || features::FindOption(COSTLY[i].key) != nullptr) && s_Own[i] != COSTLY[i].light &&
                        (COSTLY[i].lighter >> s_Own[i] & 1) == 0;
        isAny |= s_IsCostly[i] ? 1 : 0;
    }
    return isAny;
}

void SetCostly(int isOff) {
    for (size_t i = 0; i < COUNT; i++) {
        if (!s_IsCostly[i]) {
            continue;
        }
        const int value = isOff != 0 ? COSTLY[i].light : s_Own[i];
        if (int* const setting = portSettingsFind(COSTLY[i].key)) {
            *setting = value;
        } else {
            features::SetSetting(COSTLY[i].key, value);
        }
    }
    portSettingsApply();
}

// (an option is written as it is set; the page writes Paper Cut's own)
const PortDeviceCheckGame GAME = {30, Begin, SetCostly, [] {}, [](int isOn) { photo_mode::HoldGame(isOn != 0); }};

[[maybe_unused]] const bool s_IsSet = [] {
    gPortDeviceCheckGame = &GAME;
    return true;
}();

}  // namespace

extern "C" int portDeviceCheckPlayable(void) {
    if (portStateSyncOn() != 0 || portReplayActive() != 0) {
        return 2;
    }
    return hud::IsFieldFree() || hud::IsInBattle() ? 1 : 0;
}
