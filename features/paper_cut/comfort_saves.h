#pragma once
// What the buttons of Paper Cut's Saves page open: pages of the game's own, each in the folder that has the way of doing it.
// To be called while Mario can walk.

#include <string>

namespace pce {
namespace paper_cut {
/** Presses the page's button with this label of a text. False: there is none, or it needs a file. */
bool PressSavesButton(const std::string& label);
}  // namespace paper_cut
namespace save_backups {
/** The dated backups of each file, to put one back. */
void OpenFiles();
}  // namespace save_backups
namespace import_saves {
/** A save of the GameCube version, of a console or of an emulator, into one of the files. */
void OpenStart();
/** The file that is played, into a save of the GameCube version. */
void OpenExport();
/** A save was dropped on the window and its page is still to come (dropped.cpp). */
bool IsDropWaiting();
}  // namespace import_saves
namespace switch_saves {
/** All saves from a folder, and all saves into one. */
void AskBringIn();
void AskHandOut();
/** The settings and saves of another copy of this program. */
void AskOlderFolder();
}  // namespace switch_saves
namespace save_library {
/** The files kept beside the four of the title screen, and the four put among them. */
void OpenList();
void AddAll();
}  // namespace save_library
}  // namespace pce
