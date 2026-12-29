#pragma once
// Paper Cut's "Battle status".

namespace pce {
namespace speech {

/** Reads who is how well off in the battle, and writes it in the game's help window. False: no battle is on. */
bool ReadBattle();

}  // namespace speech
}  // namespace pce
