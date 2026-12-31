#pragma once
#include <stdint.h>

#include <string>
#include <vector>

#include "pce/rom_files.h"

namespace pce {
namespace paper_cut {

/**
 * The launcher's pictures (its stage's cast, the menus' look) made from the `game`'s files into the `user` folder, unless they
 * are there. Any thread; it takes a moment. False when the files gave none.
 */
bool MakeLauncherPictures(const std::string& user, files::RomFiles& game);

/** A .zst file of the game, unpacked. */
bool ReadUnpacked(files::RomFiles& game, const std::string& path, std::vector<uint8_t>* bytes);

}  // namespace paper_cut
}  // namespace pce
