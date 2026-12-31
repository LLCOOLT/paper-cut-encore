#pragma once
// A .nup file: an open container for a game's files, neither encrypted nor signed. Written from the format's published
// description, "NUP - NX Package Format" 1.0-draft (MIT); the numbers of its parts below are that text's.
//
// It holds packages, each with a list of folders and files: the game (the base), updates, add-ons. Only the folders with
// the game's data (RomFS) of the base and of its newest update are used. The programs in it are never read.

#include <map>
#include <mutex>

#include "packed_file.h"
#include "rom_image.h"

namespace pce {
namespace fs {

class NupFile : public RomContainer {
public:
    /** Reads the list of files and checks all of it. Null: `*state` says why. */
    static std::shared_ptr<NupFile> Open(const std::filesystem::path& path, ContainerState* state);
    static bool HasHeader(const uint8_t* bytes, size_t size);

    Error OpenFile(const RomTree::File& file, std::unique_ptr<Node>* node) const override;

private:
    bool ReadContents(const std::vector<uint8_t>& contents, uint32_t packageCount, uint64_t blobs);

    mutable std::mutex m_Mutex;
    mutable std::map<int64_t, std::weak_ptr<PackedFile>> m_Packed;  // those that are open, by their places
};

}  // namespace fs
}  // namespace pce
