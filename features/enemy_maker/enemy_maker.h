#pragma once
// Changed enemies for the battles of a mode (enemy_maker.cpp).

#include <string>
#include <vector>

#include "port/enemy_variant.h"

namespace pce {
namespace enemy_maker {

const int EVERY_KIND = -1;  // as a version's kind: whichever enemies there are

/** From now on every enemy of these kinds comes changed, in place of the player's own versions; none: those again. */
void Arm(const PortEnemyVariant* foes, int count);
bool HasArmed();
/** The number of the kind that a battle calls "UNITKIND_ENEMY_" and `name`; 0: it has none. */
int FindKind(const std::string& name);
/** The versions that count now: a mode's, or the player's own while they are on. */
std::vector<PortEnemyVariant> GetCounted();

}  // namespace enemy_maker
}  // namespace pce
