#include "rom_image.h"

namespace pce {
namespace fs {
namespace {

const uint32_t NONE = 0xffffffff;
// The game's tables have less than 1 MB for 10,000 files.
const uint64_t TABLE_SIZE_MAX = 16 << 20;
const size_t FOLDER_ENTRY_SIZE = 0x18, FILE_ENTRY_SIZE = 0x20;

/** The name of an entry, whose length stands before it. False: it isn't inside the table. */
bool GetName(const std::vector<uint8_t>& table, uint32_t entry, size_t entrySize, std::string* name) {
    if (entry % 4 != 0 || entry > table.size() || table.size() - entry < entrySize) {
        return false;
    }
    const uint32_t length = GetNumber<uint32_t>(&table[entry + entrySize - 4]);
    if (length > table.size() - entry - entrySize) {
        return false;
    }
    name->assign(reinterpret_cast<const char*>(table.data()) + entry + entrySize, length);
    return true;
}

/** Notes that an entry was come by. False: it was before, so the entries go round in a circle. */
bool Mark(std::vector<bool>* seen, uint32_t entry) {
    if ((*seen)[entry / 4]) {
        return false;
    }
    (*seen)[entry / 4] = true;
    return true;
}

}  // namespace

bool RomImage::HasHeader(const uint8_t* bytes, size_t size) {
    if (size < HEADER_SIZE || GetNumber<uint64_t>(bytes) != HEADER_SIZE) {
        return false;
    }
    // (other kinds of files may begin with that number, too: here follow places behind the header)
    for (size_t at = 8; at < HEADER_SIZE; at += 16) {
        if (GetNumber<uint64_t>(bytes + at) < HEADER_SIZE) {
            return false;
        }
    }
    return true;
}

std::shared_ptr<RomImage> RomImage::Open(const std::filesystem::path& path, ContainerState* state) {
    std::shared_ptr<RomImage> image = std::make_shared<RomImage>();
    const HostFile opened(path);
    image->m_Path = path;
    image->m_Size = opened.Size();
    *state = CONTAINER_UNREADABLE;
    if (image->m_Size < 0) {
        return nullptr;
    }
    uint8_t header[HEADER_SIZE] = {};
    const int64_t got = host::ReadAt(opened.file, 0, header, sizeof(header));
    if (got < 0) {
        return nullptr;
    }
    *state = CONTAINER_OF_OTHER_KIND;
    if (!HasHeader(header, static_cast<size_t>(got))) {
        return nullptr;
    }
    *state = CONTAINER_DAMAGED;
    const uint64_t size = static_cast<uint64_t>(image->m_Size), data = GetNumber<uint64_t>(header + 0x48);
    std::vector<uint8_t> tables[2];
    const size_t places[2] = {0x18, 0x38};
    for (int i = 0; i < 2; i++) {
        const uint64_t begin = GetNumber<uint64_t>(header + places[i]), length = GetNumber<uint64_t>(header + places[i] + 8);
        if (begin > size || length > size - begin || length > TABLE_SIZE_MAX) {
            return nullptr;
        }
        tables[i].resize(static_cast<size_t>(length));
        if (!opened.Read(static_cast<int64_t>(begin), tables[i].data(), tables[i].size())) {
            *state = CONTAINER_UNREADABLE;
            return nullptr;
        }
    }
    if (data > size || !image->ReadTables(tables[0], tables[1], data)) {
        return nullptr;
    }
    *state = CONTAINER_FINE;
    return image;
}

bool RomImage::ReadTables(const std::vector<uint8_t>& folders, const std::vector<uint8_t>& files, uint64_t data) {
    std::vector<bool> foldersSeen(folders.size() / 4 + 1), filesSeen(files.size() / 4 + 1);
    const uint64_t dataSize = static_cast<uint64_t>(m_Size) - data;
    struct Open {
        uint32_t entry, folder;
        std::string path;  // "" or "a/b/"
    };
    std::vector<Open> open;
    std::string name;
    if (!GetName(folders, 0, FOLDER_ENTRY_SIZE, &name) || !name.empty()) {
        return false;
    }
    foldersSeen[0] = true;
    m_Trees.resize(1);
    RomTree& tree = m_Trees[0];
    open.push_back({0, 0, ""});
    while (!open.empty()) {
        const Open at = std::move(open.back());
        open.pop_back();
        for (uint32_t entry = GetNumber<uint32_t>(&folders[at.entry + 8]); entry != NONE;) {
            if (!GetName(folders, entry, FOLDER_ENTRY_SIZE, &name) || !Mark(&foldersSeen, entry)) {
                return false;
            }
            const uint32_t number = tree.AddFolder(at.folder, at.path + name, name);
            if (number == RomTree::REFUSED) {
                return false;
            }
            open.push_back({entry, number, at.path + name + '/'});
            entry = GetNumber<uint32_t>(&folders[entry + 4]);
        }
        for (uint32_t entry = GetNumber<uint32_t>(&folders[at.entry + 0xc]); entry != NONE;) {
            if (!GetName(files, entry, FILE_ENTRY_SIZE, &name) || !Mark(&filesSeen, entry)) {
                return false;
            }
            const uint64_t begin = GetNumber<uint64_t>(&files[entry + 8]), size = GetNumber<uint64_t>(&files[entry + 0x10]);
            if (size != 0 && (begin > dataSize || size > dataSize - begin)) {
                return false;
            }
            if (!tree.AddFile(at.folder, at.path + name, {name, size == 0 ? 0 : static_cast<int64_t>(data + begin), static_cast<int64_t>(size), 0})) {
                return false;
            }
            entry = GetNumber<uint32_t>(&files[entry + 4]);
        }
    }
    return true;
}

}  // namespace fs
}  // namespace pce
