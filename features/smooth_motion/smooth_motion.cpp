// Display > Pictures a second: asks the window's side for pictures between the game's (docs/FRAME_INTERPOLATION.md says how they are made).
// Paper Cut's own row names the GameCube game's rates and is left out (paper_cut/device_not_here.cpp).
#include "battery_saver/battery_saver.h"
#include "encore/picture_events.h"
#include "framework/kit.h"
#include "pce/display.h"
#include "port/settings.h"
#ifdef __ANDROID__
#include "port/android_pc.h"
#endif
#include "wld/btl/ac.h"
#include "wld/btl/battle.h"

namespace {

const char* const RATES[] = {"30 (the game's)", "60", "90", "120", "144", "165", "240", "The display's"};
const float PICTURES[] = {0.0f, 60.0f, 90.0f, 120.0f, 144.0f, 165.0f, 240.0f, -1.0f};

int* const s_Rate = portSettingsDeclare("pictures_a_second", 0, 0, 7);

[[maybe_unused]] const bool s_IsAdded = [] {
    portSettingsAddChoice("Display", "Pictures a second",
                          "Smoother motion on faster screens: more pictures are drawn between the game's 30. They reach the "
                          "screen a moment later, and the graphics card works harder. Not with Battery saver.",
                          0, "pictures_a_second", RATES, 8, "frame rate fps hz 60 90 120 144 165 240 smooth motion interpolation");
    return true;
}();

pce::features::EachFrame s_Frame([] {
    pce::gfx::SetPictureRate(battery_saver::IsPlain() ? 0.0f : PICTURES[*s_Rate]);
#ifdef __ANDROID__
    // Many phones stay at 60 pictures a second until an app asks their display for more. (it passes on changes only)
    static const char* const DISPLAY[] = {"60", "60", "90", "120", "144", "165", "240", "display"};
    portAndroidFrameRate(DISPLAY[battery_saver::IsPlain() ? 0 : *s_Rate]);
#endif
});

}  // namespace

// An action command's lamps, buttons and counted presses are whole numbers here, and its needles and bars are not: a frame in which one
// of the first changes is shown without pictures before it, so that no lamp is lit before the moment that presses are judged by.
void pce_NoteCues() {
    static uint64_t s_Last = 0;
    uint64_t now = 0;
    if (wld::btl::g_BattleWork != nullptr && wld::btl::g_BattleWork->m_AC != nullptr) {
        const wld::btl::ACWork& ac = *wld::btl::g_BattleWork->m_AC;
        const auto add = [&now](uint32_t value) { now = (now ^ value) * 0x100000001b3ull + 1; };
        add(ac.m_Step);
        add(ac.m_Result);
        add(ac.m_ResultAC);
        add(ac.m_ResultACDefence);
        add(ac.m_ResultCountAC);
        add(ac.m_DispFlags);
        add(ac.m_TimingFlags);
        for (const s32 value : ac.m_OutputParams) {
            add(value);
        }
    }
    if (now != s_Last) {
        s_Last = now;
        pce::gfx::HoldPicture();
    }
}
