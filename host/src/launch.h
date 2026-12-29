#pragma once
// How the program was started: its arguments, the environment, and where that puts the player's files.
//
//   --game=FOLDER   the folder the player extracted from their own copy of the game: its RomFS or a folder above it. It is
//                   checked: only version 1.0.1 is taken.
//   --data=FOLDER   where saves, settings, translated shaders and logs go. Otherwise RECOMPLAUNCHER_DATA says it, or with
//                   --game or the launcher it is the folder "data" beside the program.
//   --prepare       translates the game's shaders into the data folder, without a window, and ends (prepare.h).
//   --launcher      opens the window that chooses the game and the settings first (launcher.h). Without a folder it also
//                   comes when the player started the program by hand; a program that starts it gets an error instead.
//   --version       prints the version and ends.
//   --rom FOLDER --save FOLDER, or PCE_ROM, PCE_SAVE, PCE_SHADERS, PCE_LOG, PCE_DUMP: for development, taken as they are.
//
// All paths are UTF-8.

#include <string>
#include <utility>
#include <vector>

namespace pce {
namespace host {

/** What the program returns when it does not come to playing. recomplauncher.json explains them to the player; 3 is what a
 *  program that aborts returns. */
enum ExitCode {
    EXIT_CODE_GAME = 1,       // no folder with the game, or not a version that works
    EXIT_CODE_DATA = 2,       // the data folder can't be written
    EXIT_CODE_SHADERS = 4,    // the game's shaders could not be translated
    EXIT_CODE_GRAPHICS = 71,  // no Vulkan
};

struct Launch {
    std::string game;
    std::string save = "save";
    std::string shaders;
    std::string log;
    std::string dump;
    std::string data;  // empty: development, where nothing is prepared
    std::vector<std::pair<std::string, std::string>> links;  // "pm64", "spm" or "ss", and the player's own copy of that game
    bool isPreparing = false;
    bool isFullScreen = false;
    bool isChoosing = false;  // the launcher comes first, and `game` may be empty
};

/** False: the program ends with `*exitCode`; the reason has been told. */
bool ReadLaunch(int argc, char** argv, Launch* launch, int* exitCode);

/** Finds the game's files in `folder`, up to two folders down. False: `*reason` says to the player what is wrong. */
bool FindGame(const std::string& folder, std::string* game, std::string* reason);

/** From the desktop, and not by RecompLauncher, a console or a test. */
bool IsStartedByHand();

/** Tells the player why the program can't go on: on stderr, and in a box unless the launcher does it. */
void TellProblem(const std::string& text);

/** Sends stderr to this file. The last one is kept beside it as "previous-NAME". */
void OpenLog(const std::string& path);
/** The file that OpenLog opened last, or nothing: until then the log of the last run still has its own name. */
const std::string& GetOpenLog();
bool HasVulkan();

}  // namespace host
}  // namespace pce
