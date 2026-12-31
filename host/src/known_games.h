#pragma once
// Which copy of the game the player chose, kept in the data folder from one start to the next.
//
//   DATA/games.txt      the copy played last. A folder stands in the first line. A RomFS image or a .nup file stands in the second, below an
//                       empty one: version 0.1.0 can't read it, and shows its launcher when the first line is empty.
//   DATA/updates.txt    "GAME<tab>UPDATE" a line: the update whose files are laid over that copy. Without GAME: an update that
//                       was added before the game was. (0.1.0 doesn't know the file, and plays the game as it is.)

#include <string>

#include "pce/rom_files.h"

namespace pce {
namespace host {

/** A path as it is kept, and back: on a phone the app's own folder may be another one after an update of the app. */
std::string StoreRememberedPath(const std::string& path);
std::string ResolveRememberedPath(const std::string& stored);

/** "": none. */
std::string GetLastGame(const std::string& data);
void SetLastGame(const std::string& data, const std::string& game);

/** The update that the player laid over the game; "": none. It may have been moved since. */
std::string GetUpdateOf(const std::string& data, const std::string& game);
/** `update` "": none any more. */
void SetUpdateOf(const std::string& data, const std::string& game, const std::string& update);

}  // namespace host
}  // namespace pce
