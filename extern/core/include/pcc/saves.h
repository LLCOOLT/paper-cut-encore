#pragma once
// A game's save files. A save is a block of bytes with a name; what is in it, only the game knows: it gives a function
// that says whether the bytes are a whole save. Core sees to it that a save is never lost: a file is written whole or
// not at all, and what a write replaces is kept as a dated backup.
//
// Paths are UTF-8. The errors are for the player, in English.

#include <stdint.h>

#include <functional>
#include <map>
#include <mutex>
#include <string>
#include <vector>

namespace pcc {
namespace saves {

using Bytes = std::vector<uint8_t>;

/** Whether the bytes are a whole save of that name: empty when they are, else why not. */
using Check = std::function<std::string(const std::string& name, const Bytes& bytes)>;

enum ReadResult {
    READ_GOOD,
    READ_MISSING,     // there is no such save
    READ_UNREADABLE,  // there is one, but it can't be read now (another program has it, the card was taken out): this
                      // is not "no save", and a new game must not be put over it
    READ_DAMAGED,     // read, but the game's check refuses it; the bytes are given all the same
};

struct Backup {
    std::string file;  // its name in the backups folder
    std::string date;  // the time of the save in it, "2026-12-24 18:05:09"
    int number = 1;    // of several with the same date
};

/** One folder of saves and the folder of their backups: "NAME.EXT" is kept there as "NAME 2026-12-24 18.05.09.EXT",
 *  by the time the save itself was written. The functions may be called on any thread. */
class Store {
public:
    struct Options {
        std::string folder;
        std::string backups;  // for this store alone, or its saves' names differ from the other's
        /** The newest backups kept of each save. 0: Save makes none; Replace and Restore still do, and none is ever
         *  taken away. */
        int keep = 10;
        /** Save makes a backup only when the last one is at least so many seconds old: one save of the player's can be
         *  several writes, and the state before the first of them is the one to keep. */
        int backupSeconds = 20;
        uint64_t maxBytes = 64 << 20;  // a larger file is no save
        Check check;                   // none: every file that isn't empty is good
    };

    explicit Store(Options options);

    /** A name is a plain file name: no folder in it, and none that a system can't write. */
    ReadResult Read(const std::string& name, Bytes* bytes, std::string* error = nullptr);

    /** The game saves. A backup that can't be made (a full disk) is logged and doesn't keep the player from saving.
     *  False: the save there is as it was. */
    bool Save(const std::string& name, const Bytes& bytes, std::string* error = nullptr);
    /** Puts a save from elsewhere (an import, another device) in the place of the one here. It must pass the check,
     *  and the one here is backed up first; when it can't be, nothing is replaced. */
    bool Replace(const std::string& name, const Bytes& bytes, std::string* error = nullptr);

    /** Backs the save up as it is now. True also when there is none, or this state is kept already. */
    bool BackUp(const std::string& name, std::string* error = nullptr);
    /** The save's backups, the newest first. */
    std::vector<Backup> ListBackups(const std::string& name);
    /** Puts a backup in the place of the save, which is backed up first: a restore can be undone. A backup that is
     *  damaged is refused. */
    bool Restore(const std::string& name, const std::string& backup, std::string* error = nullptr);

    /** Writes a copy of the save to a path the player chose. */
    bool Export(const std::string& name, const std::string& path, std::string* error = nullptr);

private:
    bool BackUpNow(const std::string& name, const std::string& spare, std::string* error);
    bool Write(const std::string& name, const Bytes& bytes, std::string* error);
    std::string CheckBytes(const std::string& name, const Bytes& bytes) const;
    std::vector<Backup> FindBackups(const std::string& name) const;

    Options options_;
    std::mutex mutex_;
    std::map<std::string, int64_t> backedUp_;  // when Save last made a backup of each, in ms
};

struct Found {
    std::string name;  // of the save it would become here
    Bytes bytes;
};
/** The saves in a file of another tool, a memory card or a save with a header of its own, say. The game knows those. */
using Reader = std::function<std::vector<Found>(const Bytes& file)>;

/** Reads the saves in a file that the player picked or dropped, and adds them to `found`; one of a name that is there
 *  already takes its place (two files, a card with two). Store::Replace then takes them in. False: none. */
bool FindSaves(const std::string& path, uint64_t maxBytes, const Reader& reader, std::vector<Found>* found,
               std::string* error = nullptr);

}  // namespace saves
}  // namespace pcc
