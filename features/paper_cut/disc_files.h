#pragma once
// The files of the player's own GameCube disc, for what this game borrows of it: its pictures, its figures, its sounds, its words.
// They are read where the player has them (linked_gamecube.h links the disc) and never kept.
#include <stdint.h>

#include <string>
#include <vector>

namespace linked {

/** A disc is linked and has files. Any thread. */
bool HasDisc();
/** Another number for each disc that is linked or unlinked. */
unsigned GetDiscGeneration();
/** A file by its path on the disc: "msg/US/gor_00.txt". Empty: it isn't there. Any thread. */
std::vector<uint8_t> ReadDiscFile(const std::string& path);
bool HasDiscFile(const std::string& path);
/** The paths that begin with this, in their order. */
std::vector<std::string> ListDiscFiles(const std::string& start);
/** The disc's folder of the language of the game's text ("msg/US/"), another one when it lacks that; "" without a disc. */
std::string GetDiscTextFolder(bool* isJapanese);

/** One of the parts of the original's look is wanted: its switch and "Original look" are on and a disc is linked. */
bool IsOriginal(const char* key);

}  // namespace linked
