#pragma once
// What each mode lends Mario (game/include/encore/lent_moves.h).

#include <string>

namespace pce {
namespace lent_moves {

enum Move { MOVE_PLANE = 1, MOVE_PAPER = 2, MOVE_TUBE = 4, MOVE_BOAT = 8, MOVE_ALL = 15, MOVE_SPRING = 16 };
enum Lender { LENDER_TOWER, LENDER_LEVEL, LENDER_COUNT };

/** What the mode lends from now on; 0 for nothing. */
void Lend(Lender lender, unsigned moves);
/** The forms that a first adventure has at this story event. */
unsigned GetMovesOfStory(const std::string& event);

}  // namespace lent_moves
}  // namespace pce
