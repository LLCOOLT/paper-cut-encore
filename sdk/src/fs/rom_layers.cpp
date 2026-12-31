#include "rom_layers.h"

#include <stdio.h>

#include <algorithm>
#include <atomic>
#include <chrono>
#include <functional>
#include <iterator>
#include <mutex>
#include <set>
#include <system_error>
#include <thread>
#include <unordered_map>

#include "host_node.h"
#include "nup_file.h"
#include "pce/lost_files.h"

namespace pce {
namespace fs {
namespace {

namespace stdfs = std::filesystem;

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

typedef std::function<Error(std::unique_ptr<Node>*)> Opener;

/** A file of the game: opened again when what it lay on comes back. */
class RomNode : public Node {
public:
    RomNode(const stdfs::path& path, const Opener& open, std::unique_ptr<Node> node) : m_Path(path), m_Open(open), m_Node(std::move(node)) {}
    Error Read(int64_t offset, void* buffer, size_t size, size_t* readSize) override {
        std::lock_guard<std::mutex> lock(m_Mutex);
        Error result = m_Node->Read(offset, buffer, size, readSize);
        if (result != Error_None && result != Error_DataCorrupted) {
            UntilRead(m_Path, [&] {
                std::unique_ptr<Node> next;
                if (m_Open(&next) == Error_None) {
                    m_Node = std::move(next);
                    result = m_Node->Read(offset, buffer, size, readSize);
                }
                return result == Error_None || result == Error_DataCorrupted;
            });
        }
        return result;
    }
    Error Write(int64_t, const void*, size_t) override { return Error_WriteNotPermitted; }
    Error Size(int64_t* size) override {
        std::lock_guard<std::mutex> lock(m_Mutex);
        return m_Node->Size(size);
    }
    Error SetSize(int64_t) override { return Error_WriteNotPermitted; }
    Error Flush() override { return Error_None; }

private:
    stdfs::path m_Path;
    Opener m_Open;
    std::unique_ptr<Node> m_Node;
    std::mutex m_Mutex;
};

/** Opens a file that is known to be there. `path`: what lies on this machine. */
Error OpenKnown(const stdfs::path& path, const Opener& open, bool waits, std::unique_ptr<Node>* node) {
    if (!waits) {
        return open(node);
    }
    std::unique_ptr<Node> opened;
    Error result = Error_None;
    UntilRead(path, [&] { return (result = open(&opened)) == Error_None; });
    if (result == Error_None) {
        node->reset(new RomNode(path, open, std::move(opened)));
    }
    return result;
}

class FolderLayer : public RomLayer {
public:
    FolderLayer(const stdfs::path& root, bool waits) : m_Root(root), m_Waits(waits) {}

    bool Find(const std::string& path, bool* isDirectory) override {
        stdfs::path found;
        return Find(path, &found, isDirectory);
    }

    bool List(const std::string& path, std::vector<Entry>* entries) override {
        stdfs::path found;
        bool isDirectory;
        std::vector<Entry> own;
        if (!Find(path, &found, &isDirectory) || !isDirectory || ListHost(found, &own) != Error_None) {
            return false;
        }
        entries->insert(entries->end(), own.begin(), own.end());
        return true;
    }

    Error Open(const std::string& path, std::unique_ptr<Node>* node) override {
        stdfs::path found;
        bool isDirectory;
        if (!Find(path, &found, &isDirectory) || isDirectory) {
            return Error_PathNotFound;
        }
        // (it stands in its folder's list)
        return OpenKnown(found, [found](std::unique_ptr<Node>* opened) { return OpenNode(found, false, opened); }, m_Waits, node);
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
        m_Waits ? UntilRead(path, list) : list();
        std::vector<Child>& children = m_Folders[key];
        for (const Entry& entry : entries) {
            children.push_back({entry.name, entry.isDirectory});
        }
        return children;
    }

    stdfs::path m_Root;
    bool m_Waits;
    std::mutex m_Mutex;
    Folders m_Folders;
};

class ContainerLayer : public RomLayer {
public:
    ContainerLayer(std::shared_ptr<RomContainer> container, const RomTree& tree, bool waits) : m_Container(std::move(container)), m_Tree(tree), m_Waits(waits) {}

