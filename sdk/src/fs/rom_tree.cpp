#include "rom_tree.h"

#include <algorithm>

namespace pce {
namespace fs {
namespace {

const size_t PATH_LENGTH_MAX = 1024;
const size_t NAMES_SIZE_MAX = 64 << 20;  // of all paths together

class PartNode : public Node {
public:
    PartNode(const std::filesystem::path& path, int64_t begin, int64_t size) : m_Host(path), m_Begin(begin), m_Size(size) {}
    int64_t GetWholeSize() const { return m_Host.Size(); }
    Error Read(int64_t offset, void* buffer, size_t size, size_t* readSize) override {
        *readSize = 0;
        if (offset < 0 || offset >= m_Size) {
            return Error_None;
        }
        size = static_cast<size_t>(std::min<uint64_t>(size, static_cast<uint64_t>(m_Size - offset)));
        // (the whole file is there: fewer bytes mean that the container has been cut since)
        if (!m_Host.Read(m_Begin + offset, buffer, size)) {
            return Error_Unexpected;
        }
        *readSize = size;
        return Error_None;
    }
    Error Write(int64_t, const void*, size_t) override { return Error_WriteNotPermitted; }
    Error Size(int64_t* size) override {
        *size = m_Size;
        return Error_None;
    }
    Error SetSize(int64_t) override { return Error_WriteNotPermitted; }
    Error Flush() override { return Error_None; }

private:
    HostFile m_Host;
    int64_t m_Begin, m_Size;
};

}  // namespace

std::string Lower(std::string text) {
    for (char& c : text) {
        if (c >= 'A' && c <= 'Z') {
            c += 'a' - 'A';
        }
    }
    return text;
}

RomTree::RomTree() {
    m_Folders.push_back({});
    m_FolderNames.emplace("", 0);
    m_LowerFolderNames.emplace("", 0);
}

bool RomTree::AddName(Names* names, Names* lower, const std::string& path, const std::string& name, size_t number) {
    m_NamesSize += path.size();
    if (name.empty() || name == "." || name == ".." || name.find_first_of(std::string("/\\\0", 3)) != std::string::npos ||
        path.size() > PATH_LENGTH_MAX || m_NamesSize > NAMES_SIZE_MAX) {
        return false;
    }
    names->emplace(path, static_cast<uint32_t>(number));
    lower->emplace(Lower(path), static_cast<uint32_t>(number));
    return true;
}

uint32_t RomTree::AddFolder(uint32_t parent, const std::string& path, const std::string& name) {
    const uint32_t number = static_cast<uint32_t>(m_Folders.size());
    if (!AddName(&m_FolderNames, &m_LowerFolderNames, path, name, number)) {
        return REFUSED;
    }
    m_Folders[parent].folders.push_back(number);
    m_Folders.push_back({name, {}, {}});
    return number;
}

bool RomTree::AddFile(uint32_t parent, const std::string& path, File file) {
    const uint32_t number = static_cast<uint32_t>(m_Files.size());
    if (!AddName(&m_FileNames, &m_LowerFileNames, path, file.name, number)) {
        return false;
    }
    m_Folders[parent].files.push_back(number);
    m_Files.push_back(std::move(file));
    return true;
}

const RomTree::File* RomTree::FindFile(const std::string& path) const {
    auto found = m_FileNames.find(path);
    if (found == m_FileNames.end() && (found = m_LowerFileNames.find(Lower(path))) == m_LowerFileNames.end()) {
        return nullptr;
    }
    return &m_Files[found->second];
}

const RomTree::Folder* RomTree::FindFolder(const std::string& path) const {
    auto found = m_FolderNames.find(path);
    if (found == m_FolderNames.end() && (found = m_LowerFolderNames.find(Lower(path))) == m_LowerFolderNames.end()) {
        return nullptr;
    }
    return &m_Folders[found->second];
}

void RomTree::List(const Folder& folder, std::vector<Entry>* entries) const {
    for (const uint32_t number : folder.folders) {
        entries->push_back({m_Folders[number].name, true, 0});
    }
    for (const uint32_t number : folder.files) {
        entries->push_back({m_Files[number].name, false, m_Files[number].size});
    }
    std::sort(entries->begin(), entries->end(), [](const Entry& a, const Entry& b) { return a.name < b.name; });
}

Error OpenPart(const std::filesystem::path& path, int64_t wholeSize, int64_t begin, int64_t size, std::unique_ptr<Node>* node) {
    std::unique_ptr<PartNode> opened(new PartNode(path, begin, size));
    // (another file may have been put in its place)
    if (opened->GetWholeSize() != wholeSize) {
        return Error_Unexpected;
    }
    *node = std::move(opened);
    return Error_None;
}

}  // namespace fs
}  // namespace pce
