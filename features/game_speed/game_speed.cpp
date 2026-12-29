// The game at 50 to 90 percent of its speed. The music goes on as it is, and the picture moves in fewer steps.
#include "game_speed.h"

#include <algorithm>
#include <thread>

#include "framework/kit.h"
#include "hud/hud.h"
#include "paper_cut/comfort_setting.h"
#include "port/statesync.h"

bool pce_IsFastForward();  // features/fast_forward

typedef std::chrono::steady_clock Clock;

static bool s_WasHeld;
static f32 s_HeldTime;

void game_speed::HoldFrame(Clock::time_point start, s32 percent) {
    // Who holds the button for fast-forward wants just that, for as long.
    if (percent <= 0 || percent >= FULL_SPEED || pce_IsFastForward()) {
        return;
    }
    // The game's own waiting for the display is within this time, so it adds nothing to it.
    const Clock::time_point now = Clock::now();
    std::this_thread::sleep_until(start + std::chrono::microseconds(1000000 / 30 * FULL_SPEED / std::max(percent, 10)));
    s_WasHeld = true;
    s_HeldTime += std::chrono::duration<f32, std::milli>(Clock::now() - now).count();
}

f32 game_speed::TakeHeldTime() {
    const f32 time = s_HeldTime;
    s_HeldTime = 0.0f;
    return time;
}

bool game_speed::TakeWasHeld() {
    const bool wasHeld = s_WasHeld;
    s_WasHeld = false;
    return wasHeld;
}

static const pce::paper_cut::Setting s_Speed("slow_speed"), s_IsBattleOnly("slow_speed_battle");

static pce::features::EachFrame s_Frame([] {
    static Clock::time_point s_Last;
    // (online both games keep the same pace)
    const bool isSlow = pce::hud::IsInGame() && !portStateSyncOn() && (!s_IsBattleOnly.IsOn() || pce::hud::IsInBattle());
    // Paper Cut's choices: 0 is the full speed, and each one after it a tenth less.
    game_speed::HoldFrame(s_Last, game_speed::FULL_SPEED - (isSlow ? 10 * std::clamp(s_Speed.Get(), 0, 5) : 0));
    s_Last = Clock::now();
});
