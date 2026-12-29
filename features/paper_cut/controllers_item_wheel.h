#pragma once
// The items as Paper Cut's code counts them (port/item_wheel.h), for the pictures (game_pictures.cpp).

namespace pce {
namespace paper_cut {

// The icons of the items have these numbers and on: above those of game_pictures.h, and each with its item's number.
const int ICON_ITEMS = 0x5000;
const int ICON_ITEMS_END = 0x6000;

/** What the game calls the icon ("ICON_ID_..."), null when the item isn't in this game or has none. */
const char* GetItemIconName(int icon);

/**
 * Has the game's own window use the item in this place of the bag, `target` 0: on Mario, 1: on the partner with him. False: it can't be
 * used on the field. It begins as soon as Mario can stop, and not at all if he can't for two seconds.
 */
bool UseItemOf(int slot, int target);

}  // namespace paper_cut
}  // namespace pce
