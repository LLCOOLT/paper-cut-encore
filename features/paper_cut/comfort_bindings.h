#pragma once
// Choosing the keys and buttons: the game's own and those of Paper Cut's actions.

namespace pce {
namespace paper_cut {

/** A key or button is being asked for: nothing else may take what is pressed. */
bool IsAskingForButton();
/**
 * The list of them in the game's window, once Mario can walk (for the Start menu, where the page of the settings can't be
 * drawn). Null, or why not.
 */
const char* OpenBindings();

}  // namespace paper_cut
}  // namespace pce
