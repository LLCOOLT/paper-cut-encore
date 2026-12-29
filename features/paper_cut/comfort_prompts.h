#pragma once
// Whose buttons the game's texts show: Paper Cut's "Button prompts".
#include <string>

#include "button_glyphs.h"

namespace pce {
namespace paper_cut {

/** False: the game's own pictures stay. With Auto it is what player 1 used last. */
bool GetPromptStyle(GlyphStyle* style);

/** What stands for the game's button `control` (its place in input::Button) on player 1's controller or keyboard, and its name. */
GlyphSpec GetButtonLook(int control, GlyphStyle style, std::string* label);

/**
 * The game's button whose picture stands for `control` while the texts show the console's own: another one while a menu is up and
 * "Swap confirm and back" or a menu button of the player's own is set.
 */
int GetConsoleButton(int control);

}  // namespace paper_cut
}  // namespace pce
