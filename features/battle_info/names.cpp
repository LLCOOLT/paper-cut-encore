#include "names.h"

#include "brothers/brothers.h"
#include "encore/feature_events.h"
#include "hud/hud.h"
#include "msg/manager.h"
#include "pouch/pouch.h"
#include "ui/hud/monosiri.h"
#include "versus/sides.h"
#include "wld/btl/command.h"
#include "wld/btl/constants.h"
#include "wld/btl/unit/parts.h"

// The text that a partner's name is taken from: another one while a friend stands in the partner's place.
const char* pce_GetFriendLabel(const char* label);

using namespace wld::btl;
using unit::BTLUNIT;

namespace battle_info {

namespace {

const struct {
    const char* kind;
    const char* name;
} PARTNERS[] = {
    {"UNITKIND_PARTY_CHRISTINE", "name_party0"}, {"UNITKIND_PARTY_NOKOTAROU", "name_party1"},  {"UNITKIND_PARTY_BARREL", "name_party2"},
    {"UNITKIND_PARTY_YOSHI", "name_party3_naming"}, {"UNITKIND_PARTY_CLAUDA", "name_party4"}, {"UNITKIND_PARTY_VIVIAN", "name_party5"},
    {"UNITKIND_PARTY_CHUCHURINA", "name_party6"},
};

}  // namespace

std::u16string GetUnitName(BTLUNIT* unit) {
    if (unit == nullptr) {
        return std::u16string();
    }
    if (pce::brothers::IsLuigi(unit) || pce::versus::IsLuigi(unit)) {  // (he is a unit like Mario's)
        return pce::hud::GetText("BROTHERS_LUIGI");
    }
    if (unit->m_KindId == UNITKIND_MARIO) {
        return pce::hud::GetText("BATTLE_INFO_DANGER_MARIO");
    }
    for (const auto& partner : PARTNERS) {
        if (unit->m_Kind == partner.kind && pce_GetFriendLabel(partner.name) != partner.name) {
            return pce::hud::GetGameText(partner.name);
        }
    }
    unit::UNITPARTS* part = unit->findBodyParts();
    // Yoshi has the name the player gave him.
    const char* label = unit->m_Kind == "UNITKIND_PARTY_YOSHI" ? (pouch::g_PouchData != nullptr ? pouch::g_PouchData->getYoshiName() : nullptr)
                        : part != nullptr ? part->m_Name : nullptr;
    return pce::hud::GetGameText(label);
}

std::u16string GetStatusName(s32 status) {
    static const struct {
        s32 status;
        const char* label;
    } NAMES[] = {
        {STATUS_SLEEP, "BATTLE_INFO_STATUS_SLEEP"},         {STATUS_STAN, "BATTLE_INFO_STATUS_STOP"},
        {STATUS_GURUGURU, "BATTLE_INFO_STATUS_DIZZY"},      {STATUS_POISON, "BATTLE_INFO_STATUS_POISON"},
        {STATUS_CONFUSION, "BATTLE_INFO_STATUS_CONFUSED"},  {STATUS_BIRIBIRI, "BATTLE_INFO_STATUS_ELECTRIC"},
        {STATUS_DODGE, "BATTLE_INFO_STATUS_DODGY"},         {STATUS_FIRE, "BATTLE_INFO_STATUS_BURN"},
        {STATUS_FREEZE, "BATTLE_INFO_STATUS_FREEZE"},       {STATUS_BIG, "BATTLE_INFO_STATUS_HUGE"},
        {STATUS_SMALL, "BATTLE_INFO_STATUS_SHRINK"},        {STATUS_TUYOTUYO, "BATTLE_INFO_STATUS_ATTACK_UP"},
        {STATUS_YOWAYOWA, "BATTLE_INFO_STATUS_ATTACK_DOWN"}, {STATUS_HARD, "BATTLE_INFO_STATUS_DEFENCE_UP"},
        {STATUS_SOFT, "BATTLE_INFO_STATUS_DEFENCE_DOWN"},   {STATUS_CHARGE, "BATTLE_INFO_STATUS_CHARGE"},
        {STATUS_TRANS, "BATTLE_INFO_STATUS_INVISIBLE"},     {STATUS_QUICK, "BATTLE_INFO_STATUS_FAST"},
        {STATUS_SLOW, "BATTLE_INFO_STATUS_SLOW"},           {STATUS_TERROR, "BATTLE_INFO_STATUS_FRIGHT"},
        {STATUS_BLOW, "BATTLE_INFO_STATUS_GALE"},           {STATUS_DEAD, "BATTLE_INFO_STATUS_KO"},
    };
    for (const auto& name : NAMES) {
        if (name.status == status) {
            return pce::hud::GetText(name.label);
        }
    }
    return std::u16string();
}

bool IsHpShown(BTLUNIT* unit) {
    return unit != nullptr && g_BattleWork != nullptr && (unit->m_Attribute & unit::UNITATTR_HPGaugeOff) == 0 &&
           ((g_BattleWork->m_BadgeEquippedFlags & BATTLE_BADGE_HP_MIERU) != 0 || pce_ShowsEveryHp() ||
            ::ui::hud::IsMonosiriDone(unit));
}

bool IsDead(BTLUNIT* unit) {
    if (unit == nullptr) {
        return true;
    }
    s32 turn = 0, power = 0;
    unit->getStatus(STATUS_DEAD, &turn, &power);
    return turn != 0;
}

bool IsChoosing() {
    return pce::hud::IsInBattle() && (g_BattleWork->m_BattleFlags & BATTLEFLAG_COMMAND) != 0 &&
           g_BattleWork->m_Command != nullptr && g_BattleWork->m_Command->m_State < COMMAND_STATE_DECIDED;
}

}  // namespace battle_info
