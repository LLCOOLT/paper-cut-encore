#pragma once
// How the costumes look from behind, where the game has no such picture: it draws a Koopa, a Buzzy Beetle, a Spiny, a Boo and a
// Bob-omb's key from the side only. So their backs are put together from what it does draw: Koops's shell from outside, the
// spikes, a Boo without its face, the outer half of the key's handle and the same the other way round.

#include <memory>

namespace linked {
struct Picture;
}

namespace pce {
namespace wardrobe {

enum Back { BACK_NONE, BACK_KOOPA, BACK_BUZZY, BACK_SPINY, BACK_BOO, BACK_KEY };

/** The picture, with the shape of the Boo's (PAPER_FILE's) round it; null when the game's own can't be read. Made once. */
std::shared_ptr<const linked::Picture> GetBackPicture(Back back);

}  // namespace wardrobe
}  // namespace pce
