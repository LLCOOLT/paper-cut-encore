// What a guest's body has that the partner's whose place he takes has not: Paper Cut's numbers (its pm64_units and pixl_units).
// Kooper needs nothing: he stands in Koops' place, who has the shell and its defense himself.
#include <stdio.h>

#include "encore/guest_bodies.h"
#include "framework/kit.h"
#include "gc_scripts/gc.h"
#include "paper_cut/linked_members.h"
#include "wld/btl/battle.h"
#include "wld/btl/constants.h"
#include "wld/btl/unit/btlunit.h"
#include "wld/btl/unit/constants.h"
#include "wld/btl/unit/parts.h"

namespace {

using namespace wld::btl;
using unit::BTLUNIT;

const int PARAKARRY = 4, WATT = 5, LAKILESTER = 7, BOW = 8;  // of Paper Mario 64's partners
const int THUDLEY = 5, BARRY = 10;  // of the Pixls

const BTLUNIT* s_Known[UNIT_MAX];

void GiveBody(BTLUNIT* unit) {
    const s32 place = g_BattleWork->getPartyId(unit->m_Kind);
    const int pixl = linked::GetWornPixl(place);
    const int partner = linked::GetWornPm64(place);
    const bool isWatt = partner == WATT;
    // Attacks along the ground go under whoever floats: all Pixls, and four of Paper Mario 64's partners.
    if (pixl != 0 || partner == PARAKARRY || partner == WATT || partner == LAKILESTER || partner == BOW) {
        unit->m_Attribute |= unit::UNITATTR_Fly;
    } else if (partner != 0) {
        unit->m_Attribute &= ~unit::UNITATTR_Fly;
    }
    if (!isWatt && pixl != THUDLEY && pixl != BARRY) {
        return;
    }
    for (unit::UNITPARTS* parts = unit->m_Parts; parts != nullptr; parts = parts->m_Next) {
        parts->m_Attribute &= ~unit::PARTSATTR_Turn;  // (no shell of the partner's that a stomp could turn over)
        if (isWatt) {
            parts->m_DefenceAttr[unit::DEFENCE_THUNDER] = unit::DEFENCE_ATTR_IMMUNE;
            continue;
        }
        for (s32& defence : parts->m_Defence) {
            defence = 1;
        }
        if (pixl == BARRY) {
            parts->m_CounterAttribute |= unit::PARTSATTRCOUNTER_ThornHead;
        }
    }
    fprintf(stderr, "[battle] unit %d has the body of %s\n", unit->m_Id, isWatt ? "Watt" : pixl == BARRY ? "Barry" : "Thudley");
}

pce::features::EachFrame s_Frame([] {
    const bool isOn = g_BattleWork != nullptr && g_BattleWork->m_Active;
    for (s32 i = 0; i < UNIT_MAX; i++) {
        BTLUNIT* const unit = isOn ? g_BattleWork->m_Units[i] : nullptr;
        const bool isPartner = unit != nullptr && unit->m_Belong == unit::BTL_BELONG_PLAYER && unit->m_KindId == UNITKIND_PARTY &&
                               unit->m_Parts != nullptr;
        if (isPartner && s_Known[i] != unit) {
            GiveBody(unit);
        }
        s_Known[i] = isPartner ? unit : nullptr;
    }
});

}  // namespace

bool pce_PixlStopsFoe(const BTLUNIT* unit) {
    if (unit == nullptr || unit->m_Belong != unit::BTL_BELONG_MONSTER) {
        return false;
    }
    for (const BTLUNIT* const other : g_BattleWork->m_Units) {
        if (other != nullptr && other->m_Belong == unit::BTL_BELONG_PLAYER && other->m_KindId == UNITKIND_PARTY &&
            linked::GetWornPixl(g_BattleWork->getPartyId(other->m_Kind)) != 0) {
            return gcFoeActs(unit->m_Id) != 0;
        }
    }
    return false;
}

bool pce_HasShockingBody(const BTLUNIT* attacker, const BTLUNIT* target) {
    if (attacker == nullptr || target == nullptr || target->m_KindId != UNITKIND_PARTY ||
        attacker->m_Belong != unit::BTL_BELONG_MONSTER || target->m_Belong != unit::BTL_BELONG_PLAYER ||
        linked::GetWornPm64(g_BattleWork->getPartyId(target->m_Kind)) != WATT) {
        return false;
    }
    const unit::UNITPARTS* const body = attacker->m_Parts;
    const s32 thunder = body != nullptr ? body->m_DefenceAttr[unit::DEFENCE_THUNDER] : 0;
    // (Who can't be hurt by electricity isn't shocked; it would give him HP, or nothing.)
    return thunder != unit::DEFENCE_ATTR_IMMUNE && thunder != unit::DEFENCE_ATTR_ABSORB && thunder != unit::DEFENCE_ATTR_IMMUNE_EXCEPT_GULP;
}
