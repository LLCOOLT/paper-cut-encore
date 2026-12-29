#pragma once
// The values of the options, in the file settings.txt of the save folder. The game's own save knows nothing of them.
// The game's source asks
// for them with pce_GetOption (encore/features.h). Only the main thread may change a value; every thread may read one.

#include <string>

namespace pce {
namespace features {

struct Option;

/** The option called "FOLDER.NAME", or null. */
const Option* FindOption(const std::string& key);

/** Its value: what the player has set, else the default; 0 when there is no such option. */
int GetSetting(const char* key);

/** The value for this run only, before the game starts; the file keeps the player's own until they change it. */
void HoldSetting(const std::string& key, int value);

/** Sets the value and writes the file. False: the value can't be, or only the file can't be written. */
bool SetSetting(const std::string& key, int value);

}  // namespace features
}  // namespace pce
