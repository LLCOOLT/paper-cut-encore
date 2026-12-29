#pragma once
// All keys and buttons under a name.

#include <string>
#include <vector>

#include "comfort_bindings.h"

namespace pce {
namespace paper_cut {

/** Every key and button as lines of text, and back (comfort_bindings.cpp). What a line doesn't name stays as it is. */
std::vector<std::string> GetBindingLines();
void SetBindingLines(const std::vector<std::string>& lines);

/** The list of the profiles in the game's window, on top of the page that is open. */
void OpenBindingProfiles();
/** The same on the full page. */
void DrawBindingProfiles();

}  // namespace paper_cut
}  // namespace pce
