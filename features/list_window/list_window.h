#pragma once
// A question with a list of any length, in the game's message window. For features that open one on the field.

#include <functional>
#include <string>
#include <vector>

namespace wld {
namespace fld {
namespace player {
class Player;
}
}  // namespace fld
}  // namespace wld

namespace pce {
namespace list_window {

/** Mario when he stands on the field and can walk, else null. */
wld::fld::player::Player* GetFreePlayer();

/** A script that stops Mario was started. Until it does, GetFreePlayer finds nobody, so that no second one begins. */
void TakePlayer();

/**
 * Opens the list; `back` is its last row, which B takes too. `choose` gets the row that was chosen, and nothing is called
 * for `back`. Only while GetFreePlayer finds Mario. One list at a time.
 */
void Open(const std::u16string& text, const std::vector<std::u16string>& rows, std::function<void(size_t)> choose);

/** The text with this label, a feature's or the game's own. */
std::u16string GetText(const char* label);

}  // namespace list_window
}  // namespace pce
