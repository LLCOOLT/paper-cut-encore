#pragma once
// Items that belong to the player but could not be handed over where they lay: the bag was full at a Shine Sprite block, or
// the room still held the game's own item. The save counts them, so none is lost; they come as soon as there is room.

#include <string>

namespace pce {
namespace randomizer {

/** Gives the item later. It has to be one of the table's (places.h). */
void Owe(const std::string& item);

}  // namespace randomizer
}  // namespace pce
