#pragma once
// What the randomizer has put into the game's data (placing.cpp).

#include <string>

namespace pce {
namespace randomizer {

/** The item that lies at the place since its room was last loaded. It can differ from the file's, if that changed since. */
std::string GetLying(size_t place);

}  // namespace randomizer
}  // namespace pce
