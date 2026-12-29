// Items heal every partner: what one partner gets from an item in the field, the others get too.

#include <algorithm>

#include "encore/features.h"
#include "encore/members_health.h"
#include "pouch/pouch.h"

/** An item from the menu, which gives `itemGain` HP, was used on partner `member`. */
void pce_HealOtherPartners(s32 member, s32 itemGain) {
    if (itemGain <= 0 || pce_GetOption("partner_care.heal_all") == 0) {
        return;
    }
    for (s32 i = 1; i < pouch::PARTY_COUNT; i++) {
        pouch::PouchParty& party = pouch::g_PouchData->party[i];
        if (i != member && party.joined && !party.away) {
            party.hp = static_cast<s16>(std::min<s32>(party.hp + itemGain, party.maxHp));
        }
    }
    pce_PartnersGetHp(itemGain);
}

namespace pce {
namespace partner_care {
namespace {
void EnforceNeverZero() {
    if (pce_GetOption("partner_care.never_zero") == 0 || pouch::g_PouchData == nullptr) return;
    for (s32 i = 1; i < pouch::PARTY_COUNT; i++) {
        pouch::PouchParty& party = pouch::g_PouchData->party[i];
        if (party.joined && party.maxHp > 0 && party.hp <= 0) {
            party.hp = 1;
        }
    }
    // The friends of other games who are put away, now and then.
    static int s_Wait = 0;
    if (++s_Wait >= 30) {
        s_Wait = 0;
        pce_PartnersGetUp();
    }
}
}  // namespace
}  // namespace partner_care
}  // namespace pce
#include "framework/kit.h"
static pce::features::EachFrame s_NeverZeroFrame(pce::partner_care::EnforceNeverZero);
