#pragma once
// What the battle modes of features/ (features/battle_kit) are asked by the game's battles. Without a battle of theirs
// none of these changes anything.

#include "types.h"

namespace wld {
namespace btl {
namespace data {
struct BattleGroupData;
}  // namespace data
namespace unit {
class BTLUNIT;
}  // namespace unit
}  // namespace btl
}  // namespace wld

/** Called by the main loop after each frame. */
void pce_BattleKitFrame();

/** The battle called `id` if a mode made it up itself, else null. */
const wld::btl::data::BattleGroupData* pce_FindBattleGroup(const char* id);

/** What the Glitz Pit's board shows: the label `label` of the game, or in a mode's battle the one of its own condition. */
const char* pce_GetRuleLabel(const char* label);

/** All units of a battle have been made: a mode may change them. */
void pce_BattleKitSetup();

/** The damage a hit does after a mode's changes. `result` is its BTL_CODE_*, which changes when nothing is left of it. */
s32 pce_BattleKitDamage(wld::btl::unit::BTLUNIT* attacker, wld::btl::unit::BTLUNIT* target, s32 damage, u32* result);

/** Whether the unit, whose turn it is, does nothing this time. */
bool pce_BattleKitSkipsAct(wld::btl::unit::BTLUNIT* unit);

/** A guard was judged; `result` is ac::DFACRESULT_*. It is called before the record of the buttons is emptied. */
void pce_BattleKitGuard(wld::btl::unit::BTLUNIT* unit, s32 result);

/** The result of an action command of our side is known (ACWork). */
void pce_BattleKitTiming();
