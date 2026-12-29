#pragma once
// A text of this game's features by Paper Cut's own translations (port/tr.h), which are known by the English text. Many of ours
// are the same words with other line breaks, places for numbers, a small letter or another last mark, so those are tried, too.

#include <string>

namespace pce {
namespace menu_language {

/** The text in Paper Cut's language, with the places for numbers and the line breaks that `english` has; "" when it has none. */
std::string Translate(const std::string& english);

}  // namespace menu_language
}  // namespace pce
