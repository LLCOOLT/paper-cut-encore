#pragma once
// The system's window for choosing a file. Paths and texts are UTF-8.

#include <string>

namespace pce {
namespace import_saves {

/** Whether this system has such a window. */
bool CanChooseFile();
/** Opens it; the game goes on meanwhile. False: it is open already. */
bool StartFileChoice(const std::string& title);
/** True once when it has closed. `*path` is empty when nothing was chosen. */
bool TakeFileChoice(std::string* path);

}  // namespace import_saves
}  // namespace pce
