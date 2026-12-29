#pragma once
// The places the randomizer uses, read from the player's own game data at run time: what each map puts on its ground, and
// what its chests, blocks, panels, bushes and trees hold. A place is known by the flag the save keeps for it.

#include <string>
#include <vector>

#include "generator.h"
#include "math/vector.h"

namespace pce {
namespace randomizer {

/** Where a place is in the data of a map. A few places are in two maps, such as a train's two states. */
struct Spot {
    enum Table { TABLE_ITEMS, TABLE_OBJECTS, TABLE_ANIMATED };
    std::string map, name;
    Table table;
    size_t place;
    bool isShineBlock;  // its script makes the item itself (placing.cpp)
    math::Vec3 position;
    std::string own;  // the text the game's data has there: an item, or the item list of an object
    bool hasOwn;      // false: none
};

enum Kind { KIND_GROUND, KIND_CHEST, KIND_BLOCK, KIND_HIDDEN_BLOCK, KIND_PANEL, KIND_PLANT, KIND_SHINE_BLOCK, KIND_COUNT };

/** Anything with a flag that gives one item, also what no seed of this folder uses: keys, coins, what a script hands out. */
struct AnySpot {
    Spot spot;         // its `place` means nothing here
    std::string item;  // its own
    std::string flag;
    bool isHidden;     // a script brings it out
};

struct Table {
    std::vector<AnySpot> all;
    std::vector<Place> places;  // sorted by their flags
    std::vector<Kind> kinds;    // for each place
    std::vector<int> numbers;   // for each place: 0, or its number among those of its kind in its map
    std::vector<Spot> spots;
};

/** Read the first time it is asked for, when a file is being played. Empty if the data can't be read. */
const Table& GetTable();

/** The pool an item belongs to; 0: it never moves. */
unsigned GetPool(const std::string& item);

/** The first letters of a place's map, which stand for the area. */
std::string GetArea(const Place& place);
std::u16string GetAreaName(const std::string& area);
/** "Petalburg 01: chest 2". */
std::u16string GetPlaceName(size_t place);
/** The text without tags and other control characters, which only the game's own messages may have. */
std::u16string CleanText(const std::u16string& text);
/** The name the game gives an item, in its language. */
std::u16string GetItemName(const std::string& item);

}  // namespace randomizer
}  // namespace pce
