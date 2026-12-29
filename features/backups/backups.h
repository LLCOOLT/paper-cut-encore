#pragma once
// Copies of the save folder, and putting other saves in the place of the game's own.

#include <stdint.h>

#include <filesystem>
#include <string>
#include <vector>

namespace pce {
namespace backups {

/** Whether the game reads or writes its saves right now. */
bool IsGameSaving();

/** The two buttons of Saves > Back up everything (paper_cut/comfort_saves.cpp), once Mario can walk. */
void Make();
void OpenList();

/**
 * Copies the saves and the notes beside them into "backups/TIME" of the save folder; with `isWhole` also the library, the
 * older saves, the records and the settings. Of the others only the newest ten stay. Returns the folder's name, or nothing.
 */
std::string MakeBackup(bool isWhole = false);

/**
 * The files of `from` become the game's saves; with `keepsOthers` the saves that `from` has no file for stay. The game
 * takes them up the next time it opens its saves. What it has in memory is not changed: go back to the title afterwards.
 */
bool ReplaceSaves(const std::filesystem::path& from, bool keepsOthers);

/**
 * One file becomes the save of the file `slot` (0 to 3), whatever its name is; the other saves stay. For the rest it is
 * like ReplaceSaves.
 */
bool ReplaceSave(const std::filesystem::path& file, int slot);

/** Whether these are the bytes of a save as the game wrote them: one that was cut off or changed on its way isn't. */
bool IsWholeSave(const std::vector<uint8_t>& bytes);

/** Whether a file has the name of a save of the game, "data00_0.bin" and so on, and is a whole one. */
bool IsSaveFile(const std::filesystem::path& file);

/** The time now as a name for a folder. */
std::string GetTimeName();

}  // namespace backups
}  // namespace pce
