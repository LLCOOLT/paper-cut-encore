#pragma once
// What the game asks the randomizer (features/paper_cut/world_placing.cpp). In a file that isn't randomized each changes nothing.

#include "types.h"

namespace wld {
namespace fld {
namespace item {
struct SetupParam;
}
namespace data {
struct ItemData;
}
}  // namespace fld
}  // namespace wld

namespace wld {
namespace btl {
class CommandWork;
}
}  // namespace wld

/**
 * Partner moves found as items (features/paper_cut/world_moves.cpp): has `list` list the partner's moves of a battle, but
 * only the ones learned in such a file; how many rows the party menu has for partner `id`, by rank `count`; and which of the
 * four moves row `row` shows.
 */
void pce_ListPartyMoves(wld::btl::CommandWork* command, s32* count, void (*list)(wld::btl::CommandWork*, s32*));
s32 pce_CountPartyMoves(s32 id, s32 count);
s32 pce_GetPartyMoveSlot(s32 id, s32 row);

/** The data of a map is loaded, but nothing made from it yet: puts the seed's items into it. */
void pce_PlaceItems();

/** An item is about to be made: may give it another id. */
void pce_PrepareItem(wld::fld::item::SetupParam* param);

/** Whether an object's list of items is one of the randomizer's own, which gives its item without any conditions. */
bool pce_IsPlacedList(const char* name);

/** What an item that lies in its place (`dispos`, its record) looks like: another item for the randomizer's mystery items. */
const wld::fld::data::ItemData* pce_GetShownItem(const wld::fld::data::ItemData* item, const void* dispos);
/** The item they all look like, whose model every map needs then; null: they look as they are. */
const wld::fld::data::ItemData* pce_GetMysteryItem();

/**
 * The fortune teller speaks of a place of `item`, her fortune number `number`: the label of a text about where one is in
 * this file, or null for her own.
 */
const char* pce_GetReading(const char* item, s32 number);
