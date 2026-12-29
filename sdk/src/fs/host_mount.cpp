// The ROM mount (a folder, read-only) and the save data mount (a staging copy that Commit swaps in).

#include <atomic>
#include <algorithm>
#include <chrono>
#include <system_error>
#include <thread>
#include <unordered_map>

#include "pce/test_faults.h"
#include "host_file.h"
#include "mount.h"
#include "pce/lost_files.h"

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

std::string Lower(std::string text) {
    for (char& c : text) {
        if (c >= 'A' && c <= 'Z') {
            c += 'a' - 'A';
        }
    }
    return text;
}

std::atomic<bool (*)(const std::string&)> s_AskLost{nullptr};

/**
 * `work` reads something of the game that was there when it was looked for. While it fails, the card or the drive is
 * gone: it is tried for two seconds, then the player is asked. False: nobody can be asked.
 */
template <class Work>
bool UntilRead(const stdfs::path& file, const Work& work) {
    if (work()) {
        return true;
    }
    static std::mutex s_Mutex;  // one question for all
    std::lock_guard<std::mutex> lock(s_Mutex);
    for (;;) {
        for (int i = 0; i < 10; i++) {
            if (work()) {
                return true;
            }
            std::this_thread::sleep_for(std::chrono::milliseconds(200));
        }
        bool (*const ask)(const std::string&) = s_AskLost.load();
        fprintf(stderr, "[fs] can't be read: %s\n", file.u8string().c_str());
        if (ask == nullptr || !ask(file.u8string())) {
            return false;
        }
    }
}

/** A file of the game: opened again when what it lay on comes back. */
class RomNode : public Node {
public:
    RomNode(const stdfs::path& path, std::unique_ptr<Node> node) : m_Path(path), m_Node(std::move(node)) {}
    Error Read(int64_t offset, void* buffer, size_t size, size_t* readSize) override {
        std::lock_guard<std::mutex> lock(m_Mutex);
        Error result = m_Node->Read(offset, buffer, size, readSize);
        if (result != Error_None) {
            UntilRead(m_Path, [&] {
                std::unique_ptr<Node> next;
                if (OpenNode(m_Path, false, &next) == Error_None) {
                    m_Node = std::move(next);
                    result = m_Node->Read(offset, buffer, size, readSize);
                }
                return result == Error_None;
            });
        }
        return result;
    }
    Error Write(int64_t, const void*, size_t) override { return Error_WriteNotPermitted; }
    Error Size(int64_t* size) override { return m_Node->Size(size); }
    Error SetSize(int64_t) override { return Error_WriteNotPermitted; }
    Error Flush() override { return Error_None; }

private:
    stdfs::path m_Path;
    std::unique_ptr<Node> m_Node;
    std::mutex m_Mutex;
};

class RomMount : public Mount {
public:
    RomMount(const std::string& root, bool redirects) : m_Root(stdfs::u8path(root)), m_Redirects(redirects) {}

    Error Open(const std::string& path, bool write, std::unique_ptr<Node>* node) override {
        if (write) {
            return Error_WriteNotPermitted;
        }
        std::string redirected;
        if (m_Redirects && RedirectRom(path, &redirected)) {
            return OpenNode(stdfs::u8path(redirected), false, node);
        }
        stdfs::path found;
        bool isDirectory;
        if (!Find(path, &found, &isDirectory) || isDirectory) {
            return Error_PathNotFound;
        }
        // (it stands in its folder's list)
        std::unique_ptr<Node> opened;
        Error result = Error_None;
        const auto open = [&] { return (result = OpenNode(found, false, &opened)) == Error_None; };
        if (!m_Redirects) {  // (a folder of the player's own, which he may change)
            return OpenNode(found, false, node);
        }
        UntilRead(found, open);
        if (result == Error_None) {
            node->reset(new RomNode(found, std::move(opened)));
        }
        return result;
    }

    Error EntryType(const std::string& path, bool* isDirectory) override {
        std::string redirected;
        if (m_Redirects && RedirectRom(path, &redirected)) {
            std::error_code error;
            *isDirectory = false;
            return stdfs::is_regular_file(stdfs::u8path(redirected), error) ? Error_None : Error_PathNotFound;
        }
        stdfs::path found;
        return Find(path, &found, isDirectory) ? Error_None : Error_PathNotFound;
    }

    Error List(const std::string& path, std::vector<Entry>* entries) override {
        stdfs::path found;
        bool isDirectory;
        if (!Find(path, &found, &isDirectory) || !isDirectory) {
            return Error_PathNotFound;
        }
        return ListHost(found, entries);
    }

private:
    struct Child {
        std::string name;
        bool isDirectory;
    };
    typedef std::unordered_map<std::string, std::vector<Child>> Folders;

    // The console's ROM is case-sensitive, so the names on disk are compared: an exact match first. A folder that
    // was extracted or copied with other letter case still works, the same way on every platform.
    bool Find(const std::string& path, stdfs::path* found, bool* isDirectory) {
        std::lock_guard<std::mutex> lock(m_Mutex);
        stdfs::path current = m_Root;
        std::string key;
        bool directory = true;
        for (size_t begin = 0; begin < path.size();) {
            size_t end = path.find('/', begin);
            end = end == std::string::npos ? path.size() : end;
            const std::string name = path.substr(begin, end - begin);
            begin = end + 1;
            if (!directory) {
                return false;
            }
            const Child* match = nullptr;
            for (const Child& child : Children(key, current)) {
                if (child.name == name) {
                    match = &child;
                    break;
                }
                if (match == nullptr && Lower(child.name) == Lower(name)) {
                    match = &child;
                }
            }
            if (match == nullptr) {
                return false;
            }
            current /= stdfs::u8path(match->name);
            key += match->name + '/';
            directory = match->isDirectory;
        }
        *found = current;
        *isDirectory = directory;
        return true;
    }

    // The ROM does not change, so each folder is read once: the game looks files up all the time.
    const std::vector<Child>& Children(const std::string& key, const stdfs::path& path) {
        Folders::iterator known = m_Folders.find(key);
        if (known != m_Folders.end()) {
            return known->second;
        }
        // (what isn't there would be missing for ever)
        std::vector<Entry> entries;
        const auto list = [&] { return ListHost(path, &entries) == Error_None; };
        m_Redirects ? UntilRead(path, list) : list();
        std::vector<Child>& children = m_Folders[key];
        for (const Entry& entry : entries) {
            children.push_back({entry.name, entry.isDirectory});
        }
        return children;
    }

    stdfs::path m_Root;
    bool m_Redirects;
    std::mutex m_Mutex;
    Folders m_Folders;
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

namespace {

std::shared_ptr<Mount> MakeReadOnlyMount(const std::string& directory, bool redirects) {
    std::error_code error;
    if (directory.empty() || !stdfs::is_directory(stdfs::u8path(directory), error)) {
        return nullptr;
    }
    return std::make_shared<RomMount>(directory, redirects);
}

}  // namespace

std::shared_ptr<Mount> MakeRomMount(const std::string& directory) { return MakeReadOnlyMount(directory, true); }

std::shared_ptr<Mount> MakeFolderMount(const std::string& directory) { return MakeReadOnlyMount(directory, false); }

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

void files::SetLostFileQuestion(bool (*ask)(const std::string& file)) { fs::s_AskLost = ask; }

}  // namespace pce
