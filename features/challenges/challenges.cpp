// The challenge rules of battles, by Paper Cut's settings (its page has the sets that choose several at once).
#include <algorithm>
#include <iterator>

#include "adventure_core/core.h"
#include "audience_requests/audience_requests.h"
#include "difficulty/difficulty.h"
#include "encore/adventure.h"
#include "framework/package.h"
#include "encore/texts.h"
#include "level_sync/level_sync.h"
#include "paper_cut/field_numbers.h"
#include "paper_cut/fights_rules.h"
#include "paper_cut/text_tags.h"
#include "port/tr.h"
#include "remix/remix.h"
#include "wld/btl/ac/constants.h"
#include "wld/btl/battle.h"
#include "wld/btl/command.h"
#include "wld/btl/constants.h"
#include "wld/btl/seq/constants.h"
#include "wld/btl/unit/btlunit.h"
#include "wld/btl/unit/constants.h"

namespace {

using namespace pce;
using wld::btl::unit::BTLUNIT;

enum { GUARDING_ALLOWED, GUARDING_SUPERGUARDS, GUARDING_NONE };
enum { COMMANDS_ORIGINAL, COMMANDS_HARDER, COMMANDS_HARDEST };
// Legend: how many items Mario's side may use in one battle.
const u32 LEGEND_ITEMS = 3;

bool IsEnemyHit(const BTLUNIT* attacker, const BTLUNIT* target) {
    using namespace wld::btl::unit;
    return attacker != nullptr && target != nullptr && attacker->m_Belong == BTL_BELONG_MONSTER && target->m_Belong == BTL_BELONG_PLAYER;
}

}  // namespace

bool pce_IsGuardLate(const BTLUNIT* attacker, const BTLUNIT* target) { return difficulty::IsLegend() && IsEnemyHit(attacker, target); }

s32 pce_ChangeDamage(const BTLUNIT* attacker, const BTLUNIT* target, s32 damage, bool isGuarded) {
    damage = remix::ChangeDamage(attacker, target, damage);
    if (damage <= 0 || !IsEnemyHit(attacker, target)) {
        return damage;
    }
    damage = level_sync::ChangeDamage(attacker, damage);
    damage = difficulty::ScaleAttack(damage);
    if (isGuarded && difficulty::IsLegend() && damage > 1) {
        damage--;
    }
    if (fights::GetChallenge("challenge_ohko") != 0 && damage < target->m_Hp && !adventure::IsLesson()) {
        damage = target->m_Hp;
    }
    return damage;
}

s32 pce_ChangeGuardResult(s32 result) {
    using namespace wld::btl::ac;
    const s32 guarding = fights::GetChallenge("challenge_guard");
    if (guarding != GUARDING_ALLOWED && !adventure::IsLesson() &&
        (result == DFACRESULT_SUCCESS || (result == DFACRESULT_COUNTER && guarding == GUARDING_NONE))) {
        result = DFACRESULT_FAILED_LATE;
    }
    if (result == DFACRESULT_COUNTER) {
        audience_requests::NoteSuperguard();
    }
    return result;
}

s32 pce_GetCommandLevelAdded(const BTLUNIT* unit) {
    if (unit->m_Belong != wld::btl::unit::BTL_BELONG_PLAYER || adventure::IsLesson()) {
        return 0;
    }
    switch (fights::GetChallenge("challenge_commands")) {
    case COMMANDS_HARDER:
        return 2;
    case COMMANDS_HARDEST:
        return 3;
    default:
        return 0;
    }
}

bool pce_AreBattleItemsShut() {
    if (fights::GetChallenge("challenge_no_battle_items") != 0) {
        return true;
    }
    const wld::btl::BattleWork* work = wld::btl::g_BattleWork;
    return difficulty::IsLegend() && work->m_MarioAtItemUseCount + work->m_MarioSpItemUseCount + work->m_PartyAtItemUseCount +
                                             work->m_PartySpItemUseCount >= LEGEND_ITEMS;
}

const char* pce_GetItemsShutMessage(const char* own) {
    using namespace wld::btl;
    const CommandWork* const command = g_BattleWork != nullptr ? g_BattleWork->m_Command : nullptr;
    const BTLUNIT* const unit = command != nullptr ? g_BattleWork->getUnit(g_BattleWork->m_AttackUnitId) : nullptr;
    if (unit == nullptr || command->m_CmdError != COMMAND_DISABLE_NOW || command->m_State < COMMAND_STATE_RING_ERROR_OPEN ||
        command->m_State > COMMAND_STATE_RING_ERROR || !difficulty::IsLegend() || !pce_AreBattleItemsShut()) {
        return own;
    }
    const CommandCursor& cursor = unit->m_KindId == UNITKIND_MARIO ? command->m_MarioActClass : command->m_PartyActClass;
    if (cursor.m_Index < 0 || cursor.m_Index >= cursor.m_Num || command->m_Ring[cursor.m_Index].m_Kind != seq::ACTCLASS_ITEM) {
        return own;
    }
    static const char s_Label[] = "PCE_LEGEND_ITEMS_SHUT";
    features::SetText(s_Label, paper_cut::ToGameText(portTrMessage("Legend: 3 items a battle,\nand they're used up.")));
    return s_Label;
}

bool pce_IsEscapeShut(u32 flags) {
    if (!difficulty::IsLegend() || wld::btl::g_BattleWork == nullptr) {
        return false;
    }
    // Paper Cut's bosses, of the story and off its way, in every form they take in a fight.
    static const int s_Bosses[] = {6, 8, 20, 23, 31, 32, 33, 34, 63, 64, 65, 76, 77, 78, 79, 93, 94, 99, 107, 121, 132, 133, 134, 135, 144, 145, 146, 148, 149, 150, 171};
    bool isKnown = false;
    for (const BTLUNIT* unit : wld::btl::g_BattleWork->m_Units) {
        if (unit == nullptr || unit->m_Belong != wld::btl::unit::BTL_BELONG_MONSTER) {
            continue;
        }
        const int number = field::GetEnemyNumber(unit->m_Kind);
        if (std::find(std::begin(s_Bosses), std::end(s_Bosses), number) != std::end(s_Bosses)) {
            return true;
        }
        isKnown = isKnown || number != 0;
    }
    // Those that only this game has are told by its own mark.
    return !isKnown && (flags & wld::btl::BATTLESET_FLAG_BOSS) != 0;
}
