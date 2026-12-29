#pragma once
// The GameCube game's numbers for this game's names. Paper Cut's own code counts items, flags and words, this game names
// them; the import of GameCube saves knows which is which.

namespace pce {
namespace paper_cut {

/** This game's name of an item, or null when it has none like it. */
const char* FindItem(int number);
/** This game's name of a saved flag (GSWF) or word (GSW), or null. */
const char* FindFlag(int number);
const char* FindWord(int number);
/** How many of the flags whose names begin with `start` are set in the file in play. */
int CountFlags(const char* start);

}  // namespace paper_cut
}  // namespace pce
