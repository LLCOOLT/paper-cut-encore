// The ROM mount (read-only, what it reads: rom_layers.h) and the save data mount (a staging copy that Commit swaps in).

#include <atomic>
#include <algorithm>
#include <chrono>
#include <system_error>
#include <thread>

#include "pce/test_faults.h"
#include "host_file.h"
#include "host_node.h"
#include "mount.h"
#include "rom_layers.h"

namespace pce {
namespace fs {
namespace {

namespace stdfs = std::filesystem;

class HostNode : public Node {
public:
    explicit HostNode(host::File file) : m_File(file) {}
    ~HostNode() override { host::Close(m_File); }
    Error Read(int64_t offset, void* buffer, size_t size, size_t* readSize) override {
        const int64_t got = host::ReadAt(m_File, offset, buffer, size);
        *readSize = got < 0 ? 0 : static_cast<size_t>(got);
        return got < 0 ? Error_Unexpected : Error_None;
    }
    Error Write(int64_t offset, const void* buffer, size_t size) override {
        return host::WriteAt(m_File, offset, buffer, size) ? Error_None : Error_NotEnoughSpace;
    }
    Error Size(int64_t* size) override {
        *size = host::Size(m_File);
        return *size < 0 ? Error_Unexpected : Error_None;
    }
    Error SetSize(int64_t size) override { return host::SetSize(m_File, size) ? Error_None : Error_NotEnoughSpace; }
    Error Flush() override { return host::Sync(m_File) ? Error_None : Error_Unexpected; }

private:
    host::File m_File;
};

}  // namespace

Error OpenNode(const stdfs::path& path, bool write, std::unique_ptr<Node>* node) {
    std::error_code error;
    if (!stdfs::is_regular_file(path, error)) {
        return Error_PathNotFound;
    }
    const host::File file = host::Open(path, write);
    if (file == host::INVALID_FILE) {
        return Error_Unexpected;
    }
    node->reset(new HostNode(file));
    return Error_None;
}

Error ListHost(const stdfs::path& path, std::vector<Entry>* entries) {
    std::error_code error;
    stdfs::directory_iterator it(path, error);
    if (error) {
        return Error_PathNotFound;
    }
    for (; !error && it != stdfs::directory_iterator(); it.increment(error)) {
        std::error_code ignored;
        const bool isDirectory = it->is_directory(ignored);
        const int64_t size = isDirectory ? 0 : static_cast<int64_t>(it->file_size(ignored));
        entries->push_back({it->path().filename().u8string(), isDirectory, size < 0 ? 0 : size});
    }
    std::sort(entries->begin(), entries->end(), [](const Entry& a, const Entry& b) { return a.name < b.name; });
    return error ? Error_Unexpected : Error_None;
}

namespace {

class RomMount : public Mount {
public:
    RomMount(RomLayers layers, bool redirects) : m_Layers(std::move(layers)), m_Redirects(redirects) {}

    Error Open(const std::string& path, bool write, std::unique_ptr<Node>* node) override {
        if (write) {
            return Error_WriteNotPermitted;
        }
        std::string redirected;
        if (m_Redirects && RedirectRom(path, &redirected)) {
            return OpenNode(stdfs::u8path(redirected), false, node);
        }
        return OpenInLayers(m_Layers, path, node);
    }

    Error EntryType(const std::string& path, bool* isDirectory) override {
        std::string redirected;
        if (m_Redirects && RedirectRom(path, &redirected)) {
            std::error_code error;
            *isDirectory = false;
            return stdfs::is_regular_file(stdfs::u8path(redirected), error) ? Error_None : Error_PathNotFound;
        }
        return FindInLayers(m_Layers, path, isDirectory) ? Error_None : Error_PathNotFound;
    }

    Error List(const std::string& path, std::vector<Entry>* entries) override { return ListLayers(m_Layers, path, entries); }

private:
    RomLayers m_Layers;
    bool m_Redirects;
};

bool SyncTree(const stdfs::path& root) {
    std::error_code error;
    for (stdfs::recursive_directory_iterator it(root, error); !error && it != stdfs::recursive_directory_iterator();
         it.increment(error)) {
        std::error_code ignored;
        if (!it->is_directory(ignored)) {
            const host::File file = host::Open(it->path(), true);
            if (file == host::INVALID_FILE) {
                return false;
            }
            const bool synced = host::Sync(file);
            host::Close(file);
            if (!synced) {
                return false;
            }
        }
    }
    return !error;
}

bool CopyTree(const stdfs::path& from, const stdfs::path& to) {
    std::error_code error;
    stdfs::create_directories(to, error);
    if (error) {
        return false;
    }
    stdfs::copy(from, to, stdfs::copy_options::recursive, error);
    return !error;
}

// Another program (a virus scanner, a backup) or a feature that reads the save may hold a file of it for a moment, and
// then a folder can't be taken away or renamed: tried again for a second at most.
template <class Work>
bool TryAgain(const Work& work) {
    for (int i = 0; i < 20; i++) {
        if (work()) {
            return true;
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(50));
    }
    return false;
}

bool RemoveTree(const stdfs::path& path) {
    return TryAgain([&path] {
        std::error_code error;
        stdfs::remove_all(path, error);
        return !error;
    });
}

// The save folder holds "data" (the committed save), "staging" (what the game works on) and, during a commit,
// "commit". Renaming the finished copy to "commit" is the moment the new save counts: from then on an interrupted
// commit is completed at the next mount, and before it the old save is still whole.
class SaveMount : public Mount {
public:
    explicit SaveMount(const stdfs::path& root)
        : m_Data(root / "data"), m_Staging(root / "staging"), m_Commit(root / "commit"), m_Copy(root / "commit.tmp") {}

