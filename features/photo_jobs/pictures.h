#pragma once
// Pictures of what is on the screen, as PNG files in folders of the save folder.

#include <string>
#include <vector>

namespace pce {
namespace photo_jobs {

/** The folder in the save folder, which is made if it is missing. UTF-8. */
std::string GetFolder(const std::string& name);
/** Saves the screen as "PREFIX_DATE_TIME.png" in the folder and returns the whole path; empty: it couldn't be saved. */
std::string Take(const std::string& folder, const std::string& prefix);
/** How many frames old the picture is that Take() saves: so long a window has to be gone. */
const int AGE = 6;

}  // namespace photo_jobs
}  // namespace pce
