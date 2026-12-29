#pragma once
#include <vector>

#include "remix.h"
#include "sets.h"

namespace pce {
namespace remix {

/** What a remixed boss's attacks may leave now, or null. */
const TraitStatus* GetBossHit(const BTLUNIT* attacker, bool* isPiercing);
/** Whether the unit is one of the bosses that are remixed, and whether the harder ones are chosen. */
bool IsBoss(const BTLUNIT* unit);
bool IsHard();
s32 ChangeBossDamage(const BTLUNIT* attacker, const BTLUNIT* target, s32 damage);

}  // namespace remix
}  // namespace pce