    bool Find(const std::string& path, bool* isDirectory) override {
        *isDirectory = m_Tree.FindFolder(path) != nullptr;
        return *isDirectory || m_Tree.FindFile(path) != nullptr;
    }
    bool List(const std::string& path, std::vector<Entry>* entries) override {
        const RomTree::Folder* const folder = m_Tree.FindFolder(path);
        if (folder != nullptr) {
            m_Tree.List(*folder, entries);
        }
        return folder != nullptr;
    }
    Error Open(const std::string& path, std::unique_ptr<Node>* node) override {
        const RomTree::File* const file = m_Tree.FindFile(path);
        if (file == nullptr) {
            return Error_PathNotFound;
        }
        const std::shared_ptr<RomContainer> container = m_Container;  // (an open file may outlive the mount)
        return OpenKnown(container->GetPath(), [container, file](std::unique_ptr<Node>* opened) { return container->OpenFile(*file, opened); }, m_Waits, node);
    }

private:
    std::shared_ptr<RomContainer> m_Container;
    const RomTree& m_Tree;  // the container's
    bool m_Waits;
};

/** Adds the layers for one place. */
files::RomProblem AddLayers(const std::string& path, bool waits, RomLayers* layers) {
    std::error_code error;
    const stdfs::path place = stdfs::u8path(path);
    const stdfs::file_status status = stdfs::status(place, error);
    if (path.empty() || !stdfs::exists(status)) {
        return files::ROM_NOT_THERE;
    }
    if (stdfs::is_directory(status)) {
        layers->emplace_back(new FolderLayer(place, waits));
        return files::ROM_FINE;
    }
    ContainerState state;
    std::shared_ptr<RomContainer> container = RomImage::Open(place, &state);
    if (state == CONTAINER_OF_OTHER_KIND) {
        container = NupFile::Open(place, &state);
    }
    if (container == nullptr) {
        return state == CONTAINER_UNREADABLE ? files::ROM_UNREADABLE : state == CONTAINER_OF_OTHER_KIND ? files::ROM_OTHER_KIND : files::ROM_DAMAGED;
    }
    for (const RomTree& tree : container->GetTrees()) {
        layers->emplace_back(new ContainerLayer(container, tree, waits));
    }
    return container->GetTrees().empty() ? files::ROM_OTHER_KIND : files::ROM_FINE;
}

}  // namespace

RomLayers MakeRomLayers(const files::RomSource& source, bool waits, files::RomProblem* problem) {
    RomLayers game, layers;
    *problem = AddLayers(source.game, waits, &game);
    if (*problem != files::ROM_FINE) {
        return layers;
    }
    if (!source.update.empty() && AddLayers(source.update, waits, &layers) != files::ROM_FINE) {
        fprintf(stderr, "[fs] the update can't be read, the game goes without: %s\n", source.update.c_str());
    }
    std::move(game.begin(), game.end(), std::back_inserter(layers));
    return layers;
}

bool FindInLayers(const RomLayers& layers, const std::string& path, bool* isDirectory) {
    return std::any_of(layers.begin(), layers.end(), [&](const std::unique_ptr<RomLayer>& layer) { return layer->Find(path, isDirectory); });
}

Error OpenInLayers(const RomLayers& layers, const std::string& path, std::unique_ptr<Node>* node) {
    Error result = Error_PathNotFound;
    for (const std::unique_ptr<RomLayer>& layer : layers) {
        if ((result = layer->Open(path, node)) != Error_PathNotFound) {
            break;
        }
    }
    return result;
}

Error ListLayers(const RomLayers& layers, const std::string& path, std::vector<Entry>* entries) {
    bool isFound = false;
    std::vector<Entry> all;
    for (const std::unique_ptr<RomLayer>& layer : layers) {
        isFound = layer->List(path, &all) || isFound;
    }
    if (!isFound) {
        return Error_PathNotFound;
    }
    std::set<std::string> names;
    for (Entry& entry : all) {
        if (layers.size() == 1 || names.insert(Lower(entry.name)).second) {
            entries->push_back(std::move(entry));
        }
    }
    std::sort(entries->begin(), entries->end(), [](const Entry& a, const Entry& b) { return a.name < b.name; });
    return Error_None;
}

}  // namespace fs

void files::SetLostFileQuestion(bool (*ask)(const std::string& file)) { fs::s_AskLost = ask; }

}  // namespace pce
