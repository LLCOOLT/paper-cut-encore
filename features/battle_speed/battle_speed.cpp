// Faster battles, Real-time guards and Faster battle menus: which moments of a battle go by faster.

#include <algorithm>

#include "as/context.h"
#include "encore/features.h"
#include "pace/pace.h"
#include "paper_cut/comfort_setting.h"
#include "pouch/pouch.h"
#include "wld/btl/ac.h"
#include "wld/btl/battle.h"
#include "wld/btl/command.h"
#include "wld/btl/seq/steps.h"
#include "wld/btl/unit/btlunit.h"

namespace {

using namespace wld::btl;

const pce::paper_cut::Setting s_Speed("battle_speed"), s_IsGuardSlow("battle_speed_guard"), s_AreMenusFast("fast_battle_menus");

// Frames of normal speed after the player has acted: a command may follow another one at once.
const int HOLD_FRAMES = 20;

bool IsRunning(const as::ContextHandle& handle) {
    as::Context* context = as::ContextHandle(handle).get();
    return context != nullptr && context->m_State == as::Context::STATE_RUNNING;
}

/** The player chooses, or an action command or the time for a Stylish move runs. */
bool IsPlayerActing(const BattleWork& battle) {
    const ACWork* ac = battle.m_AC;
    return (battle.m_BattleFlags & BATTLEFLAG_COMMAND) != 0 || battle.m_SeqAct == BTLSEQ_ACT_COMMAND_INPUT ||
           (ac != nullptr && (ac->m_MainFunc != nullptr || ac->m_AcrobatActive));
}

/** A move that costs Star Power is under way: the whole show runs as it always does, not only its commands. */
bool IsSpecialShown(const BattleWork& battle) {
    static int s_StarPower = 0;
    static bool s_IsSpecial = false;
    const int starPower = pouch::g_PouchData->ap;
    if (battle.m_SeqAct == BTLSEQ_ACT_COMMAND_INPUT) {
        s_IsSpecial = false;
    } else if (battle.m_SeqAct == BTLSEQ_ACT_ATTACK) {
        s_IsSpecial = s_IsSpecial || starPower < s_StarPower;  // (paid as it begins)
    } else {
        s_IsSpecial = false;
    }
    s_StarPower = starPower;
    return s_IsSpecial;
}

/** An attack of the enemies' side is under way. */
bool IsEnemyAttacking(BattleWork& battle) {
    unit::BTLUNIT* unit = battle.getUnit(battle.m_AttackUnitId);
    return unit != nullptr && unit->m_Belong != unit::BTL_BELONG_PLAYER && IsRunning(unit->m_AttackEventContext);
}

/** The wheel or a list of commands is on its way in or turns: no key counts until it is done. */
bool IsMenuMoving(const BattleWork& battle) {
    const CommandWork* command = battle.m_Command;
    // While a target is chosen or a message is read no menu is open, and none takes keys either.
    if (command == nullptr || (command->m_State != COMMAND_STATE_RING && command->m_State != COMMAND_STATE_WEAPON &&
                               command->m_State != COMMAND_STATE_MULTI_ITEM && command->m_State != COMMAND_STATE_OPERATION &&
                               command->m_State != COMMAND_STATE_PARTY)) {
        return false;
    }
    return (battle.m_BattleFlags & BATTLEFLAG_COMMAND) != 0 && command->m_EventStarted == 0 &&
           !command->m_InputReady;
}

}  // namespace

f32 pce::features::GetBattlePace() {
    static int s_Hold = 0;
    BattleWork* battle = g_BattleWork;
    if (battle == nullptr || !battle->m_Active || !battle->m_Running) {
        s_Hold = 0;
        return 1.0f;
    }
    if (s_AreMenusFast.IsOn() && IsMenuMoving(*battle)) {
        return 2.0f;
    }
    const bool isSpecial = IsSpecialShown(*battle);
    static const f32 PACES[] = {1.0f, 1.5f, 2.0f};
    const f32 pace = PACES[std::clamp<s32>(s_Speed.Get(), 0, 2)];
    if (pace == 1.0f) {
        return 1.0f;
    }
    if (isSpecial || IsPlayerActing(*battle)) {
        s_Hold = HOLD_FRAMES;
        return 1.0f;
    }
    if (s_Hold > 0) {
        s_Hold--;
        return 1.0f;
    }
    if (s_IsGuardSlow.IsOn() && IsEnemyAttacking(*battle)) {
        return 1.0f;
    }
    return pace;
}
