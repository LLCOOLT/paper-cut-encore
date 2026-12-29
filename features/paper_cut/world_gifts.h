#pragma once
// What scenes and shops hand over in place of their own (world_gifts.cpp).

#include <string>
#include <vector>

namespace pce {
namespace paper_cut {

/** A script shows coins that stand for this thing, "" for the coins themselves; as it adds them, Mario gets it and the flag is set. */
void SetGift(const std::string& item, const std::string& flag);
/** Into the bag, or later when there is room (world_placing.cpp). `had`: how many Mario had before the game showed it. */
void GiveOrOwe(const char* item, int had);

/** A shop is set up: none of its shelves sells a find yet. */
void ForgetShelves();
/** The shelf of the shop's goods, counted from 0, sells `item` in place of its own. */
void NoteShelfOwn(int shelf, const std::string& item, const std::string& own);
/** What the shelf just bought from sells in the game itself, null when that is `item`. */
const char* GetShelfOwn(const char* item);
/** One does: the flag is set when it is bought. `isSoldOut`: the shelf is empty then. */
void AddShelf(const std::string& item, const std::string& flag, bool isSoldOut);

}  // namespace paper_cut
}  // namespace pce
