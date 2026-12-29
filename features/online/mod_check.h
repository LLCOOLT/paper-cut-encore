#pragma once
// The mods of two games that want to play together.

#include <string>

namespace pce {
namespace online {

/** The names of this game's mods that change how it plays, one a line, and with each what its files are like. */
std::string GetModList();
/** Why games with these two lists can't play together, in Paper Cut's English words; "": they can. */
std::string CompareMods(const std::string& own, const std::string& theirs);

}  // namespace online
}  // namespace pce
