// Enemies match Mario's level: an enemy below it has more HP, hits harder and gives star points again.
#include "level_sync.h"

#include <algorithm>

#include "adventure_core/core.h"
#include "encore/adventure.h"
#include "paper_cut/fights_rules.h"
#include "pouch/pouch.h"
#include "wld/btl/battle.h"
#include "wld/btl/constants.h"
#include "wld/btl/data/unit_data.h"
#include "wld/btl/unit/btlunit.h"
#include "wld/btl/unit/constants.h"
#include "wld/btl/unit/unit_fix_data.h"

namespace pce {
namespace level_sync {
namespace {

using wld::btl::unit::BTLUNIT;

// The places in the setting "level_sync".
enum { MODE_OFF, MODE_LATER, MODE_ALWAYS };

const s32 HP_STEP = 10;      // percent more HP for each level below Mario
const s32 HP_MAX = 400;      // at most this many percent
const s32 ATTACK_LEVELS = 6;  // one more damage for so many levels
const s32 ATTACK_MAX = 6;
const s32 EVEN_LEVELS = 6;  // an enemy raised to Mario's level pays like one that is so many levels above him
const s32 LEVEL_MAX = 98;   // the widest gap there can be

// The level Mario usually has in the prologue and each chapter, and how far a New Game+ file is above it.
const s32 USUAL_LEVELS[] = {3, 5, 9, 12, 15, 18, 21, 24, 27};
const s32 NEW_GAME_PLUS_AHEAD = 8;
const s32 CHAPTER_FINISHED = 9;

/** Raised stat caps raise the enemies' too: 2 for doubled caps, 0 for none at all. */
s32 GetCapScale() {
    enum { LIMIT_ORIGINAL, LIMIT_DOUBLED, LIMIT_MOST };
    switch (fights::GetRule("stat_caps")) {
    case LIMIT_DOUBLED:
        return 2;
    case LIMIT_MOST:
        return 0;
    default:
        return 1;
    }
}

s32 GetLevel(const wld::btl::data::UNITFIXDATA* fix) {
    const wld::btl::data::UNITDATA* data = fix != nullptr ? wld::btl::data::g_UnitDataTable.Find(fix->m_BasicParam) : nullptr;
    return data != nullptr ? data->m_Level : 0;
}

/** How many levels the enemy is below Mario; 0 when it isn't raised. */
s32 GetGap(const BTLUNIT* unit) {
    if (unit == nullptr || unit->m_Belong != wld::btl::unit::BTL_BELONG_MONSTER || unit->m_KindId != wld::btl::UNITKIND_ENEMY || !IsOn()) {
        return 0;
    }
    const s32 level = GetLevel(unit->m_FixData);
    return level > 0 ? std::max(0, pouch::g_PouchData->level - level) : 0;
}

}  // namespace

bool IsOn() {
    const s32 mode = fights::GetRule("level_sync");
    if (mode == MODE_OFF || !adventure::IsOwnFile() || adventure::IsLesson()) {
        return false;
    }
    const s32 chapter = adventure::GetChapter();
    return mode == MODE_ALWAYS || chapter >= CHAPTER_FINISHED || pouch::g_PouchData->level >= USUAL_LEVELS[chapter] + NEW_GAME_PLUS_AHEAD;
}

s32 GetKindLevel(const char* kind) { return kind != nullptr ? GetLevel(wld::btl::data::g_UnitFixDataTable.Find(kind)) : 0; }

s32 ChangeHp(const BTLUNIT* unit, s32 hp) {
    const s32 gap = GetGap(unit);
    if (gap <= 0 || hp <= 0) {
        return hp;
    }
    const s32 scale = GetCapScale();
    const s32 most = scale == 0 ? 100 + HP_STEP * LEVEL_MAX : HP_MAX * scale;
    return (hp * std::min(100 + HP_STEP * gap, most) + 50) / 100;
}

s32 ChangeDamage(const BTLUNIT* attacker, s32 damage) {
    const s32 scale = GetCapScale();
    const s32 most = scale == 0 ? LEVEL_MAX / ATTACK_LEVELS : ATTACK_MAX * scale;
    return damage > 0 ? damage + std::min(GetGap(attacker) / ATTACK_LEVELS, most) : damage;
}

}  // namespace level_sync
}  // namespace pce

s32 pce_GetUnitStarPoints(const wld::btl::unit::BTLUNIT* unit, s32 points) {
    using namespace pce::level_sync;
    if (GetGap(unit) <= 0) {
        return points;
    }
    // The game's own rates for groups of up to two, three, four and more (btl::unit::GetExp).
    const s32 count = wld::btl::g_BattleWork->m_FieldBattleInfo->m_SetData->m_Group->m_UnitNum;
    const f32 rate = count <= 2 ? 1.0f : count == 3 ? 1.1f : count == 4 ? 1.3f : 1.5f;
    return std::max(points, unit->m_UnitData->m_Exp + static_cast<s32>(rate * EVEN_LEVELS * 0.5f));
}
