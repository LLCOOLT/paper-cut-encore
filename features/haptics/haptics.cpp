// Tells Paper Cut's "Controller haptics" (settings/features/haptics.cpp) of the commands with a gauge. The timed presses are
// told by features/battle_cues, which knows when each is due.
#include "haptics.h"

#include <math.h>

#include <algorithm>

#include "coop/coop.h"
#include "port/ac_cue.h"
#include "wld/btl/ac.h"
#include "wld/btl/ac/constants.h"
#include "wld/btl/battle.h"

// The commands' own frames, by which it is told which one runs.
namespace wld {
namespace btl {
namespace ac {
s32 KeepLeftMain();
s32 GaugeTimingMain();
s32 GaugeTiming2Main();
s32 PowerGaugeMain();
s32 PowerGaugeLv2Main();
s32 AirGaugeMain();
s32 RepeatDlyMain();
s32 RepeatDlyLvMain();
s32 ShotTargetMain();
}  // namespace ac
}  // namespace btl
}  // namespace wld

using namespace wld::btl;

namespace {

pce::haptics::Gauge s_Last;

s32 CountReached(f32 gauge, const s32* starts, s32 count) {
    s32 level = 0;
    while (level < count && gauge >= static_cast<f32>(starts[level])) {
        level++;
    }
    return level;
}

}  // namespace

pce::haptics::Gauge pce::haptics::ReadGauge() {
    Gauge gauge;
    const ACWork* const ac = g_BattleWork != nullptr ? g_BattleWork->m_AC : nullptr;
    if (ac == nullptr || ac->m_MainFunc == nullptr || ac->m_Step < AC_STEP_START || ac->m_Result != ac::ACSTATUS_WAIT) {
        return gauge;
    }
    const auto main = ac->m_MainFunc;
    const s32* const params = ac->m_Params;
    if (main == ac::KeepLeftMain) {  // the hammer: a light after the other, and to let go at the last, the star
        gauge.level = std::max(ac->m_KeepLeftLights - 1, 0);
        gauge.isInside = ac->m_KeepLeftLights == params[ac::ACPARAM_STICKKEEPLEFT_COUNT_MAX] + 1 &&
                         ac->m_KeepLeftStarTime <= static_cast<f32>(params[ac::ACPARAM_STICKKEEPLEFT_SUCCESS_FRAME]);
    } else if (main == ac::GaugeTimingMain) {
        gauge.isInside = ac->m_StickHeld && ac->m_StickTime > 0.0f;
    } else if (main == ac::GaugeTiming2Main) {
        const f32 rate = ac->m_TimingDuration > 0 ? 100.0f / ac->m_TimingDuration : 0.0f;
        for (s32 i = 0; i < params[2] && i < 8; i++) {
            if (ac->m_TimingKeyResult[i] == 0) {
                gauge.isInside = fabsf(ac->m_TimingGauge - ac->m_TimingKeyPos[i]) <= 2.0f * rate;
                break;
            }
        }
    } else if (main == ac::PowerGaugeMain) {
        gauge.isInside = ac->m_PowerGauge >= static_cast<f32>(std::min(params[4] + 1, 100));
    } else if (main == ac::PowerGaugeLv2Main) {
        gauge.level = ac->m_OutputParams[ac::ACOUTPUTPARAM_POWERGAUGELV2_LV];
        gauge.isInside = params[4] > 0 && gauge.level >= params[4];
    } else if (main == ac::AirGaugeMain) {
        const s32 count = std::clamp(params[2] - 1, 0, 4);
        gauge.level = CountReached(ac->m_AirGauge, &params[3], count);
        gauge.isInside = count > 0 && gauge.level == count;
    } else if (main == ac::RepeatDlyMain) {
        gauge.isInside = ac->m_MashGoal > 0.0f && ac->m_MashGauge >= ac->m_MashGoal;
        gauge.level = ac->m_MashGauge >= 100.0f ? 1 : 0;
    } else if (main == ac::RepeatDlyLvMain) {
        gauge.isInside = params[6] > 0 && ac->m_RepeatLvGauge >= static_cast<f32>(params[6]);
        gauge.level = ac->m_RepeatLvGauge >= 100.0f ? 1 : 0;
    } else if (main == ac::ShotTargetMain) {
        gauge.isInside = ac->m_ShotOnTarget;
    } else {
        return gauge;
    }
    gauge.command = ac->m_Unit;
    return gauge;
}

void pce::haptics::Update() {
    const Gauge gauge = ReadGauge();
    // (what it begins with is nothing new)
    if (gauge.command != nullptr && gauge.command == s_Last.command) {
        if (gauge.isInside && !s_Last.isInside) {
            pce::coop::TellController(pce::coop::GetTurnPlayer(), PORT_HAPTICS_ZONE);
        } else if (gauge.level > s_Last.level) {
            pce::coop::TellController(pce::coop::GetTurnPlayer(), PORT_HAPTICS_TICK);
        }
    }
    s_Last = gauge;
}

void pce_HapticsTimingFrame(bool) {}
void pce_HapticsTimingJudged(const char*, s32) {}
void pce_HapticsGauge(bool, bool) {}  // (all of them are read above)
