// The RAM disk. The files' data lives in the buffer the game gives, in pages, so that the free space is exact: the
// game reads it to decide what to drop.

#include <string.h>

#include <algorithm>
#include <shared_mutex>

#include "mount.h"

namespace pce {
namespace fs {
namespace {

const size_t PAGE = 0x1000;

struct RamFile {
    std::vector<uint32_t> pages;
    int64_t size = 0;
};

struct Disk {
    std::shared_mutex mutex;
    uint8_t* buffer = nullptr;
    std::vector<uint32_t> freePages;

    uint8_t* Page(uint32_t page) { return buffer + page * PAGE; }

    // With the mutex held.
    Error Resize(RamFile& file, int64_t size) {
        if (size < 0) {
            return Error_OutOfRange;
        }
        const size_t wanted = static_cast<size_t>(size / PAGE + (size % PAGE != 0));
        if (wanted > file.pages.size() && wanted - file.pages.size() > freePages.size()) {
            return Error_NotEnoughSpace;
        }
        // Bytes the file gains read as zero.
        if (size > file.size && file.size % PAGE != 0) {
            const size_t used = file.size % PAGE;
            memset(Page(file.pages.back()) + used, 0, PAGE - used);
        }
        while (file.pages.size() < wanted) {
            const uint32_t page = freePages.back();
            freePages.pop_back();
            memset(Page(page), 0, PAGE);
            file.pages.push_back(page);
        }
        while (file.pages.size() > wanted) {
            freePages.push_back(file.pages.back());
            file.pages.pop_back();
        }
        file.size = size;
        return Error_None;
    }
};

class RamNode : public Node {
public:
    RamNode(std::shared_ptr<Disk> disk, std::shared_ptr<RamFile> file)
        : m_Disk(std::move(disk)), m_File(std::move(file)) {}

    Error Read(int64_t offset, void* buffer, size_t size, size_t* readSize) override {
        std::shared_lock<std::shared_mutex> lock(m_Disk->mutex);
        *readSize = 0;
        const size_t available = offset < m_File->size ? static_cast<size_t>(m_File->size - offset) : 0;
        const size_t count = std::min(size, available);
        for (size_t done = 0; done < count;) {
            const size_t at = static_cast<size_t>(offset) + done;
            const size_t step = std::min(PAGE - at % PAGE, count - done);
            memcpy(static_cast<uint8_t*>(buffer) + done, m_Disk->Page(m_File->pages[at / PAGE]) + at % PAGE, step);
            done += step;
        }
        *readSize = count;
        return Error_None;
    }

    Error Write(int64_t offset, const void* buffer, size_t size) override {
        std::unique_lock<std::shared_mutex> lock(m_Disk->mutex);
        const int64_t end = offset + static_cast<int64_t>(size);
        if (end > m_File->size) {
            const Error result = m_Disk->Resize(*m_File, end);
            if (result != Error_None) {
                return result;
            }
        }
        for (size_t done = 0; done < size;) {
            const size_t at = static_cast<size_t>(offset) + done;
            const size_t step = std::min(PAGE - at % PAGE, size - done);
            memcpy(m_Disk->Page(m_File->pages[at / PAGE]) + at % PAGE, static_cast<const uint8_t*>(buffer) + done,
                   step);
            done += step;
        }
        return Error_None;
    }

    Error Size(int64_t* size) override {
        std::shared_lock<std::shared_mutex> lock(m_Disk->mutex);
        *size = m_File->size;
        return Error_None;
    }
    Error SetSize(int64_t size) override {
        std::unique_lock<std::shared_mutex> lock(m_Disk->mutex);
        return m_Disk->Resize(*m_File, size);
    }
    Error Flush() override { return Error_None; }

private:
    std::shared_ptr<Disk> m_Disk;
    std::shared_ptr<RamFile> m_File;
};

// Files and folders are kept under their whole paths.
class RamMount : public Mount {
public:
    RamMount(void* buffer, size_t size) : m_Disk(std::make_shared<Disk>()) {
        m_Disk->buffer = static_cast<uint8_t*>(buffer);
        for (size_t page = size / PAGE; page > 0; page--) {
            m_Disk->freePages.push_back(static_cast<uint32_t>(page - 1));
        }
        m_Folders.push_back("");
    }

