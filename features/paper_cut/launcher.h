#pragma once
// Paper Cut's launcher, before the game starts: the window that chooses the player's copy, the linked games and the
// settings (core/settings/launcher_ui.cpp). What the program itself has to do for it comes from the host.

#include <functional>
#include <string>
#include <vector>

#include "pce/rom_files.h"

namespace pce {
namespace paper_cut {

struct LauncherHost {
    std::string data;    // the data folder: translated shaders, logs
    std::string chosen;  // the folder the program was started with; empty: none
    /** Folders looked at for a copy of the game each time the launcher opens; those without one are left out. */
    std::vector<std::string> places;
    /** The game stands still behind it and goes on afterwards: its letters, controllers and sound have to be there again then. */
    bool isInGame = false;

    /** Whether the game is in `chosen` (a folder, a RomFS image or a .nup file), and where its files are, with the update that belongs to
     * them; otherwise `*reason` says to the player what is wrong. */
    std::function<bool(const std::string& chosen, files::RomSource* game, std::string* reason)> findGame;
    /** Whether the game's update is there without the game, and where. */
    std::function<bool(const std::string& chosen, std::string* update)> findUpdate;
    /** An update that lies beside the game; "": none. `game` is RomSource::game, as in the two below. */
    std::function<std::string(const std::string& game)> findUpdateBeside;
    /** The update that the player laid over a game; for "" the one that was added before there was a game for it. */
    std::function<std::string(const std::string& game)> getUpdateOf;
    std::function<void(const std::string& game, const std::string& update)> setUpdateOf;
    std::function<bool()> isPrepared;
    /** Gets the game ready for this computer, once. It takes minutes, runs on a thread of its own and tells `progress` (0 to 1). */
    std::function<bool(const files::RomSource& game, const std::function<void(double)>& progress, std::string* reason)> prepare;
    std::function<void()> cancelPrepare;

    /** A phone's own dialogs, which return when the player has answered; empty: closed without choosing. A computer isn't asked. */
    std::function<std::string()> askForFolder;
    std::function<std::string(const std::string& filter)> askForFile;
    /** Android's access to the player's files, asked for again when it was taken back; "": for the game played last. True: it is there again. */
    std::function<bool(const std::string& chosen)> askForFilesIn;
    std::function<void(const std::string& text)> tellProblem;
};

/** Shows the launcher. True: `*game` is the game to start, and it is ready. False: the player has closed the window. */
bool RunLauncher(const LauncherHost& host, files::RomSource* game);

/** Between RunLauncher's start and end; null otherwise. */
const LauncherHost* GetLauncherHost();

/** Looks again which versions the copies on the list are: one has been given its update. */
void NoteVersions();

}  // namespace paper_cut
}  // namespace pce
