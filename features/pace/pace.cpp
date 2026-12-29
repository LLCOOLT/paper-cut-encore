#include "pace/pace.h"

#include <algorithm>
#include <cmath>

namespace {

// The game takes steps of up to four 60ths of a second by itself (sys::time::Manager::m_MaxFrameStep), so its rules
// and animations are made for that much and no more.
const f32 MAX_STEP = 4.0f;

f32 s_Pace = 1.0f;

}  // namespace

f32 pce_GetPace(f32 step) {
    const f32 wanted = std::max(pce::features::GetBattlePace(), pce::features::GetMomentPace());
    s_Pace = std::max(1.0f, std::min(wanted, step > 0.0f ? MAX_STEP / step : 1.0f));
    return s_Pace;
}

s32 pce_StretchGuard(s32 frames) { return static_cast<s32>(std::lround(static_cast<f32>(frames) * s_Pace)); }
