#pragma once
// What a file or folder with a copy of a game is, told by its first bytes and never by its name. Nothing is decrypted, and
// nothing is read but the headers. It knows nothing of the running game, so that any thread may ask.

#include <filesystem>
#include <string>

namespace pce {
namespace game_files {

enum Kind {
    KIND_NONE,             // no copy of a game
    KIND_THIS_GAME,        // the Switch version, 1.0.1: its extracted files, or a RomFS image or .nup of them
    KIND_OLD_VERSION,      // the same, 1.0.0, which plays, too
    KIND_OTHER_VERSION,    // the same, but another version, or some of it is missing
    KIND_UPDATE,           // the files of its update alone
    KIND_CONSOLE_PACKAGE,  // .nsp, .xci, .nca and the like: encrypted
    KIND_PM64,             // Paper Mario for Nintendo 64
    KIND_CARTRIDGE,        // another game for it
    KIND_SPM,              // Super Paper Mario in a kind of file that keeps it decrypted (RVZ, WIA)
    KIND_SPM_PLAIN,        // the same, encrypted as on the disc
    KIND_TTYD,             // the GameCube version of this game
    KIND_DISC,             // another GameCube or Wii disc
    KIND_DAMAGED,          // it can't be read, or its size can't be
};

struct Dump {
    Kind kind = KIND_NONE;
    std::string id;  // the game's number on a disc ("G8ME01") or cartridge ("NMQE")
};

Dump Identify(const std::filesystem::path& path);

}  // namespace game_files
}  // namespace pce
