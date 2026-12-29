// Measures each frame. Paper Cut's Performance overlay draws the graph (settings/features/perf_overlay.cpp).
#include "frame_times.h"

#include <algorithm>
#include <chrono>

#include "framework/kit.h"
#include "game_speed/game_speed.h"
#include "pce/display.h"

namespace {

const f32 GOAL = 1000.0f / 30.0f;  // the game shows 30 frames a second

frame_times::Frame s_Last;

pce::features::EachFrame s_Frame([] {
    typedef std::chrono::steady_clock Clock;
    static Clock::time_point s_Before = Clock::now();
    const Clock::time_point now = Clock::now();
    s_Last.milliseconds = std::chrono::duration<f32, std::milli>(now - s_Before).count();
    s_Before = now;
    // The wait is that of the last picture, which another thread shows: near enough for a mean, not for a single frame.
    s_Last.work = std::max(s_Last.milliseconds - pce::gfx::GetPaceWait(), 0.0f);
    const f32 held = game_speed::TakeHeldTime();
    s_Last.needed = held > 0.0f ? std::max(s_Last.milliseconds - held, std::min(s_Last.milliseconds, GOAL)) : s_Last.milliseconds;
    s_Last.work = std::max(s_Last.work - held, 0.0f);
});

}  // namespace

const frame_times::Frame& frame_times::GetLast() { return s_Last; }
