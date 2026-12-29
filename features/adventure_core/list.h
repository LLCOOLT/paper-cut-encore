#pragma once
// A message with a list under it, for the scripts of the adventure options.

#include <string>
#include <vector>

#include "types.h"

namespace pce {
namespace adventure {

/**
 * Makes the text `label` the message `text` with these rows (at most six) to choose from. The script shows it with
 * msg::Print(label), which returns the row; B takes the last.
 */
void SetListText(const char* label, const std::u16string& text, const std::vector<std::u16string>& rows, s32 cursor);

/** The game's own text with this label, empty when there is none. */
std::u16string GetGameText(const char* label);

}  // namespace adventure
}  // namespace pce
