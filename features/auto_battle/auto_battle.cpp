// Paper Cut's setting "story_mode": battles that play themselves (game/src/encore/pilot_battle.cpp enters the commands), and
// ordinary fights that are won without a battle.
#include <stdio.h>
#include <stdlib.h>

#include <algorithm>
#include <iterator>

#include "encore/feature_events.h"
#include "encore/features.h"
#include "hud/hud.h"
#include "math/random.h"
#include "paper_cut/fights_rules.h"
#include "port/rules.h"
#include "port/statesync.h"
#include "pouch/pouch.h"
#include "remix/remix.h"
#include "snd/fnd/crc32.h"
#include "wld/btl/battle.h"
#include "wld/btl/data/unit_data.h"
#include "wld/btl/unit/unit_fix_data.h"
#include "wld/fld/npc/npc.h"

using namespace wld::btl;

namespace {

const s32 WIN_AT_ONCE = 2;             // the setting's last place
const s32 STAR_POINTS_FOR_LEVEL = 100;

const data::UNITDATA* GetUnitData(const char* kind) {
    const auto* fixed = data::g_UnitFixDataTable.SearchHash(kind, snd::fnd::CalcCrc32(kind, 0));
    if (fixed == nullptr) {
        return nullptr;
    }
    const char* param = (*fixed)->m_Data->m_BasicParam;
    const auto* basic = data::g_UnitDataTable.SearchHash(param, snd::fnd::CalcCrc32(param, 0));
    return basic != nullptr ? (*basic)->m_Data : nullptr;
}

/** The star points a battle with the group gives, by the rules the battle's scripts have (GetExp). */
s32 GetStarPoints(const BattleSetGroup* group) {
    const s32 count = group->m_UnitNum;
    const f32 rate = count <= 2 ? 1.0f : count == 3 ? 1.1f : count == 4 ? 1.3f : 1.5f;
    s32 points = 0;
    for (s32 i = 0; i < count; i++) {
        const char* kind = group->m_Units[i].m_Kind;
        const data::UNITDATA* unit = kind != nullptr ? GetUnitData(kind) : nullptr;
        const s32 levels = unit != nullptr ? unit->m_Level - pouch::g_PouchData->level : -1;
        if (levels >= 0) {
            points += unit->m_Exp + static_cast<s32>(rate * levels * 0.5f);
        }
    }
    return points;
}

}  // namespace

extern "C" {

int portStoryMode(void) {
    using namespace pce::fights;
    const int mode = GetRule("story_mode");
    // Not in the Pit nor in Master Quest, nor against the player's own challenges, nor online.
    if (mode == 0 || pce::remix::IsMasterQuest() || pouch::g_PouchData == nullptr || portStateSyncOn() != 0 || pouch::g_PouchData->mapName.compare(0, 3, "jon") == 0 ||
        GetChallenge("challenge_ohko") != 0 || GetChallenge("challenge_guard") != 0 || GetChallenge("challenge_commands") != 0 ||
        GetChallenge("challenge_no_battle_items") != 0 || IsLegend()) {
        return 0;
    }
    return mode;
}

int portStoryModeBattle(void) { return pce::hud::IsInBattle() && portStoryMode() != 0 ? 1 : 0; }

}  // extern "C"

void pce_PayFightWonAtOnce(wld::fld::npc::Npc* npc) {
    const BattleSetGroup* const group = npc->m_BattleSetData.m_Group;
    if (group == nullptr || g_BattleWork == nullptr) {
        return;
    }
    s32 coins = 0;
    for (s32 i = 0; i < group->m_UnitNum; i++) {
        const data::UNITDATA* const unit = group->m_Units[i].m_Kind != nullptr ? GetUnitData(group->m_Units[i].m_Kind) : nullptr;
        if (unit == nullptr) {
            continue;
        }
        coins += unit->m_CoinBase;
        for (u32 roll = 0; roll < unit->m_CoinRolls; roll++) {
            coins += math::Randi(0, 99) < unit->m_CoinRate;
        }
    }
    // The battle's drops lie on the field as after a battle; those of battles that are over already keep their turn.
    const s32 most = static_cast<s32>(std::size(g_BattleWork->m_FieldBattleInfos));
    if (g_BattleWork->m_FieldBattleInfoIndex >= most) {
        return;
    }
    for (s32 i = most - 1; i > 0; i--) {
        g_BattleWork->m_FieldBattleInfos[i] = g_BattleWork->m_FieldBattleInfos[i - 1];
        g_BattleWork->m_FieldBattleInfos[i].m_SetData = &g_BattleWork->m_FieldBattleInfos[i].m_BattleSetData;
    }
    wld::btl::FieldBattleInfo& info = g_BattleWork->m_FieldBattleInfos[0];
    info.m_BattleSetData = npc->m_BattleSetData;
    info.m_SetData = &info.m_BattleSetData;
    info.m_StoredCoin = coins;
    DecideBattleRewards(&info);
    fprintf(stderr, "[rules] won at once: %d coins, %d hearts, %d flowers, %s\n", coins, info.m_BattleSetData.m_HpCoin,
            info.m_BattleSetData.m_FpCoin, info.m_BattleSetData.m_SetItem1.c_str());
    g_BattleWork->m_FieldBattleInfoIndex++;
    g_BattleWork->drop(wld::fld::npc::NpcHandle(npc));
}

bool pce_WinsAtOnce(const wld::fld::npc::Npc* npc) {
    const BattleSetData& set = npc->m_BattleSetData;
    // What has a script around it, or can't be run from, is a part of the story: that is fought.
    const u32 special = wld::fld::npc::NPC_ENCOUNT_NO_FIRST_STRIKE_SKIP | BATTLESET_FLAG_BOSS | BATTLESET_FLAG_NO_ESCAPE;
    pouch::PouchData* pouch = pouch::g_PouchData;
    if (portStoryMode() != WIN_AT_ONCE || set.m_Group == nullptr || (set.m_Flags & special) != 0) {
        return false;
    }
    // As the end of a battle counts them (seq_phase.cpp): 1 at least, then what the player's rules make of them, 100 at most.
    const bool hasNone = pouch->level >= 99 || pce::fights::GetChallenge("challenge_no_levels") != 0 || pce::fights::GetChallenge("challenge_luigi") != 0;
    const s32 won = hasNone ? 0 : pce_RunEvent("star_points", std::clamp(GetStarPoints(set.m_Group), 1, STAR_POINTS_FOR_LEVEL));
    const s32 points = pouch->starPoint + std::min(won, STAR_POINTS_FOR_LEVEL);
    if (points >= STAR_POINTS_FOR_LEVEL) {
        return false;  // a level-up is part of a battle's end, so this battle is held
    }
    pouch->starPoint = static_cast<s16>(points);
    // What the group's bonus adds are coins. Below 0 they fall down to be picked up, which is spared here.
    pouch->coin = static_cast<s16>(std::min(pouch->coin + pce_RunEvent("coins", abs(set.m_Group->m_StarPointBonus)), pouch::COIN_MAX));
    return true;
}
