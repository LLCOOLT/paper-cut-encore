#pragma once
// The words of the player's own GameCube disc in the place of this game's.
#include <string>

namespace linked {

/** The disc says the text with this label, not this game: whoever marks texts as features' own leaves it alone. */
bool IsDiscText(const char* label);
/** A text of the disc, by its label, as it is there; in UTF-16. Empty: none. */
std::u16string GetDiscText(const std::string& label);

}  // namespace linked
