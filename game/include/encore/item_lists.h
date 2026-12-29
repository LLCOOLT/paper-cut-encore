#pragma once
// The lists that blocks take their items from, by name, for items the game has in no list alone
// (features/paper_cut/world_map_things.cpp).

namespace wld {
namespace fld {
namespace item {
struct ItemLotData;
}
}  // namespace fld
}  // namespace wld

/** The list called `name`, if it is one of the port's own, else null. */
const wld::fld::item::ItemLotData* pce_FindItemList(const char* name);

/**
 * Whether the rooms' trees, bushes and blocks keep what is in them: in the Paper Tower and the Roguelike, whose rooms are only
 * passed through (features/paper_tower/tower.cpp).
 */
bool pce_AreItemsKeptIn();
