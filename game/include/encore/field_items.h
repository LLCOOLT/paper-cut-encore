#pragma once
// Items on the field that must not be lost (features/paper_cut/field_items.cpp): the important things, the badges, and
// whatever a flag of the story marks as taken.

namespace wld {
namespace fld {
namespace item {
class Item;
}  // namespace item
}  // namespace fld
}  // namespace wld

/** `item` has just been put where it appears. */
void pce_NoteItemPlace(const wld::fld::item::Item* item);
/** `item` has sunk and is about to go. True: it is one of those, and lies where it appeared again. */
bool pce_KeepFallenItem(wld::fld::item::Item* item);
/** The same for one of them that fell out of the room; to be called in each of its frames. */
void pce_KeepLostItem(wld::fld::item::Item* item);
