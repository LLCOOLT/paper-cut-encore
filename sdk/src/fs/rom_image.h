#pragma once
// A RomFS image: one file with all of the game's, as the console has them, neither packed nor encrypted.
//
// It begins with ten numbers of 64 bits: the header's own size (0x50), then place and size of four tables (the folders' hash
// table, the folders, the files' hash table, the files), then where the files' data begins. Folders and files are entries
// that name the next one in the same folder by its place in the table; the first folder is the root. The hash tables only
// make the console's search quicker and are not needed here.

#include <stdint.h>

#include <filesystem>
#include <memory>
#include <vector>

#include "rom_tree.h"

namespace pce {
namespace fs {

/** What became of reading a container's list. */
enum ContainerState { CONTAINER_FINE, CONTAINER_UNREADABLE, CONTAINER_OF_OTHER_KIND, CONTAINER_DAMAGED };

/** One file on this machine that holds the game's. Any thread may use it. */
class RomContainer {
public:
    virtual ~RomContainer() {}
    /** What it holds: the first that has a file counts. */
    const std::vector<RomTree>& GetTrees() const { return m_Trees; }
    virtual Error OpenFile(const RomTree::File& file, std::unique_ptr<Node>* node) const = 0;
    const std::filesystem::path& GetPath() const { return m_Path; }

protected:
    std::filesystem::path m_Path;
    int64_t m_Size = 0;
    std::vector<RomTree> m_Trees;
};

class RomImage : public RomContainer {
public:
    /** Reads the tables, and checks that all they name lies inside the image. Null: `*state` says why. */
    static std::shared_ptr<RomImage> Open(const std::filesystem::path& path, ContainerState* state);
    static bool HasHeader(const uint8_t* bytes, size_t size);
    static const size_t HEADER_SIZE = 0x50;

    Error OpenFile(const RomTree::File& file, std::unique_ptr<Node>* node) const override {
        return OpenPart(m_Path, m_Size, file.begin, file.size, node);
    }

private:
    bool ReadTables(const std::vector<uint8_t>& folders, const std::vector<uint8_t>& files, uint64_t data);
};

}  // namespace fs
}  // namespace pce
