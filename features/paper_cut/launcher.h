#pragma once
// Paper Cut's launcher, before the game starts: the window that chooses the player's copy, the linked games and the
// settings (core/settings/launcher_ui.cpp). What the program itself has to do for it comes from the host.

#include <functional>
#include <string>
#include <vector>

namespace pce {
namespace paper_cut {

struct LauncherHost {
    std::string data;    // the data folder: translated shaders, logs
    std::string chosen;  // the folder the program was started with; empty: none
    /** Folders looked at for a copy of the game each time the launcher opens; those without one are left out. */
    std::vector<std::string> places;
    /** The game stands still behind it and goes on afterwards: its letters, controllers and sound have to be there again then. */
    bool isInGame = false;

    /** Whether the game is in `folder`, and where its files are; otherwise `*reason` says to the player what is wrong. */
    std::function<bool(const std::string& folder, std::string* files, std::string* reason)> findGame;
    std::function<bool()> isPrepared;
    /** Gets the game ready for this computer, once. It takes minutes, runs on a thread of its own and tells `progress` (0 to 1). */
    std::function<bool(const std::string& files, const std::function<void(double)>& progress, std::string* reason)> prepare;
    std::function<void()> cancelPrepare;

    /** A phone's own dialogs, which return when the player has answered; empty: closed without choosing. A computer isn't asked. */
    std::function<std::string()> askForFolder;
    std::function<std::string(const std::string& filter)> askForFile;
    std::function<void(const std::string& text)> tellProblem;
};

/** Shows the launcher. True: `*files` is the game to start, and it is ready. False: the player has closed the window. */
bool RunLauncher(const LauncherHost& host, std::string* files);

/** Between RunLauncher's start and end; null otherwise. */
const LauncherHost* GetLauncherHost();

}  // namespace paper_cut
}  // namespace pce
