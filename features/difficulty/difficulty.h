#pragma once
#include "types.h"

namespace pce {
namespace difficulty {

/** The difficulty Legend is on, with its rules beside the numbers. */
bool IsLegend();
/** The damage of an enemy's hit on Mario's side. */
s32 ScaleAttack(s32 damage);

}  // namespace difficulty
}  // namespace pce
