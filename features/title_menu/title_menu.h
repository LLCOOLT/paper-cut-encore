#pragma once
// The title's Modes page (title_menu.cpp): a mode chosen there begins once the file of its own is loaded.
#include <functional>

namespace pce {
namespace title_menu {

/** The Modes page is up over the title: what needs a file in the field can be chosen all the same. */
bool IsModesPageUp();
/**
 * A row of that page was chosen, and `said` is what it answered. If that is only that it needs the field, `start` is kept to be called
 * there again, and it is true: the page is to close.
 */
bool KeepStart(const char* said, std::function<const char*()> start);

}  // namespace title_menu
}  // namespace pce
