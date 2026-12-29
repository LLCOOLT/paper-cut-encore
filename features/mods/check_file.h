#pragma once
#include <filesystem>
#include <string>

namespace pce {
namespace mods {

/**
 * Whether a file that a mod gives in the place of one of the game's can be read as what its name says: packed files are whole,
 * and those whose header says what they are and how long are that, and as long. The game itself doesn't look and would stop.
 * Kinds that have no such header are taken as they are. False, with why in a few English words.
 */
bool IsFileSound(const std::filesystem::path& file, std::string* why);

}  // namespace mods
}  // namespace pce
