#pragma once
// Encore's own texts call the character picked in Mario's place by his name too, as Paper Cut's do.
#include <string>

namespace pce {
namespace play_as {

/** `text`, which has `label` in a feature's text file, or a copy with the other name that lasts. */
const std::u16string* SwapOwnText(const std::string& label, const std::u16string* text);

}  // namespace play_as
}  // namespace pce