    bool Prepare() {
        std::error_code error;
        if (stdfs::exists(m_Commit, error) && !Install()) {
            return false;
        }
        if (!RemoveTree(m_Copy) || !RemoveTree(m_Staging)) {
            return false;
        }
        stdfs::create_directories(m_Data, error);
        return !error && CopyTree(m_Data, m_Staging);
    }

    Error Open(const std::string& path, bool write, std::unique_ptr<Node>* node) override {
        const Error result = OpenNode(Host(path), write, node);
        if (result == Error_None && write) {
            m_Dirty = true;
        }
        return result;
    }

    Error EntryType(const std::string& path, bool* isDirectory) override {
        std::error_code error;
        const stdfs::file_status status = stdfs::status(Host(path), error);
        if (!stdfs::exists(status)) {
            return Error_PathNotFound;
        }
        *isDirectory = stdfs::is_directory(status);
        return Error_None;
    }

    Error List(const std::string& path, std::vector<Entry>* entries) override { return ListHost(Host(path), entries); }

    Error CreateFile(const std::string& path, int64_t size) override {
        const Error check = CheckNew(path);
        if (check != Error_None) {
            return check;
        }
        if (files::IsTestDiskFull()) {
            return Error_NotEnoughSpace;
        }
        const host::File file = host::Create(Host(path));
        if (file == host::INVALID_FILE) {
            return Error_Unexpected;
        }
        const bool sized = host::SetSize(file, size);
        host::Close(file);
        m_Dirty = true;
        if (!sized) {
            std::error_code error;
            stdfs::remove(Host(path), error);
            return Error_NotEnoughSpace;
        }
        return Error_None;
    }

    Error DeleteFile(const std::string& path) override {
        std::error_code error;
        if (!stdfs::is_regular_file(Host(path), error)) {
            return Error_PathNotFound;
        }
        if (!stdfs::remove(Host(path), error)) {
            return Error_Unexpected;
        }
        m_Dirty = true;
        return Error_None;
    }

    Error CreateDirectory(const std::string& path) override {
        const Error check = CheckNew(path);
        if (check != Error_None) {
            return check;
        }
        std::error_code error;
        stdfs::create_directory(Host(path), error);
        m_Dirty = true;
        return error ? Error_Unexpected : Error_None;
    }

    Error FreeSpace(int64_t* size) override {
        std::error_code error;
        const stdfs::space_info space = stdfs::space(m_Staging, error);
        *size = error ? 0 : static_cast<int64_t>(space.available);
        return error ? Error_Unexpected : Error_None;
    }

    Error Commit() override {
        if (!m_Dirty) {
            return Error_None;
        }
        std::error_code error;
        // A commit that could not be installed earlier goes in first.
        if (stdfs::exists(m_Commit, error) && !Install()) {
            return Error_Unexpected;
        }
        if (!RemoveTree(m_Copy) || !CopyTree(m_Staging, m_Copy) || files::IsTestDiskFull() || !SyncTree(m_Copy) ||
            !TryAgain([this] { return host::Rename(m_Copy, m_Commit); })) {
            return Error_NotEnoughSpace;
        }
        m_Dirty = false;
        // The save is safe from here on; if the swap fails now, the next mount finishes it.
        Install();
        return Error_None;
    }

private:
    bool Install() {
        return RemoveTree(m_Data) && TryAgain([this] { return host::Rename(m_Commit, m_Data); });
    }

    Error CheckNew(const std::string& path) {
        std::error_code error;
        if (path.empty() || stdfs::exists(Host(path), error)) {
            return Error_PathAlreadyExists;
        }
        return stdfs::is_directory(Host(path).parent_path(), error) ? Error_None : Error_PathNotFound;
    }

    stdfs::path Host(const std::string& path) const {
        return path.empty() ? m_Staging : m_Staging / stdfs::u8path(path);
    }

    stdfs::path m_Data, m_Staging, m_Commit, m_Copy;
    bool m_Dirty = false;
};

}  // namespace

std::shared_ptr<Mount> MakeRomMount(const std::string& game, const std::string& update) {
    files::RomProblem problem;
    RomLayers layers = MakeRomLayers({game, update}, true, &problem);
    return layers.empty() ? nullptr : std::make_shared<RomMount>(std::move(layers), true);
}

std::shared_ptr<Mount> MakeFolderMount(const std::string& directory) {
    std::error_code error;
    if (directory.empty() || !stdfs::is_directory(stdfs::u8path(directory), error)) {
        return nullptr;
    }
    // (a folder of the player's own, which may change: nobody waits for what is missing)
    files::RomProblem problem;
    return std::make_shared<RomMount>(MakeRomLayers({directory, ""}, false, &problem), false);
}

std::shared_ptr<Mount> MakeSaveMount(const std::string& directory) {
    if (directory.empty()) {
        return nullptr;
    }
    std::shared_ptr<SaveMount> mount = std::make_shared<SaveMount>(stdfs::u8path(directory));
    return mount->Prepare() ? mount : nullptr;
}

}  // namespace fs

static std::atomic<bool> s_IsTestDiskFull{false};
void files::SetTestDiskFull(bool isFull) { s_IsTestDiskFull = isFull; }
bool files::IsTestDiskFull() { return s_IsTestDiskFull; }

}  // namespace pce
