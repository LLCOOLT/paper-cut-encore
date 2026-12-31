#pragma once
// What the host tells nn::fs: where the game's files and saves are on this machine. Set both before the game starts.
// Paths are UTF-8.

#include <functional>
#include <string>

namespace pce {
namespace files {

/**
 * What is behind the ROM mount: the folder with the player's extracted game files, a RomFS image or a .nup file of them, and with
 * `update` the same for the game's update, whose files count over the game's (rom_files.h). They are never written to.
 */
void SetRomDirectory(const std::string& path, const std::string& update = "");

/** Whether the player's copy of the game has this file or folder ("msg/KRko"), wherever it lies. Mods don't count. */
bool HasRomFile(const std::string& romPath);
bool HasRomFolder(const std::string& romPath);

/** The folder the save data is kept in; it is created when missing. Committed saves are in its "data" folder. */
void SetSaveDirectory(const std::string& path);
std::string GetSaveDirectory();

/**
 * For a mod layer: asked for every ROM file that is opened or looked up, with its path inside the ROM
 * ("font/a.bffnt"). Returning true makes nn::fs use `*hostPath` (a file, UTF-8) instead. It is called from several
 * threads at once. Directory listings are not redirected. The game looks for "<name>.zst" first, so a mod that
 * replaces a compressed file redirects the ".zst" name. Pass an empty function to remove it.
 */
typedef std::function<bool(const std::string& romPath, std::string* hostPath)> RomRedirect;
void SetRomRedirect(RomRedirect redirect);

/**
 * Makes the files of a folder of this machine readable by the game as "NAME:/file". They are read as they were when
 * their folder was first looked into. False: there is no such folder, or the name is taken.
 */
bool MountFolder(const char* name, const std::string& path);

}  // namespace files
}  // namespace pce
