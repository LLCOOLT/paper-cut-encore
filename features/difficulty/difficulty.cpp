// How much HP the enemies have and how hard they hit, by Paper Cut's setting "difficulty" or a mode's own scale.
#include "difficulty.h"

#include <algorithm>

#include "encore/adventure.h"
#include "level_sync/level_sync.h"
#include "paper_cut/fights_rules.h"
#include "remix/remix.h"
#include "wld/btl/battle.h"
#include "wld/btl/constants.h"
#include "wld/btl/unit/btlunit.h"
#include "wld/btl/unit/constants.h"

namespace pce {
namespace difficulty {
namespace {

// The displays have room for three digits.
const s32 HP_MAX = 999;

/** `value` times `percent`, rounded; what was something doesn't become nothing. */
s32 Scale(s32 value, s32 percent) { return percent == 100 || value <= 0 ? value : std::max(1, (value * percent + 50) / 100); }

}  // namespace

bool IsLegend() { return fights::IsLegend(); }

s32 ScaleAttack(s32 damage) { return Scale(damage, fights::GetEnemyAttackPercent()); }

}  // namespace difficulty
}  // namespace pce

s32 pce_GetUnitMaxHp(const wld::btl::unit::BTLUNIT* unit, s32 hp) {
    using namespace pce::difficulty;
    if (unit->m_Belong != wld::btl::unit::BTL_BELONG_MONSTER || unit->m_KindId != wld::btl::UNITKIND_ENEMY) {
        return hp;
    }
    hp = pce::level_sync::ChangeHp(unit, pce::remix::ChangeHp(unit, hp));
    // A boss whose script gives it a number of HP of its own keeps that number.
    const s32 scaled = Scale(hp, pce::fights::GetEnemyHpPercent());
    return scaled > HP_MAX ? std::max(hp, HP_MAX) : scaled;
}
