#include "nup_file.h"

#include <string.h>

#include <algorithm>
#include <utility>

#include "sha256.h"

namespace pce {
namespace fs {
namespace {

const uint32_t NONE = 0xffffffff;
const size_t HEADER_SIZE = 0x80, CONTENTS_HEADER_SIZE = 0x30, PACKAGE_SIZE = 0x40, FOLDER_SIZE = 0x18, FILE_SIZE = 0x50;
// The game's list has about 1 MB for 10,000 files.
const uint64_t CONTENTS_SIZE_MAX = 64 << 20;
// A block of a Zstandard frame takes 3 bytes and one more, and holds 128 KB at the most.
const uint64_t PACKED_RATIO_MAX = 0x20000 / 4 + 1;
const uint64_t PACKED_FILE_SIZE_MAX = 2ull << 30;

enum Kind { KIND_BASE, KIND_UPDATE, KIND_COUNT = 5 };
enum Codec { CODEC_RAW, CODEC_ZSTD, CODEC_COUNT };

class PackedNode : public Node {
public:
    explicit PackedNode(std::shared_ptr<PackedFile> file) : m_File(std::move(file)) {}
    Error Read(int64_t offset, void* buffer, size_t size, size_t* readSize) override { return m_File->Read(offset, buffer, size, readSize); }
    Error Write(int64_t, const void*, size_t) override { return Error_WriteNotPermitted; }
    Error Size(int64_t* size) override {
        *size = m_File->GetSize();
        return Error_None;
    }
    Error SetSize(int64_t) override { return Error_WriteNotPermitted; }
    Error Flush() override { return Error_None; }

private:
    std::shared_ptr<PackedFile> m_File;
};

uint32_t Get32(const uint8_t* at) { return GetNumber<uint32_t>(at); }
uint64_t Get64(const uint8_t* at) { return GetNumber<uint64_t>(at); }

bool IsInside(uint64_t begin, uint64_t size, uint64_t whole) { return begin <= whole && size <= whole - begin; }

}  // namespace

bool NupFile::HasHeader(const uint8_t* bytes, size_t size) { return size >= HEADER_SIZE && memcmp(bytes, "NUP\1", 4) == 0; }

std::shared_ptr<NupFile> NupFile::Open(const std::filesystem::path& path, ContainerState* state) {
    std::shared_ptr<NupFile> nup = std::make_shared<NupFile>();
    const HostFile opened(path);
    nup->m_Path = path;
    nup->m_Size = opened.Size();
    *state = CONTAINER_UNREADABLE;
    uint8_t header[HEADER_SIZE] = {};
    const int64_t got = nup->m_Size < 0 ? -1 : host::ReadAt(opened.file, 0, header, sizeof(header));
    if (got < 0) {
        return nullptr;
    }
    *state = CONTAINER_OF_OTHER_KIND;
    if (!HasHeader(header, static_cast<size_t>(got))) {
        return nullptr;
    }
    // 2. Superblock
    *state = CONTAINER_DAMAGED;
    const uint64_t size = static_cast<uint64_t>(nup->m_Size), headerSize = GetNumber<uint16_t>(header + 4);
    const uint64_t begin = Get64(header + 0x08), length = Get64(header + 0x10), blobs = Get64(header + 0x38);
    const uint32_t packageCount = Get32(header + 0x48), flags = Get32(header + 0x4c);
    if (headerSize < HEADER_SIZE || GetNumber<uint16_t>(header + 6) == 0 || begin != headerSize || !IsInside(begin, length, size) ||
        length < CONTENTS_HEADER_SIZE || length > CONTENTS_SIZE_MAX || blobs % 16 != 0 || blobs < begin + length || blobs > size ||
        Get64(header + 0x40) != size || packageCount == 0 || flags != 0) {
        return nullptr;
    }
    std::vector<uint8_t> contents(static_cast<size_t>(length));
    if (!opened.Read(static_cast<int64_t>(begin), contents.data(), contents.size())) {
        *state = CONTAINER_UNREADABLE;
        return nullptr;
    }
    uint8_t hash[32];
    GetSha256(contents.data(), contents.size(), hash);
    if (memcmp(hash, header + 0x18, sizeof(hash)) != 0 || !nup->ReadContents(contents, packageCount, blobs)) {
        return nullptr;
    }
    *state = CONTAINER_FINE;
    return nup;
}

bool NupFile::ReadContents(const std::vector<uint8_t>& contents, uint32_t packageCount, uint64_t blobs) {
    // 3. Table of contents: packages, folders, files, the folders' children, names
    const uint8_t* const start = contents.data();
    const uint64_t size = contents.size(), folderCount = Get64(start + 0x08), fileCount = Get64(start + 0x10);
    const uint64_t names = Get64(start + 0x18), namesSize = Get64(start + 0x20);
    if (memcmp(start, "TOC\1", 4) != 0 || Get32(start + 4) != packageCount || packageCount > size / PACKAGE_SIZE || folderCount > size / FOLDER_SIZE ||
        fileCount > size / FILE_SIZE || !IsInside(names, namesSize, size)) {
        return false;
    }
    const uint64_t folders = CONTENTS_HEADER_SIZE + static_cast<uint64_t>(packageCount) * PACKAGE_SIZE;
    const uint64_t files = folders + folderCount * FOLDER_SIZE, children = files + fileCount * FILE_SIZE;
    if (children > size) {
        return false;
    }
    uint64_t childCount = 0;
    const auto isName = [&](const uint8_t* at) { return IsInside(Get32(at), Get32(at + 4), namesSize); };
    for (uint64_t i = 0; i < folderCount; i++) {
        const uint8_t* const folder = start + folders + i * FOLDER_SIZE;
        childCount += Get32(folder + 0xc);
        if (!isName(folder)) {
            return false;
        }
    }
    if (childCount > (size - children) / 4 || (namesSize != 0 && names < children + childCount * 4)) {
        return false;
    }
    for (uint64_t i = 0; i < folderCount; i++) {
        const uint8_t* const folder = start + folders + i * FOLDER_SIZE;
        if (!IsInside(Get32(folder + 8), Get32(folder + 0xc), childCount)) {
            return false;
        }
    }
    std::vector<std::pair<uint64_t, uint64_t>> parts;  // of the file, that hold a file's bytes
    for (uint64_t i = 0; i < fileCount; i++) {
        const uint8_t* const file = start + files + i * FILE_SIZE;
        const uint64_t fileSize = Get64(file + 0x08), part = Get64(file + 0x10), partSize = Get64(file + 0x18);
        const uint8_t codec = file[0x40];
        if (!isName(file) || codec >= CODEC_COUNT || file[0x41] != 0) {
            return false;
        }
        if (partSize != 0 && (part < blobs || !IsInside(part, partSize, static_cast<uint64_t>(m_Size)))) {
            return false;
        }
        if (codec == CODEC_RAW ? partSize != fileSize : partSize == 0 || fileSize > PACKED_FILE_SIZE_MAX || fileSize / PACKED_RATIO_MAX > partSize) {
            return false;
        }
        if (partSize != 0) {
            parts.push_back({part, partSize});
        }
    }
    // Files with the same content may share a part, but no two parts overlap.
    std::sort(parts.begin(), parts.end());
    for (size_t i = 1; i < parts.size(); i++) {
        if (parts[i] != parts[i - 1] && parts[i].first - parts[i - 1].first < parts[i - 1].second) {
            return false;
        }
    }

    // 3.1 Packages
    const uint8_t* base = nullptr;
    const uint8_t* update = nullptr;
    for (uint32_t i = 0; i < packageCount; i++) {
        const uint8_t* const package = start + CONTENTS_HEADER_SIZE + i * PACKAGE_SIZE;
        const uint32_t root = Get32(package + 0x08), programs = Get32(package + 0x0c), data = Get32(package + 0x10);
        const uint8_t kind = package[0x18];
        if (kind >= KIND_COUNT || (package[0x19] & ~1) != 0 || root >= folderCount || (programs != NONE && programs >= folderCount) ||
            (data != NONE && data >= folderCount) || (kind == KIND_BASE && base != nullptr)) {
            return false;
        }
        if (kind == KIND_BASE) {
            base = package;
        } else if (kind == KIND_UPDATE && data != NONE && (update == nullptr || Get32(package + 0x14) > Get32(update + 0x14))) {
            update = package;
        }
    }

    // The trees, the update's before the game's. (Without either it is a container of something else.)
    struct Open {
        uint32_t folder, number;
        std::string path;  // "" or "a/b/"
    };
    const auto getName = [&](const uint8_t* at) { return std::string(reinterpret_cast<const char*>(start) + names + Get32(at), Get32(at + 4)); };
    for (const uint8_t* const package : {update, base}) {
        if (package == nullptr || Get32(package + 0x10) == NONE) {
            continue;
        }
        m_Trees.emplace_back();
        RomTree& tree = m_Trees.back();
        // Each folder and file is come by once: there are no circles.
        std::vector<bool> isSeen(static_cast<size_t>(folderCount + fileCount));
        std::vector<Open> open = {{Get32(package + 0x10), 0, ""}};
        isSeen[open[0].folder] = true;
        while (!open.empty()) {
            const Open at = std::move(open.back());
            open.pop_back();
            const uint8_t* const folder = start + folders + at.folder * FOLDER_SIZE;
            for (uint32_t i = 0; i < Get32(folder + 0xc); i++) {
                const uint32_t child = Get32(start + children + (static_cast<uint64_t>(Get32(folder + 8)) + i) * 4);
                if (child >= folderCount + fileCount || isSeen[child]) {
                    return false;
                }
                isSeen[child] = true;
                if (child < folderCount) {
                    const std::string name = getName(start + folders + child * FOLDER_SIZE);
                    const uint32_t number = tree.AddFolder(at.number, at.path + name, name);
                    if (number == RomTree::REFUSED) {
                        return false;
                    }
                    open.push_back({child, number, at.path + name + '/'});
                    continue;
                }
                const uint8_t* const file = start + files + (child - folderCount) * FILE_SIZE;
                const std::string name = getName(file);
                if (!tree.AddFile(at.number, at.path + name,
                                  {name, static_cast<int64_t>(Get64(file + 0x10)), static_cast<int64_t>(Get64(file + 0x08)),
                                   file[0x40] == CODEC_ZSTD ? static_cast<int64_t>(Get64(file + 0x18)) : 0})) {
                    return false;
                }
            }
        }
    }
    return true;
}

Error NupFile::OpenFile(const RomTree::File& file, std::unique_ptr<Node>* node) const {
    if (file.packedSize == 0) {
        return OpenPart(m_Path, m_Size, file.begin, file.size, node);
    }
    std::lock_guard<std::mutex> lock(m_Mutex);
    std::shared_ptr<PackedFile> packed = m_Packed[file.begin].lock();
    // (the same bytes with another size: only a damaged list says so)
    if (packed == nullptr || packed->GetSize() != file.size) {
        packed = std::make_shared<PackedFile>(m_Path, m_Size, file.begin, file.packedSize, file.size);
        m_Packed[file.begin] = packed;
    }
    node->reset(new PackedNode(std::move(packed)));
    return Error_None;
}

}  // namespace fs
}  // namespace pce
