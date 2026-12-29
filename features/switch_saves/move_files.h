#pragma once
// Brings the files of another save folder into this one as the program starts. It may be stopped at any moment, by a power cut or by
// the player: the next start then goes on, and until everything is copied nothing of what is here has changed.

#include <filesystem>
#include <string>

namespace pce {
namespace switch_saves {

/** The folder is taken at the next start (the first line of this file in the save folder). */
extern const char MOVE_NOTE[];

enum MoveResult {
    MOVE_NOTHING,      // no folder is noted
    MOVE_DONE,         // everything is here
    MOVE_NO_FOLDER,    // the folder is gone, or holds no saves and settings: nothing was changed
    MOVE_NOT_COPIED,   // no room, or a file can't be read: nothing was changed
    MOVE_GOES_ON,      // a file here can't be replaced now; the next start goes on
};

bool IsSaveFolder(const std::filesystem::path& folder);
/** False: the note can't be written. */
bool NoteMove(const std::filesystem::path& here, const std::filesystem::path& from);
/**
 * Does what is noted in the folder `here`. The files here are copied into "backups/BACKUP" first. `step` is called before each change
 * on the disk, for tests that stop there; null: none.
 */
MoveResult FinishMove(const std::filesystem::path& here, const std::string& backup, void (*step)() = nullptr);

}  // namespace switch_saves
}  // namespace pce
