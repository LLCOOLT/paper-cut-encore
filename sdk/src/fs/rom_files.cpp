// The game's files for who looks into them without the game running (pce/rom_files.h).
#include "pce/rom_files.h"

#include <string.h>

#include <filesystem>
#include <system_error>

#include "nup_file.h"
#include "rom_layers.h"

namespace pce {
namespace files {
namespace {

class LayeredFile : public RomFile {
public:
    LayeredFile(std::unique_ptr<fs::Node> node, int64_t size) : m_Node(std::move(node)), m_Size(size) {}
    int64_t GetSize() override { return m_Size; }
    int64_t ReadAt(int64_t offset, void* buffer, size_t size) override {
        size_t got = 0;
        return m_Node->Read(offset, buffer, size, &got) == fs::Error_None ? static_cast<int64_t>(got) : -1;
    }

private:
    std::unique_ptr<fs::Node> m_Node;
    int64_t m_Size;
};

class LayeredFiles : public RomFiles {
public:
    explicit LayeredFiles(fs::RomLayers layers) : m_Layers(std::move(layers)) {}
    bool HasFile(const std::string& path) override {
        bool isDirectory;
        return fs::FindInLayers(m_Layers, path, &isDirectory) && !isDirectory;
    }
    bool HasFolder(const std::string& path) override {
        bool isDirectory;
        return fs::FindInLayers(m_Layers, path, &isDirectory) && isDirectory;
    }
    int64_t GetSize(const std::string& path) override {
        const std::unique_ptr<RomFile> file = OpenFile(path);
        return file != nullptr ? file->GetSize() : -1;
    }
    bool List(const std::string& path, std::vector<RomEntry>* entries) override {
        std::vector<fs::Entry> found;
        entries->clear();
        if (fs::ListLayers(m_Layers, path, &found) != fs::Error_None) {
            return false;
        }
        for (fs::Entry& entry : found) {
            entries->push_back({std::move(entry.name), entry.isDirectory, entry.size});
        }
        return true;
    }
    std::unique_ptr<RomFile> OpenFile(const std::string& path) override {
        std::unique_ptr<fs::Node> node;
        int64_t size = 0;
        if (fs::OpenInLayers(m_Layers, path, &node) != fs::Error_None || node->Size(&size) != fs::Error_None) {
            return nullptr;
        }
        return std::unique_ptr<RomFile>(new LayeredFile(std::move(node), size));
    }

private:
    fs::RomLayers m_Layers;
};

// A text that the update to 1.0.1 changed tells the versions apart by its size.
const char VERSION_FILE[] = "msg/US_English_Final/muj.msbt";
const int64_t VERSION_FILE_SIZE_100 = 128480, VERSION_FILE_SIZE_101 = 128496;

size_t ReadStart(const std::string& path, uint8_t* bytes, size_t size) {
    std::error_code error;
    const std::filesystem::path place = std::filesystem::u8path(path);
    if (!std::filesystem::is_regular_file(place, error)) {
        return 0;
    }
    const host::File file = host::Open(place, false);
    if (file == host::INVALID_FILE) {
        return 0;
    }
    const int64_t got = host::ReadAt(file, 0, bytes, size);
    host::Close(file);
    return got > 0 ? static_cast<size_t>(got) : 0;
}

}  // namespace

std::shared_ptr<RomFiles> RomFiles::Open(const RomSource& source, RomProblem* problem) {
    RomProblem ignored;
    fs::RomLayers layers = fs::MakeRomLayers(source, false, problem != nullptr ? problem : &ignored);
    return layers.empty() ? nullptr : std::make_shared<LayeredFiles>(std::move(layers));
}

bool RomFiles::Read(const std::string& path, std::vector<uint8_t>* bytes) {
    bytes->clear();
    const std::unique_ptr<RomFile> file = OpenFile(path);
    if (file == nullptr) {
        return false;
    }
    bytes->resize(static_cast<size_t>(file->GetSize()));
    return bytes->empty() || file->ReadAt(0, bytes->data(), bytes->size()) == static_cast<int64_t>(bytes->size());
}

RomVersion GetRomVersion(RomFiles& files) {
    const int64_t size = files.GetSize(VERSION_FILE);
    const bool isKnown = size == VERSION_FILE_SIZE_100 || size == VERSION_FILE_SIZE_101;
    for (const char* folder : {"sound", "ui", "character", "map"}) {
        if (!files.HasFolder(folder)) {
            return size == VERSION_FILE_SIZE_101 ? ROM_UPDATE_ONLY : isKnown ? ROM_INCOMPLETE : ROM_OTHER_GAME;
        }
    }
    if (!isKnown && size >= 0) {
        return ROM_UNKNOWN_VERSION;
    }
    // (without that text, or when it can't be opened, nothing is known of the version)
    if (!isKnown || !files.HasFolder("shaders") || !files.HasFolder("effect")) {
        return ROM_INCOMPLETE;
    }
    return size == VERSION_FILE_SIZE_100 ? ROM_100 : ROM_101;
}

bool IsGamePackage(const std::string& path) {
    const std::string name = fs::Lower(path);
    for (const char* ending : {".nsp", ".xci", ".nca", ".nsz", ".xcz", ".ncz"}) {
        const size_t length = strlen(ending);
        if (name.size() > length && name.compare(name.size() - length, length, ending) == 0) {
            std::error_code error;
            return std::filesystem::is_regular_file(std::filesystem::u8path(path), error);
        }
    }
    uint8_t start[0x104];
    const size_t size = ReadStart(path, start, sizeof(start));
    return (size >= 4 && memcmp(start, "PFS0", 4) == 0) || (size == sizeof(start) && memcmp(start + 0x100, "HEAD", 4) == 0);
}

bool IsRomContainer(const std::string& path) {
    uint8_t start[0x80];
    const size_t size = ReadStart(path, start, sizeof(start));
    return fs::RomImage::HasHeader(start, size) || fs::NupFile::HasHeader(start, size);
}

}  // namespace files
}  // namespace pce
