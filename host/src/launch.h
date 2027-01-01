#pragma once
// How the program was started: its arguments, the environment, and where that puts the player's files.
//
//   --game=PLACE    the folder the player extracted from their own copy of the game (its RomFS, or a folder above it), or a
//                   RomFS image or .nup file of it. It is checked: only versions 1.0.0 and 1.0.1 are taken.
//   --update=PLACE  the same for the game's update alone. Its files count over the game's. A copy that is up to date needs
//                   none, and an update that lies in the game's folder is found without it.
//   --data=FOLDER   where saves, settings, translated shaders and logs go. Otherwise RECOMPLAUNCHER_DATA says it, or with
//                   --game or the launcher it is the folder "data" beside the program.
//   --prepare       translates the game's shaders into the data folder, without a window, and ends (prepare.h).
//   --launcher      opens the window that chooses the game and the settings first (launcher.h). Without a folder it also
//                   comes when the player started the program by hand; a program that starts it gets an error instead.
//   --version       prints the version and ends.
//   --rom FOLDER --save FOLDER, or PCE_ROM, PCE_ROM_UPDATE, PCE_SAVE, PCE_SHADERS, PCE_LOG, PCE_DUMP: for development, taken as they are.
//
// All paths are UTF-8.

#include <string>
#include <utility>
#include <vector>

#include "pce/rom_files.h"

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
    std::string game;    // a folder, a RomFS image or a .nup file
    std::string update;  // the same with the files of its update; empty: none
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

/**
 * Finds the game's files: `chosen` is a RomFS image or a .nup file, or a folder with the files or one of the two up to two
 * folders down. With the update that belongs to them, by what `data` remembers (known_games.h) or because it is in the same folder. False: `*reason`
 * says to the player what is wrong.
 */
bool FindGame(const std::string& chosen, const std::string& data, files::RomSource* game, std::string* reason);

/** Whether the system lets the program read what is in there; Android wants the player's leave for it, which can be taken back. */
bool CanReadFilesIn(const std::string& place);
/** Asks the player for that leave, and waits for the answer. True: the files can be read now, and couldn't be before. */
bool AskForFilesIn(const std::string& place);
/** Finds the update of the game where its files lie without the game's own. */
bool FindUpdate(const std::string& chosen, std::string* update);
/** An update that lies beside a copy of the game; "": none. */
std::string FindUpdateBeside(const std::string& game);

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
