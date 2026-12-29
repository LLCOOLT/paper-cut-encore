#pragma once
// The windows of the system the program runs on: choosing a folder or a file, showing one, the clipboard,
// and archives. Paths and texts are UTF-8.

#include <string>
#include <vector>

namespace pce {
namespace shared {

/** Asks for a folder in a window of its own; the game goes on meanwhile. False: one is being asked for already. */
bool StartFolderChoice(const std::string& title);
/**
 * Asks for a file in the same way; TakeFolderChoice then gives the file. `kind` names what is looked for, `patterns` are
 * its endings ("*.a;*.b"); the player can switch to all files.
 */
bool StartFileChoice(const std::string& title, const std::string& kind, const std::string& patterns);
/** True once when the window has closed; `*folder` is empty when nothing was chosen. */
bool TakeFolderChoice(std::string* folder);
/** Whether this system has such a window. */
bool CanChooseFolder();

/** Opens the folder of a file, with the file marked. */
bool ShowFile(const std::string& path);
/** Opens a folder. */
bool ShowFolder(const std::string& path);

/** Opens an address of the web (https://...) in the browser. */
bool OpenAddress(const std::string& address);

/** The text the player has copied, or nothing. */
std::string GetClipboard();
bool SetClipboard(const std::string& text);

/** The folder a browser puts downloads into, or nothing. */
std::string GetDownloadsFolder();

/**
 * Unpacks an archive (.zip, .7z, .rar and what else the system's own program for it reads) into a folder that exists.
 * It waits until that is done, so call it from a thread of its own. False: it can't be read.
 */
bool Unpack(const std::string& archive, const std::string& folder);
/** Packs all that is in a folder into an archive that isn't there yet; its kind is that of its name (.zip). It waits, too. */
bool Pack(const std::string& folder, const std::string& archive);
/** The paths in an archive, with '/'; none when it can't be read. It waits, too. */
std::vector<std::string> ListArchive(const std::string& archive);

}  // namespace shared
}  // namespace pce