    Error Open(const std::string& path, bool, std::unique_ptr<Node>* node) override {
        std::shared_lock<std::shared_mutex> lock(m_Disk->mutex);
        const auto found = m_Files.find(path);
        if (found == m_Files.end()) {
            return Error_PathNotFound;
        }
        node->reset(new RamNode(m_Disk, found->second));
        return Error_None;
    }

    Error EntryType(const std::string& path, bool* isDirectory) override {
        std::shared_lock<std::shared_mutex> lock(m_Disk->mutex);
        *isDirectory = IsFolder(path);
        return *isDirectory || m_Files.count(path) ? Error_None : Error_PathNotFound;
    }

    Error List(const std::string& path, std::vector<Entry>* entries) override {
        std::shared_lock<std::shared_mutex> lock(m_Disk->mutex);
        if (!IsFolder(path)) {
            return Error_PathNotFound;
        }
        for (const std::string& folder : m_Folders) {
            if (!folder.empty() && Parent(folder) == path) {
                entries->push_back({Name(folder), true, 0});
            }
        }
        for (const auto& file : m_Files) {
            if (Parent(file.first) == path) {
                entries->push_back({Name(file.first), false, file.second->size});
            }
        }
        return Error_None;
    }

    Error CreateFile(const std::string& path, int64_t size) override {
        std::unique_lock<std::shared_mutex> lock(m_Disk->mutex);
        const Error check = CheckNew(path);
        if (check != Error_None) {
            return check;
        }
        std::shared_ptr<RamFile> file = std::make_shared<RamFile>();
        const Error result = m_Disk->Resize(*file, size);
        if (result == Error_None) {
            m_Files[path] = std::move(file);
        }
        return result;
    }

    Error DeleteFile(const std::string& path) override {
        std::unique_lock<std::shared_mutex> lock(m_Disk->mutex);
        const auto found = m_Files.find(path);
        if (found == m_Files.end()) {
            return Error_PathNotFound;
        }
        m_Disk->Resize(*found->second, 0);
        m_Files.erase(found);
        return Error_None;
    }

    Error CreateDirectory(const std::string& path) override {
        std::unique_lock<std::shared_mutex> lock(m_Disk->mutex);
        const Error check = CheckNew(path);
        if (check == Error_None) {
            m_Folders.push_back(path);
        }
        return check;
    }

    Error FreeSpace(int64_t* size) override {
        std::shared_lock<std::shared_mutex> lock(m_Disk->mutex);
        *size = static_cast<int64_t>(m_Disk->freePages.size() * PAGE);
        return Error_None;
    }

private:
    static std::string Parent(const std::string& path) {
        const size_t slash = path.rfind('/');
        return slash == std::string::npos ? std::string() : path.substr(0, slash);
    }
    static std::string Name(const std::string& path) { return path.substr(path.rfind('/') + 1); }
    bool IsFolder(const std::string& path) const {
        return std::find(m_Folders.begin(), m_Folders.end(), path) != m_Folders.end();
    }
    Error CheckNew(const std::string& path) const {
        if (IsFolder(path) || m_Files.count(path)) {
            return Error_PathAlreadyExists;
        }
        return IsFolder(Parent(path)) ? Error_None : Error_PathNotFound;
    }

    std::shared_ptr<Disk> m_Disk;
    std::map<std::string, std::shared_ptr<RamFile>> m_Files;
    std::vector<std::string> m_Folders;
};

}  // namespace

std::shared_ptr<Mount> MakeRamMount(void* buffer, size_t size) { return std::make_shared<RamMount>(buffer, size); }

}  // namespace fs
}  // namespace pce
