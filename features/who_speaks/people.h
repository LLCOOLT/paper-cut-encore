#pragma once
// The people of the story who have names of their own.

#include <string>

namespace wld {
namespace fld {
namespace npc {
class Npc;
}
}  // namespace fld
}  // namespace wld

namespace who_speaks {

/**
 * The own name of a character of the field, "" for one without. Before the player has heard it, it is the game's "?????"
 * for those whom the game itself calls so, else "": then the name of their kind will do.
 */
std::u16string GetOwnName(const wld::fld::npc::Npc& npc);

/** One of our texts or the game's, "" when there is none. */
std::u16string GetAnyText(const char* label);

}  // namespace who_speaks
