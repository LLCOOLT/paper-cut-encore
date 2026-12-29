// Paper Cut's "Keep game speed when graphics lag": leaves out pictures while the game is behind the real time. A frame without
// its picture takes next to no time, so the game catches up with it. The game's rules don't know whether a frame was shown.
#include <stdio.h>
#include <stdlib.h>

#include <algorithm>
#include <chrono>
#include <thread>

#include "encore/picture_events.h"
#include "framework/kit.h"
#include "game_speed/game_speed.h"
#include "paper_cut/comfort_setting.h"
#include "port/speed.h"
#include "port/toggles.h"
#include "replays/video.h"

namespace {

typedef std::chrono::steady_clock Clock;

const f32 FRAME = 1000.0f / 30.0f;
// A display of 59.94 turns a second makes each frame a little longer: that is no lag (Paper Cut's own margin).
const f32 MARGIN = FRAME * 0.02f;
const f32 PAUSE = 250.0f;    // longer than this was a room being loaded or the like, which nothing makes up for
const f32 BEHIND_MAX = 4.0f * FRAME;
const s32 LEFT_OUT_MAX = 3;  // in a row: seven and a half pictures a second always stay

f32 s_Behind;  // milliseconds
s32 s_LeftOut;

const pce::paper_cut::Setting s_KeepsSpeed("keep_game_speed");

/** A console never leaves one out, a video has them all, and a faster game leaves out its own. */
bool IsWanted() {
    return s_KeepsSpeed.IsOn() && portConsoleAccurate() == 0 && portSpeedActive() == 0 && !pce::replays::IsVideoBusy();
}

/** PCE_SLOW_PICTURES=50: each picture takes so many milliseconds longer, as with a slow graphics card; a line a second says how it goes. */
void TestSlowPictures(bool isLeftOut) {
    static const int s_Slow = getenv("PCE_SLOW_PICTURES") != nullptr ? atoi(getenv("PCE_SLOW_PICTURES")) : 0;
    if (s_Slow <= 0) {
        return;
    }
    static Clock::time_point s_Since = Clock::now();
    static int s_Steps = 0, s_Pictures = 0;
    s_Steps++;
    s_Pictures += isLeftOut ? 0 : 1;
    if (!isLeftOut) {
        std::this_thread::sleep_for(std::chrono::milliseconds(s_Slow));
    }
    const f32 passed = std::chrono::duration<f32>(Clock::now() - s_Since).count();
    if (passed >= 1.0f) {
        fprintf(stderr, "[keep speed] %.1f steps and %.1f pictures a second\n", s_Steps / passed, s_Pictures / passed);
        s_Since = Clock::now();
        s_Steps = s_Pictures = 0;
    }
}

pce::features::EachFrame s_Frame([] {
    static Clock::time_point s_Last = Clock::now();
    const Clock::time_point now = Clock::now();
    const f32 passed = std::chrono::duration<f32, std::milli>(now - s_Last).count();
    s_Last = now;
    // A frame that was made longer on purpose is not late.
    const bool wasHeld = game_speed::TakeWasHeld();
    if (!IsWanted() || wasHeld || passed > PAUSE) {
        s_Behind = 0.0f;
        s_LeftOut = 0;
        return;
    }
    const f32 late = passed - FRAME;
    s_Behind = std::clamp(s_Behind + (late > 0.0f && late < MARGIN ? 0.0f : late), 0.0f, BEHIND_MAX);
});

}  // namespace

bool pce_LeavesPictureOut() {
    const bool isLeftOut = s_Behind >= FRAME && s_LeftOut < LEFT_OUT_MAX;
    s_LeftOut = isLeftOut ? s_LeftOut + 1 : 0;
    TestSlowPictures(isLeftOut);
    return isLeftOut;
}
