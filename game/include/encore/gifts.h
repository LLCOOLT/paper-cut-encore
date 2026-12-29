#pragma once
// What a randomizer's file has scenes and shops hand over in place of their own (features/paper_cut/world_gifts.cpp).

namespace wld {
namespace fld {
namespace item {
class Item;
}
}  // namespace fld
}  // namespace wld

/** What Mario really gets for boots or a hammer he has already: the next better ones. */
const char* pce_GetProgressiveItem(const char* id);
/** A script asks for a number of the table of parameters. */
void pce_NoteParameter(const char* id);
/** Coins are shown that stand for this item; null: only coins. */
const char* pce_GetGiftForCoins();
/** A script adds coins, or medals of the parlor. True: Mario has got something else in their place. */
bool pce_GivesGiftForCoins();
/** A script puts the item it has shown into the bag. */
void pce_TookGift(const wld::fld::item::Item* item);
/** The partner beside Mario is to say this line of a scene: true when it is one that only the joining partner says. */
bool pce_LeavesLineOut(const char* line);
/** Whether a shelf sells `id` only once, and that it was bought there. */
bool pce_IsSoldOnce(const char* id);
void pce_SoldOnce(const char* id);
