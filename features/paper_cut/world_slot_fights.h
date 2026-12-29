#pragma once
// The enemy and boss randomizers of an Archipelago slot of the game's own world (world_slot_fights.cpp).

namespace wld {
namespace btl {
namespace data {
struct BattleGroupData;
}
}  // namespace btl
}  // namespace wld

namespace pce {
namespace paper_cut {

/** The group the seed has in place of `group`, or null when it stays as it is. */
const wld::btl::data::BattleGroupData* ChangeSlotFight(const wld::btl::data::BattleGroupData* group);

}  // namespace paper_cut
}  // namespace pce
