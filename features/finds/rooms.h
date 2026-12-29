#pragma once
// The Star Pieces and Shine Sprites of the rooms, also of those Mario isn't in: each has a flag of its own, and the data of the room
// that holds it names the flag. The rooms' files are read once, beside the game.

#include <string>

namespace pce {
namespace finds {

struct Found {
    int found = 0, all = 0;
};

/** Those in the rooms whose names begin with `start`: a room's, an area's three letters, or "" for the whole game. False: not read yet. */
bool Count(const std::string& start, Found* pieces, Found* sprites);

/** The room that has the item lying about, in a chest or in a block. "": none or several have it, or they aren't read yet. */
std::string FindItem(const std::string& item);

}  // namespace finds
}  // namespace pce
