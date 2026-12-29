// Paper Cut's Battery saver: the world at half its size, and only the pictures the game draws by itself, 30 in a second. A hot
// phone takes the same two steps by itself, one after the other, until it has cooled (port/thermal.h).
#include "battery_saver.h"

#include "framework/kit.h"
#include "gfx/manager.h"
#include "paper_cut/comfort_setting.h"
#include "port/remake_tiers.h"
#include "port/statesync.h"
#include "port/thermal.h"

namespace {

enum { WHEN_OFF, WHEN_BATTERY, WHEN_ALWAYS };  // the order of the setting's choices
const s32 LOOK_AFTER = 150;                    // frames between two looks at the battery

const pce::paper_cut::Setting s_When("battery_saver");
bool s_IsSaving = false;

bool WantsSaving() {
    static s32 s_Wait = 0;
    static bool s_IsOnBattery = false;
    const s32 when = s_When.Get();
    if (when == WHEN_OFF || portStateSyncOn() != 0) {
        s_Wait = 0;
        return false;
    }
    if (when != WHEN_BATTERY) {
        s_Wait = 0;
        return true;
    }
    if (--s_Wait <= 0) {
        s_Wait = LOOK_AFTER;
        s_IsOnBattery = battery_saver::IsOnBattery();
    }
    return s_IsOnBattery;
}

pce::features::EachFrame s_Frame([] {
    portThermalPoll();
    const bool wants = WantsSaving() || portThermalStep() >= PORT_THERMAL_STEP_SAVER;
    if (wants != s_IsSaving && gfx::g_Manager != nullptr) {
        s_IsSaving = wants;
        gfx::g_Manager->startup();  // asks for the picture's size anew (sharpness)
    }
});

}  // namespace

bool battery_saver::IsSaving() { return s_IsSaving; }
bool battery_saver::IsPlain() { return s_IsSaving || portThermalStep() >= PORT_THERMAL_STEP_LIGHTER; }
