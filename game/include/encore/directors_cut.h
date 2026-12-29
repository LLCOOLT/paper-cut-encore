#pragma once
// What the game's data still has but nothing leads to; features/directors_cut puts it back while it is on.

namespace wld {
namespace btl {
namespace data {
struct BattleGroupData;
}
}  // namespace btl
}  // namespace wld

/** Whether the switch `flag`, which nothing in the game ever sets, chooses the second set of an area's battles now. */
bool pce_IsCutBattleFlag(const char* flag);

/** The battle that was cut from the place of `group`, or `group`. */
const wld::btl::data::BattleGroupData* pce_RestoreBattleGroup(const wld::btl::data::BattleGroupData* group);
