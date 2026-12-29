#pragma once
// When the player's files are loaded and saved, and what a saved file is known by. For the main thread.

#include <filesystem>
#include <string>

namespace pce {
namespace shared {

/** The number of the file being played, 0 to 3. */
int GetSlot();
/** Where the program keeps the save of a file. */
std::filesystem::path GetSaveFile(int slot);
/**
 * A short text that is the same for the same save and another for every other one, also in another of the four places.
 * Empty: there is none.
 */
std::string GetSaveMark(int slot);
/** The same for a save wherever it lies. */
std::string GetFileMark(const std::filesystem::path& file);

/**
 * A global object of this type has `saved` called after a save of the file being played was written. `before` is the mark
 * of the save it took the place of, empty for the first one of a new file.
 */
struct WhenSaved {
    explicit WhenSaved(void (*saved)(int slot, const std::string& before));
};

/**
 * A global object of this type has `loaded` called when the player has chosen a file in the list, before the game goes
 * to its room: what it changes in the player's file (pouch::g_PouchData) counts.
 */
struct WhenLoaded {
    explicit WhenLoaded(void (*loaded)(int slot));
};

/** The save system is reading or writing. */
bool IsSaving();

}  // namespace shared
}  // namespace pce
