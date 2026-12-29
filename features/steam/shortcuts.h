#pragma once
// Steam's list of the player's non-Steam games: <Steam>/userdata/ACCOUNT/config/shortcuts.vdf. It is a tree in bytes: a
// kind (0 a map, 1 a text, 2 a number of 32 bits, 7 one of 64), a name that ends with a zero, and the value; 8 ends a map.

#include <stdint.h>

#include <string>
#include <vector>

namespace pce {
namespace steam {

struct Game {
    std::string name;
    std::string program;    // its path
    std::string folder;     // where it is started
    std::string arguments;
};

/**
 * Adds the game to the list in `bytes` (which may be empty), or brings its entry up to date. The other entries stay as they
 * are. False: the list has something unknown in it, and nothing is changed.
 */
bool AddGame(std::vector<uint8_t>* bytes, const Game& game);

}  // namespace steam
}  // namespace pce
