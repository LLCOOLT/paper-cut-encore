// Console-accurate mode: enforces authentic vanilla gameplay defaults when enabled (disables bag expansion,
// auto action assists, battle retry, and other gameplay-altering enhancements) and shows a subtle badge.
#include "encore/features.h"
#include "framework/kit.h"
#include "framework/settings.h"
#include "hud/hud.h"
#include "port/settings.h"

namespace pce {
namespace console_accurate {
namespace {

struct Guard {
    const char* key;
    int vanilla;
};

const Guard kGuards[] = {
    {"partner_care.never_zero", 0},
};
// Those that are Paper Cut's settings.
const Guard kSettings[] = {
    {"bigger_bag", 2},  // the game's own size
    {"gameover_retry", 0},
    {"battle_retry", 0},
    {"ac_attack_assist", 0},
    {"ac_guard_assist", 0},
    {"auto_win_weak", 0},
};

void Enforce() {
    if (pce_GetOption("console_accurate.on") == 0) {
        return;
    }
    for (const Guard& g : kGuards) {
        if (features::FindOption(g.key) != nullptr && pce_GetOption(g.key) != g.vanilla) {
            features::SetSetting(g.key, g.vanilla);
        }
    }
    for (const Guard& g : kSettings) {
        int* const value = portSettingsFind(g.key);
        if (value != nullptr && *value != g.vanilla) {
            *value = g.vanilla;
            portSettingsSaveSoon();
        }
    }
}

features::EachFrame s_Frame(Enforce);

void Paint(hud::Canvas& canvas) {
    if (pce_GetOption("console_accurate.on") == 0 || !hud::IsInGame()) {
        return;
    }
    hud::TextStyle s;
    s.size = 20.0f;
    s.align = hud::ALIGN_RIGHT;
    s.color = 0xffe8a0ff;
    canvas.plate(hud::WIDTH - 28.0f, 22.0f, hud::GetText("CONSOLE_ACCURATE_BADGE"), s, 0x201820c8);
}

hud::Painter s_Painter(Paint);

}  // namespace
}  // namespace console_accurate
}  // namespace pce
