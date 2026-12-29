#pragma once
// Options that this game had before, and whose lines still stand in a player's settings.txt.

#include <string>

namespace pce {
namespace features {

/** What settings.txt says for `key`, "battle_music.petal"; empty: nothing. It needn't be an option any more. */
std::string ReadOldSetting(const std::string& key);

}  // namespace features
}  // namespace pce
