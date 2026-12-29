#include "hold_spring.h"

#include <algorithm>

#include "encore/features.h"
#include "encore/lent_moves.h"
#include "hid/manager.h"
#include "paper_cut/comfort_setting.h"
#include "pouch/pouch.h"
#include "sys/time/manager.h"
#include "wld/chr/pera_model.h"
#include "wld/fld/player/player.h"

static const pce::paper_cut::Setting s_JumpSetting("hold_spring");

namespace {

// In sixtieths of a second, as the game's own field timer counts.
const f32 HOLD_TIME = 12.0f;    // until it is the Spring Jump
const f32 LEVEL_TIME = 20.0f;  // for each of its levels, which are a turn of the stick apart

bool s_IsWaiting = false;  // the button is down, and whether for long isn't known yet
f32 s_WaitTime = 0.0f;
bool s_IsHeld = false;     // the Spring Jump that is being charged began by holding
f32 s_ChargeTime = 0.0f;
bool s_IsFull = false;     // the jump that goes up is a tap's

f32 GetFrameTime() { return sys::time::g_TimeManager->m_Timers[sys::time::TIMER_FIELD].m_Rate; }

bool CanSpringJump(const wld::fld::player::Player& player) {
    const wld::fld::player::PlayerState* state = static_cast<const wld::fld::player::PlayerState*>(player.m_StateManager->m_Current);
    // What keeps Mario from jumping keeps him from this too: others than Mario, a lesson, a scene that has begun.
    if (((player.m_Key.keys.mask | player.m_Key.modeMask | player.m_Key.disabled) & wld::fld::player::KEY_JUMP) != 0 ||
        !const_cast<wld::fld::player::Player&>(player).isFree()) {
        return false;
    }
    return state != nullptr && state->m_Id == wld::fld::player::STATE_STAY && (pouch::g_PouchData->getBootsLv() == 3 || pce_LendsMove("ITEM_KEY_BELLOWS")) &&
           pouch::g_PouchData->side != pouch::SIDE_KOOPA && player.m_Pera->m_Type != wld::chr::PERA_SLIT &&
           player.m_Pera->m_Type != wld::chr::PERA_ROLL;
}

}  // namespace

bool pce_HoldSpringJump(wld::fld::player::Player* player, bool isJump) {
    s_IsFull = false;  // (asked on the ground only)
    if (!s_JumpSetting.IsOn() || !CanSpringJump(*player) || player->isYoshiRide()) {
        const bool wasWaiting = s_IsWaiting && s_JumpSetting.IsOn();
        s_IsWaiting = false;
        // Mario began to walk while the button was down: that is the plain jump.
        const wld::fld::player::PlayerState* state = static_cast<const wld::fld::player::PlayerState*>(player->m_StateManager->m_Current);
        const bool isLate = wasWaiting && player->isFree() && state != nullptr &&
                            (state->m_Id == wld::fld::player::STATE_WALK || state->m_Id == wld::fld::player::STATE_RUN);
        s_IsFull = isLate && (hid::g_Manager->m_PadHold & hid::PAD_A) == 0;
        return isJump || isLate;
    }
    if (!s_IsWaiting) {
        s_IsWaiting = isJump;
        s_WaitTime = 0.0f;
        return false;
    }
    if ((hid::g_Manager->m_PadHold & hid::PAD_A) == 0) {
        s_IsWaiting = false;
        s_IsFull = true;
        return true;  // a tap
    }
    s_WaitTime += GetFrameTime();
    if (s_WaitTime >= HOLD_TIME) {
        // As the stay state starts it after a jump whose button is still held.
        s_IsWaiting = false;
        s_IsHeld = true;
        s_ChargeTime = 0.0f;
        wld::fld::player::StickSpin& spin = player->getStateManager()->m_StickSpin;
        spin.turned = 0.0f;
        spin.active = false;
        spin.done = false;
        spin.frames = 0.0f;
        player->m_StateManager->change(wld::fld::player::STATE_JABARA_JUMP);
    }
    return false;
}

bool pce_HoldSpringFull(const wld::fld::player::Player* player) {
    return s_IsFull && s_JumpSetting.IsOn();
}

f32 pce_HoldSpringTurns(f32 turns) {
    if ((hid::g_Manager->m_PadHold & hid::PAD_A) == 0) {
        s_IsHeld = false;
    }
    if (!s_IsHeld) {
        return turns;
    }
    s_ChargeTime += GetFrameTime();
    // The first level is half a turn, the next two are each one more.
    return std::max(turns, s_ChargeTime / LEVEL_TIME);
}
