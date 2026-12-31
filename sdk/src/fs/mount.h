#pragma once
// A mounted file system. nn::fs splits "name:/a/b" and hands the mount the checked path "a/b" ("" is the root).

#include <stdint.h>

#include <map>
#include <memory>
#include <mutex>
#include <set>
#include <string>
#include <vector>

#include "fs_result.h"

namespace pce {
namespace fs {

/** An open file. Reads may run on several threads at once. */
class Node {
public:
    virtual ~Node() {}
    virtual Error Read(int64_t offset, void* buffer, size_t size, size_t* readSize) = 0;
    virtual Error Write(int64_t offset, const void* buffer, size_t size) = 0;
    virtual Error Size(int64_t* size) = 0;
    virtual Error SetSize(int64_t size) = 0;
    virtual Error Flush() = 0;
};

struct Entry {
    std::string name;
    bool isDirectory;
    int64_t size;
};

class Mount {
public:
    virtual ~Mount() {}
    virtual Error Open(const std::string& path, bool write, std::unique_ptr<Node>* node) = 0;
    virtual Error EntryType(const std::string& path, bool* isDirectory) = 0;
    virtual Error List(const std::string& path, std::vector<Entry>* entries) = 0;
    virtual Error CreateFile(const std::string&, int64_t) { return Error_WriteNotPermitted; }
    virtual Error DeleteFile(const std::string&) { return Error_WriteNotPermitted; }
    virtual Error CreateDirectory(const std::string&) { return Error_WriteNotPermitted; }
    virtual Error FreeSpace(int64_t* size) {
        *size = 0;
        return Error_None;
    }
    virtual Error Commit() { return Error_None; }

    // Who has which file open: one writer, or any number of readers. Guarded by lockMutex.
    struct Lock {
        int readers = 0;
        bool writer = false;
    };
    std::mutex lockMutex;
    std::map<std::string, Lock> locks;
    // The open files' nodes, which Unmount closes: an open file would keep the host from replacing its folder, and
    // the game frees the RAM disk's buffer. Guarded by lockMutex.
    std::set<std::unique_ptr<Node>*> nodes;
};

/** The game and, over it, its update, each a folder or a RomFS image; no update: "". Null when the game's can't be read. */
std::shared_ptr<Mount> MakeRomMount(const std::string& game, const std::string& update);
/** The same for a folder that is not the game's: nothing in it is redirected. */
std::shared_ptr<Mount> MakeFolderMount(const std::string& directory);
/** Null when the folder can't be prepared. */
std::shared_ptr<Mount> MakeSaveMount(const std::string& directory);
std::shared_ptr<Mount> MakeRamMount(void* buffer, size_t size);

/** Asks the mod layer's function (files.h) about a ROM path. */
bool RedirectRom(const std::string& romPath, std::string* hostPath);

}  // namespace fs
}  // namespace pce
