#pragma once
// The options that only this game has, and every mode: two of the menu's lists, which the Settings tab opens (Paper Cut's own
// pages have no rows for them), and the title its modes.

#include <functional>
#include <string>

namespace pce {
namespace own_options {

/** The options without a row of Paper Cut's (paper_cut/settings_links.h), by their groups and features. */
void OpenOptions();
/** All modes that are shown, by their kinds. `chosen`: gets the one the player wants; null: it begins once Mario can walk. */
void OpenModes(std::function<void(const std::string& mode)> chosen = nullptr);

}  // namespace own_options
}  // namespace pce
