// The Star Beam and the Peach Beam: they end every enemy's boosts, and Sir Grodus's barrier until he calls new helpers. The barrier
// of Paper Mario 64's Bowser only breaks for the Peach Beam, which the Star Beam becomes once it has failed on him
// (linked_fights.cpp has that scene).
#include <stdio.h>

#include <string>

#include "framework/kit.h"
#include "linked_fights.h"
#include "linked_spirits.h"
#include "math/vector.h"
#include "wld/btl/battle.h"
#include "wld/btl/constants.h"
#include "wld/btl/effect.h"
#include "wld/btl/ui/ui.h"
#include "wld/btl/unit/btlunit.h"
#include "wld/btl/unit/constants.h"
#include "wld/btl/unit/unit_fix_data.h"

namespace linked {
namespace {

using namespace pce;
using namespace wld::btl;
using unit::BTLUNIT;
using unit::UNITPARTS;

bool s_IsPeach = false;
bool s_IsGrodusDown = false;

/** Sir Grodus with all his four helpers about him, null: he isn't here or has fewer. */
BTLUNIT* FindGuarded() {
    BTLUNIT* leader = nullptr;
    int helpers = 0;
    for (BTLUNIT* unit : g_BattleWork->m_Units) {
        if (unit != nullptr && unit->m_Hp > 0) {
            leader = unit->m_FixData == &unit::unit_batten_leader ? unit : leader;
            helpers += unit->m_FixData == &unit::boss::unit_batten_satellite;
        }
    }
    return helpers >= 4 ? leader : nullptr;
}

bool HasBarrier(BTLUNIT* unit) {
    const UNITPARTS* const body = unit->getBodyParts();
    return body != nullptr && body->m_DefenceAttr[unit::DEFENCE_NORMAL] == unit::DEFENCE_ATTR_IMMUNE;
}

features::EachFrame s_Update([] {
    if (g_BattleWork == nullptr || !g_BattleWork->m_Active) {
        s_IsPeach = s_IsGrodusDown = false;
        return;
    }
    if (!s_IsGrodusDown) {
        return;
    }
    BTLUNIT* const leader = FindGuarded();
    if (leader == nullptr) {
        s_IsGrodusDown = false;  // once he has called four again it goes up again
        return;
    }
    // His script puts the barrier back up whenever it looks at his helpers.
    if (UNITPARTS* const body = leader->getBodyParts(); body != nullptr && HasBarrier(leader)) {
        for (s32& attr : body->m_DefenceAttr) {
            attr = unit::DEFENCE_ATTR_NONE;
        }
        body->m_Attribute &= ~unit::PARTSATTR_Immunity;
    }
});

}  // namespace

bool IsPeachBeam() { return s_IsPeach; }
void MakePeachBeam() { s_IsPeach = true; }

void FireBeam() {
    const s32 BOOSTS[] = {STATUS_TUYOTUYO, STATUS_HARD, STATUS_CHARGE, STATUS_DODGE, STATUS_BIRIBIRI,
                          STATUS_TRANS, STATUS_QUICK, STATUS_BIG, STATUS_COUNTER, STATUS_BOMB_COUNTER,
                          STATUS_REGENERATION_HP, STATUS_REGENERATION_FP};
    for (BTLUNIT* unit : g_BattleWork->m_Units) {
        if (unit == nullptr || unit->m_Belong != unit::BTL_BELONG_MONSTER || unit->m_Hp <= 0) {
            continue;
        }
        int ended = 0;
        for (const s32 status : BOOSTS) {
            s32 turns = 0, power = 0;
            unit->getStatus(status, &turns, &power);
            if (turns != 0 || (status == STATUS_CHARGE && power != 0)) {
                unit->setStatus(status, 0, 0);
                ended++;
            }
        }
        const math::Vec3 middle(unit->m_Position.get_x(), unit->m_Position.get_y() + unit->m_Height * 0.5f, unit->m_Position.get_z() + 6.0f);
        if (ended > 0) {
            effect::Entry(g_BattleWork->m_EffectManager, "", "Eff_CMN_BTL_Recovery_Status", middle * wld::btl::ui::g_DispScale, 1.0f, math::Vec3(0.0f, 0.0f, 0.0f));
        }
        fprintf(stderr, "[beam] enemy %d: %d boosts ended\n", unit->m_Id, ended);
    }
    if (BTLUNIT* const leader = FindGuarded(); leader != nullptr && HasBarrier(leader)) {
        s_IsGrodusDown = true;
        const math::Vec3 middle(leader->m_Position.get_x(), leader->m_Position.get_y() + leader->m_Height * 0.5f, leader->m_Position.get_z() + 6.0f);
        effect::Entry(g_BattleWork->m_EffectManager, "", "Eff_enBRA_BTL_Barrier_Break", middle * wld::btl::ui::g_DispScale, 1.0f, math::Vec3(0.0f, 0.0f, 0.0f));
        leader->playSe("SE_BTL_BTG_Barrier_Break", 0.0f, 1.0f, 0.0f);
        fprintf(stderr, "[beam] the barrier of enemy %d breaks\n", leader->m_Id);
    }
    if (!fights::BeamBarriers(s_IsPeach)) {
        ScatterSpirits();
    }
}

}  // namespace linked
