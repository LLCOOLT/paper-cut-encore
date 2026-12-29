#pragma once
#include <string>

namespace pce {
namespace paper_cut {

/**
 * The launcher's pictures (its stage's cast, the menus' look) made from the game's `files` into the `user` folder, unless they
 * are there. Any thread; it takes a moment. False when the files gave none.
 */
bool MakeLauncherPictures(const std::string& user, const std::string& files);

}  // namespace paper_cut
}  // namespace pce
