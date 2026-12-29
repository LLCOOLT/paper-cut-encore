// This game's half of features/gc_scripts/luigi_moves.h: what the battle moves of Luigi's partners ask of a battle here.
#include "../gc_scripts/luigi_moves.h"

#include <stdio.h>

#include "encore/allies.h"
#include "framework/kit.h"
#include "gc_scripts.h"
#include "linked_members.h"
#include "port/tr.h"
#include "pouch/pouch.h"
#include "wld/btl/audience.h"
#include "wld/btl/battle.h"
#include "wld/btl/constants.h"
#include "wld/btl/seq/constants.h"
#include "wld/btl/seq_command.h"
#include "wld/btl/target.h"
#include "wld/btl/unit/btlunit.h"
#include "wld/btl/unit/constants.h"
#include "wld/btl/unit/parts.h"

using namespace wld::btl;
using wld::btl::unit::BTLUNIT;

namespace {

/** While Mario has Torque's spikes: the turn they came in, or -1. */
s32 s_SpikeTurn = -1;

void SetSpikes(BTLUNIT* mario, bool isOn) {
    for (unit::UNITPARTS* part = mario != nullptr ? mario->m_Parts : nullptr; part != nullptr; part = part->m_Next) {
        if (isOn) {
            part->m_CounterAttribute |= unit::PARTSATTRCOUNTER_ThornHead;
        } else {
            part->m_CounterAttribute &= ~unit::PARTSATTRCOUNTER_ThornHead;
        }
    }
}

pce::features::EachFrame s_Frame([] {
    if (s_SpikeTurn < 0) {
        return;
    }
    if (g_BattleWork == nullptr || !g_BattleWork->m_Active) {
        s_SpikeTurn = -1;
        return;
    }
    // They hold through the enemies' turn, and go when the next one begins, or with him.
    const BTLUNIT* const torque = g_BattleWork->getParty();
    if (static_cast<s32>(g_BattleWork->m_Turn) != s_SpikeTurn || torque == nullptr || torque->m_Hp <= 0) {
        SetSpikes(g_BattleWork->getMario(), false);
        s_SpikeTurn = -1;
    }
});

/** Jerry's blast and Torque's shell open the battle as his own, not as the partner's whose place he has. */
data::WEAPON* GetFirstStrike(const BTLUNIT* attacker, s32 kind) {
    const s32 place = kind == FIRSTATTACK_PARTY_BOMB_ATTACK ? pouch::PARTY_BARREL : kind == FIRSTATTACK_PARTY_KOURA_ATTACK ? pouch::PARTY_NOKOTARO : 0;
    const int number = place != 0 && attacker != nullptr && attacker->m_KindId == UNITKIND_PARTY && g_BattleWork->getPartyId(attacker->m_Kind) == place
                           ? linked::GetWornLuigi(place) : 0;
    const void* const strike = number != 0 ? luigiFirstStrike(number) : nullptr;
    data::WEAPON* const weapon = strike != nullptr ? const_cast<data::WEAPON*>(gc_scripts::GetWeapon(strike)) : nullptr;
    if (weapon != nullptr) {
        g_WeaponTargetWork.m_Weapon = weapon;  // (the scripts' own way to know which attack they play)
        fprintf(stderr, "[friend] Luigi's partner %d strikes first\n", number);
    }
    return weapon;
}
const bool s_IsSet = [] {
    pce_firstStrikeWeapon = GetFirstStrike;
    return true;
}();

}  // namespace

extern "C" {

void luigiHostEncore(int unit) {
    BTLUNIT* const hero = g_BattleWork != nullptr && g_BattleWork->m_Active ? g_BattleWork->getUnit(unit) : nullptr;
    if (hero == nullptr || !hero->canAct()) {
        return;
    }
    hero->m_MoveCount++;
    if (hero->m_MultiItemState == UNIT_MOVE_STATE_DONE) {
        hero->m_MultiItemState = UNIT_MOVE_STATE_NORMAL;
    }
    hero->m_MoveColorLvTarget = 255.0f;  // bright, as before a move
}

void luigiHostSpikes(void) {
    SetSpikes(g_BattleWork->getMario(), true);
    s_SpikeTurn = static_cast<s32>(g_BattleWork->m_Turn);
}

const char* luigiHostTranslate(const char* english) { return portTrMessage(english); }

// Unproven: that this number of the audience's is how many have come.
int luigiHostGetCrowd(void) { return g_BattleWork != nullptr && g_BattleWork->m_Audience != nullptr ? static_cast<int>(g_BattleWork->m_Audience->m_TargetNum) : 0; }

}
