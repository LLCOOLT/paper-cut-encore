// What this player did since the game was started: a relay playthrough's parts are made of it. (The weekend's common goal
// counts for itself, extern/paper_cut/settings/features/community_goal.cpp.)
#include <algorithm>

#include "hud/hud.h"
#include "online.h"
#include "pouch/pouch.h"
#include "tool_kit/tools.h"
#include "wld/btl/battle.h"
#include "wld/btl/constants.h"
#include "wld/btl/ac/constants.h"
#include "wld/btl/unit/btlunit.h"
#include "wld/fld/player/player.h"

namespace pce {
namespace online {
namespace {

using namespace wld::btl;

s64 s_Counts[COUNT_KINDS];

// What the counts are made of: the values of the last frame.
bool s_HasLast = false;
s32 s_LastCoins = 0, s_LastStarPoints = 0, s_LastLevel = 0;
s32 s_LastState = -1;
unit::BTLUNIT* s_LastEnemies[UNIT_MAX];
bool s_IsWinCounted = false;
u32 s_LastJumpMoves = 0, s_LastHammerMoves = 0;  // of the battle's own record

/** The coins the player picks up or wins. A file loaded, or one handed over, is no gain. */
void CountPouch() {
    const pouch::PouchData& pouch = *pouch::g_PouchData;
    if (s_HasLast && !IsWorldShared()) {
        const s32 coins = pouch.coin - s_LastCoins;
        // Star Points start again with each level, which takes 100 of them.
        const s32 points =
            pouch.starPoint - s_LastStarPoints + (pouch.level > s_LastLevel ? 100 * (pouch.level - s_LastLevel) : 0);
        s_Counts[COUNT_COINS] += coins > 0 ? coins : 0;
        s_Counts[COUNT_STAR_POINTS] += points > 0 && points <= 200 ? points : 0;
    }
    s_LastCoins = pouch.coin;
    s_LastStarPoints = pouch.starPoint;
    s_LastLevel = pouch.level;
    s_HasLast = true;
}

void CountField() {
    wld::fld::player::Player* const mario = tools::GetMario();
    const auto* states = mario != nullptr ? mario->getStateManager() : nullptr;
    const s32 state =
        states != nullptr && states->m_Current != nullptr ? static_cast<s32>(states->m_Current->m_Id) : -1;
    if (state != s_LastState) {
        s_Counts[COUNT_JUMPS] += state == wld::fld::player::STATE_JUMP ? 1 : 0;
        s_Counts[COUNT_HAMMER] +=
            state == wld::fld::player::STATE_HAMMER || state == wld::fld::player::STATE_KAITEN_HAMMER_SWING ? 1 : 0;
    }
    s_LastState = state;
}

/**
 * Enemies that are gone from their place with no HP left, a battle's end, and Mario's jumps and swings. A battle fought
 * together is counted once, by the player who leads it.
 */
void CountBattle() {
    if (!hud::IsInBattle() || IsInOthersBattle()) {
        std::fill(s_LastEnemies, s_LastEnemies + UNIT_MAX, nullptr);
        s_IsWinCounted = false;
        s_LastJumpMoves = s_LastHammerMoves = 0;
        return;
    }
    // The record starts from nothing with each battle.
    const u32 jumps = g_BattleWork->m_MarioJumpMoves, hammers = g_BattleWork->m_MarioHammerMoves;
    s_Counts[COUNT_JUMPS] += jumps > s_LastJumpMoves ? jumps - s_LastJumpMoves : 0;
    s_Counts[COUNT_HAMMER] += hammers > s_LastHammerMoves ? hammers - s_LastHammerMoves : 0;
    s_LastJumpMoves = jumps;
    s_LastHammerMoves = hammers;
    for (s32 i = 0; i < UNIT_MAX; i++) {
        unit::BTLUNIT* unit = g_BattleWork->m_Units[i];
        const bool isEnemy =
            unit != nullptr && unit->m_DataKindId == UNITKIND_ENEMY && unit->m_Belong == unit::BTL_BELONG_MONSTER;
        const bool isAlive = isEnemy && unit->m_Hp > 0;
        // One that was there alive and is now there without HP was beaten; one that ran away keeps its HP.
        s_Counts[COUNT_ENEMIES] += isEnemy && !isAlive && s_LastEnemies[i] == unit ? 1 : 0;
        s_LastEnemies[i] = isAlive ? unit : nullptr;
    }
    const FieldBattleInfo* const info = g_BattleWork->m_FieldBattleInfo;
    if (!s_IsWinCounted && info != nullptr && info->m_Result == BATTLERESULT_WIN) {
        s_IsWinCounted = true;
        s_Counts[COUNT_BATTLES]++;
    }
}

tools::Task s_Task([] {
    if (tools::IsInGame() && pouch::g_PouchData != nullptr) {
        CountPouch();
        CountField();
        CountBattle();
    } else {
        s_HasLast = false;
        s_LastState = -1;
        std::fill(s_LastEnemies, s_LastEnemies + UNIT_MAX, nullptr);
    }
});

}  // namespace

s64 GetCount(Count kind) { return s_Counts[kind]; }

int GetStarCount() {
    int count = 0;
    // (bit 0 is the Magical Map's move)
    for (u32 stars = pouch::g_PouchData->starStones & 0xfe; stars != 0; stars >>= 1) {
        count += stars & 1;
    }
    return std::min(count, 7);
}

}  // namespace online
}  // namespace pce

/** The battle shows its judgement `type` of an action command (wld::btl::ui::UIAC::showSuccess). */
void pce_CountOnlineWord(s32 type) {
    using namespace pce::online;
    s_Counts[COUNT_SUPERGUARDS] += type == wld::btl::BTL_PRIZELV_COUNTER ? 1 : 0;
    s_Counts[COUNT_STYLISH] += type == wld::btl::BTL_PRIZELV_ACROBAT ? 1 : 0;
}
