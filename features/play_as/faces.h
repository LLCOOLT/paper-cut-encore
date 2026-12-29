#pragma once
// The face of the one played in Mario's place, on the pictures that the game has of Mario's: the status bar, the lists of whom to use
// something on, the falling heads of Sweet Treat, and the coin of the Badge Points. features/wardrobe puts them there.

#include <memory>

#include "../wardrobe/png.h"

namespace pce {
namespace wardrobe {
struct Style;
}
namespace faces {

/** The pictures of one pick in one set of colours. */
struct Set;

/** Every so often, on the game's own thread: who is played (PORT_PLAY_AS_*) and in what colours. They are made on another thread. */
void Take(int pick, const wardrobe::Style& style);
/** Those that are ready, or null for Mario. Any thread may ask. */
std::shared_ptr<const Set> Get();
/** Has the heads of all three for the cards of the file select made, in their usual colours. Once is enough. */
void TakeCards();
/** Those, once they are ready. */
std::shared_ptr<const Set> GetCards();
/** The pick's picture in the place of the texture `name` of the file `file`, in any size; null: that one stays. */
const png::Picture* Find(const Set* set, const char* file, const char* name);
/** Whether a texture file has such pictures. */
bool HasFaces(const char* file);
/** The head alone, as it looks to the left; null for no set. */
const png::Picture* GetHead(const Set* set);

}  // namespace faces
}  // namespace pce
