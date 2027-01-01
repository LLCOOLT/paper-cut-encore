#pragma once
// The game's own files wherever the player has them: a folder with what was extracted from the cartridge, one plain RomFS
// image, or a .nup file (an open container, which may have the game's update in it as well), and over any of them the files of
// the update from another. All is read in place. Nothing here decrypts anything.
// Paths on this machine are UTF-8; paths in the game are as in "ui/icon/icon.bntx.zst".

#include <stddef.h>
#include <stdint.h>

#include <memory>
#include <string>
#include <vector>

namespace pce {
namespace files {

/** Where a copy of the game lies: each a folder, a RomFS image or a .nup file. `update` may be empty; its files count over the game's. */
struct RomSource {
    std::string game;
    std::string update;
    bool operator==(const RomSource& other) const { return game == other.game && update == other.update; }
    bool operator!=(const RomSource& other) const { return !(*this == other); }
};

enum RomProblem {
    ROM_FINE,
    ROM_NOT_THERE,
    ROM_UNREADABLE,  // a file, but the system doesn't let it be read
    ROM_OTHER_KIND,  // a file that is neither a RomFS image nor a .nup
    ROM_DAMAGED,     // one that is cut off, or whose list of files makes no sense
};

struct RomEntry {
    std::string name;
    bool isFolder;
    int64_t size;
};

/** An open file of the game. */
class RomFile {
public:
    virtual ~RomFile() {}
    virtual int64_t GetSize() = 0;
    /** The bytes read: fewer only at the file's end; -1: it can't be read. */
    virtual int64_t ReadAt(int64_t offset, void* buffer, size_t size) = 0;
};

/** A copy of the game to look into. Any thread, several at once. Mods are no part of it. */
class RomFiles {
public:
    /** Null: `*problem` says why. An update that isn't there is left out. */
    static std::shared_ptr<RomFiles> Open(const RomSource& source, RomProblem* problem = nullptr);
    virtual ~RomFiles() {}
    virtual bool HasFile(const std::string& path) = 0;
    virtual bool HasFolder(const std::string& path) = 0;
    /** -1: there is no such file. */
    virtual int64_t GetSize(const std::string& path) = 0;
    /** What is in a folder, by name; "" is the root. */
    virtual bool List(const std::string& path, std::vector<RomEntry>* entries) = 0;
    virtual std::unique_ptr<RomFile> OpenFile(const std::string& path) = 0;
    bool Read(const std::string& path, std::vector<uint8_t>* bytes);
};

enum RomVersion {
    ROM_OTHER_GAME,   // nothing that looks like this game
    ROM_UPDATE_ONLY,  // the update's files without the game's
    ROM_INCOMPLETE,   // some of its files are missing or can't be opened
    ROM_UNKNOWN_VERSION,
    ROM_100,
    ROM_101,
};
/** Which version of the game it is. Its files are only looked at, not read. */
RomVersion GetRomVersion(RomFiles& files);

/** Whether a file is one of the console's game packages (.nsp, .xci, .nca and the like), by its name or its first bytes. */
bool IsGamePackage(const std::string& path);

/** Whether a file begins as one that can hold the game's files: a RomFS image or a .nup. */
bool IsRomContainer(const std::string& path);

}  // namespace files
}  // namespace pce
