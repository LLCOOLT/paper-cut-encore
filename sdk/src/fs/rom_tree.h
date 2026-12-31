#pragma once
// The folders and files that a container lists (a RomFS image, a .nup), and parts of a file on this machine.

#include <stdint.h>

#include <filesystem>
#include <memory>
#include <string>
#include <unordered_map>
#include <vector>

#include "host_file.h"
#include "mount.h"

namespace pce {
namespace fs {

/** Once it is filled it never changes, so any number of threads may look into it. */
class RomTree {
public:
    struct File {
        std::string name;
        int64_t begin;  // in the container
        int64_t size;
        int64_t packedSize;  // in the container, if it is packed there; 0: it isn't
    };
    struct Folder {
        std::string name;
        std::vector<uint32_t> folders, files;
    };

    RomTree();  // with the root, folder 0
    static constexpr uint32_t REFUSED = 0xffffffff;
    /** `path`: the whole one. REFUSED: the name is none, or there are too many. Of two with one name the first is found. */
    uint32_t AddFolder(uint32_t parent, const std::string& path, const std::string& name);
    bool AddFile(uint32_t parent, const std::string& path, File file);

    /** Null: there is none. The exact name first, then without regard to capitals, as with a folder. */
    const File* FindFile(const std::string& path) const;
    const Folder* FindFolder(const std::string& path) const;
    void List(const Folder& folder, std::vector<Entry>* entries) const;

private:
    typedef std::unordered_map<std::string, uint32_t> Names;  // the whole path
    bool AddName(Names* names, Names* lower, const std::string& path, const std::string& name, size_t number);

    std::vector<Folder> m_Folders;
    std::vector<File> m_Files;
    Names m_FolderNames, m_FileNames, m_LowerFolderNames, m_LowerFileNames;
    size_t m_NamesSize = 0;
};

/** Only the letters A to Z. */
std::string Lower(std::string text);

/** A number of a file, its lowest byte first. */
template <class T>
T GetNumber(const uint8_t* at) {
    T value = 0;
    for (size_t i = 0; i < sizeof(T); i++) {
        value |= static_cast<T>(static_cast<T>(at[i]) << (8 * i));
    }
    return value;
}

/** An open file of this machine, for reading. */
struct HostFile {
    explicit HostFile(const std::filesystem::path& path) : file(host::Open(path, false)) {}
    ~HostFile() {
        if (file != host::INVALID_FILE) {
            host::Close(file);
        }
    }
    HostFile(const HostFile&) = delete;
    HostFile& operator=(const HostFile&) = delete;
    bool IsOpen() const { return file != host::INVALID_FILE; }
    int64_t Size() const { return IsOpen() ? host::Size(file) : -1; }
    /** False: not all of it is there. */
    bool Read(int64_t offset, void* buffer, size_t size) const {
        return IsOpen() && host::ReadAt(file, offset, buffer, size) == static_cast<int64_t>(size);
    }
    const host::File file;
};

/**
 * A file that lies unpacked in the container `path`, which was `wholeSize` long when its list was read. Each has the
 * container open for itself: threads that read different files don't wait for each other.
 */
Error OpenPart(const std::filesystem::path& path, int64_t wholeSize, int64_t begin, int64_t size, std::unique_ptr<Node>* node);

}  // namespace fs
}  // namespace pce
