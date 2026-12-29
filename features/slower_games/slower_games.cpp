// Some games within the game at a slower pace. The game counts each of its frames as a thirtieth of a second whatever time
// it really took, so waiting longer between them slows everything alike, clocks included, and changes no rule. The picture
// moves in fewer steps then.
#include <math.h>
#include <string.h>

#include <algorithm>
#include <chrono>

#include "as/context.h"
#include "as/manager.h"
#include "encore/feature_events.h"
#include "encore/features.h"
#include "framework/kit.h"
#include "framework/mode.h"
#include "game_speed/game_speed.h"
#include "hud/hud.h"
#include "paper_cut/comfort_setting.h"
#include "pouch/pouch.h"
#include "snd/bgm.h"
#include "wld/fld/manager.h"

static const pce::paper_cut::Setting s_DanceSetting("minigame_dance_speed");
static const pce::paper_cut::Setting s_ParlorSetting("minigame_parlor_speed");
static const pce::paper_cut::Setting s_BowserSetting("minigame_bowser_speed");
static const pce::paper_cut::Setting s_TimersSetting("countdown_more_time");

namespace snd {
namespace bgm {
void SetPitch(f32 pitch, f32 fade);
}  // namespace bgm
}  // namespace snd

namespace {

typedef std::chrono::steady_clock Clock;

using game_speed::FULL_SPEED;
// A count-down that is started again after a game over goes on with what was left of it, which is not doubled again.
const s32 LONGEST_COUNT_DOWN = 600000;

bool s_IsDance;

/** Paper Cut's choices: 0 is the full speed, and each one after it a tenth less. */
s32 GetPercent(const pce::paper_cut::Setting& speed) { return FULL_SPEED - 10 * std::clamp(speed.Get(), 0, 5); }

/** The dance's function that counts its beats runs as long as the dance. (A running script has the name of its file, not of its function.) */
bool IsDancing(const std::string& map) {
    if (map != "aji_17" || as::g_Manager == nullptr) {
        return false;
    }
    for (as::Context* context : as::g_Manager->m_ContextLists) {
        for (; context != nullptr; context = context->m_Next) {
            if (context->m_State != as::Context::STATE_RUNNING || context->m_ScriptContext == nullptr) {
                continue;
            }
            for (asUINT level = 0; level < context->m_ScriptContext->GetCallstackSize(); level++) {
                const asIScriptFunction* const function = context->m_ScriptContext->GetFunction(level);
                if (function != nullptr && strcmp(function->GetName(), "dance_time_update") == 0) {
                    return true;
                }
            }
        }
    }
    return false;
}

s32 GetSpeed() {
    s_IsDance = false;
    if (!pce::hud::IsInGame() || wld::fld::g_Manager->isBattle()) {
        return FULL_SPEED;
    }
    const std::string map = pouch::g_PouchData->mapName.c_str();
    if (IsDancing(map)) {
        s_IsDance = true;
        return GetPercent(s_DanceSetting);
    }
    if (pce::features::IsModeOn()) {
        return FULL_SPEED;
    }
    if (map.compare(0, 4, "yuu_") == 0) {
        return GetPercent(s_ParlorSetting);
    }
    // The first two rooms are the castle, where scenes play and nothing is run or jumped through.
    if (map.compare(0, 4, "kpa_") == 0 && map != "kpa_00" && map != "kpa_01") {
        return GetPercent(s_BowserSetting);
    }
    return FULL_SPEED;
}

/** The dance goes by the beats of its music, so the music has to be as slow. A pitch of -1 is half the speed. */
void SetMusicSpeed(s32 speed) {
    static bool s_IsSlowed = false;
    if (speed < FULL_SPEED) {
        snd::bgm::SetPitch(log2f(static_cast<f32>(speed) / FULL_SPEED), 0.0f);
        s_IsSlowed = true;
    } else if (s_IsSlowed) {
        snd::bgm::SetPitch(0.0f, 0.0f);
        s_IsSlowed = false;
    }
}

pce::features::EachFrame s_Frame([] {
    static Clock::time_point s_Last;
    const s32 speed = GetSpeed();
    SetMusicSpeed(s_IsDance ? speed : FULL_SPEED);
    game_speed::HoldFrame(s_Last, speed);
    s_Last = Clock::now();
});

}  // namespace

s32 pce_GetCountDownTime(s32 milliseconds) {
    // The falling ceiling of Hooktail Castle has a count-down as long as its movement, which would not wait for it.
    if (!s_TimersSetting.IsOn() || pouch::g_PouchData->mapName == "gon_07") {
        return milliseconds;
    }
    return std::max(milliseconds, std::min(milliseconds * 2, LONGEST_COUNT_DOWN));
}
