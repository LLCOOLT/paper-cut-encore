// nn::fs: the mount table, path checking, handles and locks. The file systems are in *_mount.cpp.

#include <string.h>

#include "mount.h"
#include "nn/fs/fs_Directory.h"
#include "nn/fs/fs_File.h"
#include "nn/fs/fs_Mount.h"
#include "nn/fs/fs_Priority.h"
#include "nn/fs/fs_SaveData.h"
#include "pce/files.h"
#include "pce/rom_files.h"

namespace pce {
namespace {

// Never destroyed, since threads of the game may still use files while the program ends.
struct Globals {
    std::mutex mutex;
    std::map<std::string, std::shared_ptr<fs::Mount>> mounts;
    files::RomSource rom;
    std::shared_ptr<files::RomFiles> romFiles;  // made when somebody asks
    std::string saveDirectory;
    files::RomRedirect redirect;
};

Globals& Get() {
    static Globals* globals = new Globals;
    return *globals;
}

}  // namespace

namespace files {

void SetRomDirectory(const std::string& path, const std::string& update) {
    std::lock_guard<std::mutex> lock(Get().mutex);
    Get().rom = {path, update};
    Get().romFiles = nullptr;
}

/** Null: there is no copy of the game. */
static std::shared_ptr<RomFiles> GetRomFiles() {
    std::lock_guard<std::mutex> lock(Get().mutex);
    if (Get().romFiles == nullptr) {
        Get().romFiles = RomFiles::Open(Get().rom);
    }
    return Get().romFiles;
}

bool HasRomFile(const std::string& romPath) {
    const std::shared_ptr<RomFiles> files = GetRomFiles();
    return files != nullptr && files->HasFile(romPath);
}

bool HasRomFolder(const std::string& romPath) {
    const std::shared_ptr<RomFiles> files = GetRomFiles();
    return files != nullptr && files->HasFolder(romPath);
}

void SetSaveDirectory(const std::string& path) {
    std::lock_guard<std::mutex> lock(Get().mutex);
    Get().saveDirectory = path;
}

std::string GetSaveDirectory() {
    std::lock_guard<std::mutex> lock(Get().mutex);
    return Get().saveDirectory;
}

void SetRomRedirect(RomRedirect redirect) {
    std::lock_guard<std::mutex> lock(Get().mutex);
    Get().redirect = std::move(redirect);
}

bool MountFolder(const char* name, const std::string& path) {
    std::shared_ptr<fs::Mount> mount = fs::MakeFolderMount(path);
    std::lock_guard<std::mutex> lock(Get().mutex);
    return mount != nullptr && Get().mounts.emplace(name, std::move(mount)).second;
}

}  // namespace files

namespace fs {

bool RedirectRom(const std::string& romPath, std::string* hostPath) {
    files::RomRedirect redirect;
    {
        std::lock_guard<std::mutex> lock(Get().mutex);
        redirect = Get().redirect;
    }
    return redirect && redirect(romPath, hostPath);
}

}  // namespace fs
}  // namespace pce

namespace nn {
namespace fs {
namespace {

using ::pce::Get;
using ::pce::fs::Entry;
using ::pce::fs::Error;
using ::pce::fs::MakeResult;
using ::pce::fs::Node;
namespace err = ::pce::fs;
typedef std::shared_ptr<::pce::fs::Mount> MountPointer;

/** Names Windows keeps for devices, with any extension. */
bool IsDeviceName(const std::string& name) {
    std::string stem = name.substr(0, name.find('.'));
    for (char& c : stem) {
        c = c >= 'a' && c <= 'z' ? c - 'a' + 'A' : c;
    }
    if (stem == "CON" || stem == "PRN" || stem == "AUX" || stem == "NUL") {
        return true;
    }
    return stem.size() == 4 && (stem.compare(0, 3, "COM") == 0 || stem.compare(0, 3, "LPT") == 0) && stem[3] >= '0' &&
           stem[3] <= '9';
}

// A name that could leave the mount, or mean something else on some host file system, is refused.
bool IsSafeName(const std::string& name) {
    if (name.empty() || name.back() == '.' || name.back() == ' ' || IsDeviceName(name)) {
        return false;
    }
    for (unsigned char c : name) {
        if (c < 0x20 || strchr("\\:<>\"|?*", c) != nullptr) {
            return false;
        }
    }
    return true;
}

/** Splits "name:/a//b/" into the mount and "a/b". */
Error Resolve(const char* full, MountPointer* mount, std::string* path) {
    const char* colon = full == nullptr ? nullptr : strchr(full, ':');
    if (colon == nullptr || colon[1] != '/') {
        return err::Error_InvalidPath;
    }
    path->clear();
    for (const char* begin = colon + 1; *begin != '\0';) {
        const char* end = strchr(begin, '/');
        end = end == nullptr ? begin + strlen(begin) : end;
        if (end != begin) {
            const std::string name(begin, end);
            if (!IsSafeName(name)) {
                return err::Error_InvalidPath;
            }
            *path += path->empty() ? name : '/' + name;
        }
        begin = *end == '/' ? end + 1 : end;
    }
    std::lock_guard<std::mutex> lock(Get().mutex);
    const auto found = Get().mounts.find(std::string(full, colon));
    if (found == Get().mounts.end()) {
        return err::Error_PathNotFound;
    }
    *mount = found->second;
    return err::Error_None;
}

/** The mount of "name" or "name:/...". */
MountPointer FindMount(const char* name) {
    std::lock_guard<std::mutex> lock(Get().mutex);
    const auto found = Get().mounts.find(std::string(name, strcspn(name, ":")));
    return found == Get().mounts.end() ? nullptr : found->second;
}

Result AddMount(const char* name, MountPointer mount) {
    if (mount == nullptr) {
        return MakeResult(err::Error_PathNotFound);
    }
    std::lock_guard<std::mutex> lock(Get().mutex);
    return MakeResult(Get().mounts.emplace(name, std::move(mount)).second ? err::Error_None
                                                                         : err::Error_MountNameAlreadyExists);
}

struct OpenedFile {
    MountPointer mount;
    std::unique_ptr<Node> node;
    std::string path;
    bool write;
    int mode;
};

struct OpenedDirectory {
    std::vector<Entry> entries;
    size_t next = 0;
};

/** Null for no handle and for a file whose mount is gone. */
OpenedFile* Opened(FileHandle handle) {
    OpenedFile* file = static_cast<OpenedFile*>(handle.handle);
    return file != nullptr && file->node != nullptr ? file : nullptr;
}

}  // namespace

// The sdk uses the C++ heap; the game's allocator is for the console's work memory.
void SetAllocator(AllocateFunction, DeallocateFunction) {}

Result QueryMountRomCacheSize(size_t* size) {
    // Nothing is cached in it, but the game allocates what is asked for.
    *size = 0x1000;
    return MakeResult(err::Error_None);
}

Result MountRom(const char* name, void*, size_t) {
    ::pce::files::RomSource rom;
    {
        std::lock_guard<std::mutex> lock(Get().mutex);
        rom = Get().rom;
    }
    return AddMount(name, ::pce::fs::MakeRomMount(rom.game, rom.update));
}

Result MountSaveData(const char* name, const account::Uid&) {
    // One save folder for the one player. Checked first: preparing it again would drop uncommitted changes.
    if (FindMount(name) != nullptr) {
        return MakeResult(err::Error_MountNameAlreadyExists);
    }
    std::string directory;
    {
        std::lock_guard<std::mutex> lock(Get().mutex);
        directory = Get().saveDirectory;
    }
    return AddMount(name, ::pce::fs::MakeSaveMount(directory));
}

size_t GetRamDiskBufferSize(size_t size) { return (size + 0xfff) & ~static_cast<size_t>(0xfff); }

Result MountRamDisk(const char* name, void* buffer, size_t bufferSize) {
    if (buffer == nullptr) {
        return MakeResult(err::Error_InvalidArgument);
    }
    return AddMount(name, ::pce::fs::MakeRamMount(buffer, bufferSize));
}

void Unmount(const char* name) {
    MountPointer old;  // destroyed after the lock is released
    std::lock_guard<std::mutex> lock(Get().mutex);
    const auto found = Get().mounts.find(std::string(name, strcspn(name, ":")));
    if (found != Get().mounts.end()) {
        old = std::move(found->second);
        Get().mounts.erase(found);
        std::lock_guard<std::mutex> files(old->lockMutex);
        for (std::unique_ptr<::pce::fs::Node>* node : old->nodes) {
            node->reset();
        }
        old->nodes.clear();
        old->locks.clear();
    }
}

void EnableGlobalFileDataCache(void*, size_t) {}

void SetPriorityOnCurrentThread(Priority) {}

Result Commit(const char* name) {
    const MountPointer mount = FindMount(name);
    if (mount == nullptr) {
        return MakeResult(err::Error_PathNotFound);
    }
    std::lock_guard<std::mutex> lock(mount->lockMutex);
    for (const auto& file : mount->locks) {
        if (file.second.writer) {
            return MakeResult(err::Error_TargetLocked);
        }
    }
    return MakeResult(mount->Commit());
}

Result OpenFile(FileHandle* handle, const char* full, int mode) {
    handle->handle = nullptr;
    MountPointer mount;
    std::string path;
    Error result = Resolve(full, &mount, &path);
    if (result != err::Error_None) {
        return MakeResult(result);
    }
    const bool write = (mode & (OpenMode_Write | OpenMode_AllowAppend)) != 0;
    std::unique_ptr<OpenedFile> file(new OpenedFile{mount, nullptr, path, write, mode});
    std::lock_guard<std::mutex> lock(mount->lockMutex);
    result = mount->Open(path, write, &file->node);
    if (result != err::Error_None) {
        return MakeResult(result);
    }
    const auto found = mount->locks.find(path);
    if (found != mount->locks.end() && (write || found->second.writer)) {
        return MakeResult(err::Error_TargetLocked);
    }
    ::pce::fs::Mount::Lock& state = mount->locks[path];
    if (write) {
        state.writer = true;
    } else {
        state.readers++;
    }
    mount->nodes.insert(&file->node);
    handle->handle = file.release();
    return MakeResult(err::Error_None);
}

void CloseFile(FileHandle handle) {
    OpenedFile* file = static_cast<OpenedFile*>(handle.handle);
    if (file == nullptr) {
        return;
    }
    {
        std::lock_guard<std::mutex> lock(file->mount->lockMutex);
        // False after an unmount, which also dropped the locks.
        const bool mounted = file->mount->nodes.erase(&file->node) != 0;
        const auto found = file->mount->locks.find(file->path);
        if (mounted && found != file->mount->locks.end()) {
            if (file->write || --found->second.readers == 0) {
                file->mount->locks.erase(found);
            }
        }
    }
    delete file;
}

Result FlushFile(FileHandle handle) {
    OpenedFile* file = Opened(handle);
    return MakeResult(file == nullptr ? err::Error_InvalidArgument : file->node->Flush());
}

Result GetFileSize(int64_t* size, FileHandle handle) {
    *size = 0;
    OpenedFile* file = Opened(handle);
    return MakeResult(file == nullptr ? err::Error_InvalidArgument : file->node->Size(size));
}

Result SetFileSize(FileHandle handle, int64_t size) {
    OpenedFile* file = Opened(handle);
    if (file == nullptr || size < 0) {
        return MakeResult(err::Error_InvalidArgument);
    }
    if ((file->mode & OpenMode_Write) == 0) {
        return MakeResult(err::Error_WriteNotPermitted);
    }
    return MakeResult(file->node->SetSize(size));
}

Result ReadFile(size_t* readSize, FileHandle handle, int64_t offset, void* buffer, size_t size) {
    *readSize = 0;
    OpenedFile* file = Opened(handle);
    if (file == nullptr || (buffer == nullptr && size != 0)) {
        return MakeResult(err::Error_InvalidArgument);
    }
    if ((file->mode & OpenMode_Read) == 0) {
        return MakeResult(err::Error_ReadNotPermitted);
    }
    int64_t length = 0;
    const Error result = file->node->Size(&length);
    if (result != err::Error_None) {
        return MakeResult(result);
    }
    if (offset < 0 || offset > length) {
        return MakeResult(err::Error_OutOfRange);
    }
    return MakeResult(file->node->Read(offset, buffer, size, readSize));
}

Result ReadFile(FileHandle handle, int64_t offset, void* buffer, size_t size) {
    size_t readSize;
    const Result result = ReadFile(&readSize, handle, offset, buffer, size);
    // This form promises the whole range.
    return result.IsSuccess() && readSize != size ? MakeResult(err::Error_OutOfRange) : result;
}

Result WriteFile(FileHandle handle, int64_t offset, const void* buffer, size_t size, const WriteOption& option) {
    OpenedFile* file = Opened(handle);
    if (file == nullptr || (buffer == nullptr && size != 0)) {
        return MakeResult(err::Error_InvalidArgument);
    }
    if ((file->mode & OpenMode_Write) == 0) {
        return MakeResult(err::Error_WriteNotPermitted);
    }
    int64_t length = 0;
    Error result = file->node->Size(&length);
    if (result != err::Error_None) {
        return MakeResult(result);
    }
    if (offset < 0 || size > static_cast<uint64_t>(INT64_MAX - offset)) {
        return MakeResult(err::Error_OutOfRange);
    }
    if (offset + static_cast<int64_t>(size) > length && (file->mode & OpenMode_AllowAppend) == 0) {
        return MakeResult(err::Error_NotAppendable);
    }
    result = file->node->Write(offset, buffer, size);
    if (result == err::Error_None && (option.flags & 1) != 0) {
        result = file->node->Flush();
    }
    return MakeResult(result);
}

Result CreateFile(const char* full, int64_t size) {
    MountPointer mount;
    std::string path;
    const Error result = Resolve(full, &mount, &path);
    if (result != err::Error_None) {
        return MakeResult(result);
    }
    if (size < 0) {
        return MakeResult(err::Error_OutOfRange);
    }
    std::lock_guard<std::mutex> lock(mount->lockMutex);
    return MakeResult(mount->CreateFile(path, size));
}

Result DeleteFile(const char* full) {
    MountPointer mount;
    std::string path;
    const Error result = Resolve(full, &mount, &path);
    if (result != err::Error_None) {
        return MakeResult(result);
    }
    std::lock_guard<std::mutex> lock(mount->lockMutex);
    return MakeResult(mount->locks.count(path) != 0 ? err::Error_TargetLocked : mount->DeleteFile(path));
}

Result CreateDirectory(const char* full) {
    MountPointer mount;
    std::string path;
    const Error result = Resolve(full, &mount, &path);
    if (result != err::Error_None) {
        return MakeResult(result);
    }
    std::lock_guard<std::mutex> lock(mount->lockMutex);
    return MakeResult(mount->CreateDirectory(path));
}

Result GetEntryType(DirectoryEntryType* type, const char* full) {
    MountPointer mount;
    std::string path;
    Error result = Resolve(full, &mount, &path);
    if (result != err::Error_None) {
        return MakeResult(result);
    }
    bool isDirectory = false;
    result = mount->EntryType(path, &isDirectory);
    if (result == err::Error_None) {
        *type = static_cast<DirectoryEntryType>(isDirectory ? 0 : DirectoryEntryType_File);
    }
    return MakeResult(result);
}

Result GetFreeSpaceSize(int64_t* size, const char* path) {
    *size = 0;
    const MountPointer mount = FindMount(path);
    return MakeResult(mount == nullptr ? err::Error_PathNotFound : mount->FreeSpace(size));
}

Result OpenDirectory(DirectoryHandle* outValue, const char* full, int mode) {
    // The game doesn't check this result, so the handle has to be safe to use after a failure.
    outValue->handle = nullptr;
    MountPointer mount;
    std::string path;
    Error result = Resolve(full, &mount, &path);
    if (result != err::Error_None) {
        return MakeResult(result);
    }
    std::vector<Entry> entries;
    result = mount->List(path, &entries);
    if (result != err::Error_None) {
        return MakeResult(result);
    }
    std::unique_ptr<OpenedDirectory> directory(new OpenedDirectory);
    for (Entry& entry : entries) {
        // Mode 1 asks for folders, 2 for files.
        if ((mode & (entry.isDirectory ? 1 : OpenDirectoryMode_File)) != 0 &&
            entry.name.size() < sizeof(DirectoryEntry::name)) {
            directory->entries.push_back(std::move(entry));
        }
    }
    outValue->handle = directory.release();
    return MakeResult(err::Error_None);
}

Result GetDirectoryEntryCount(int64_t* outValue, DirectoryHandle handle) {
    const OpenedDirectory* directory = static_cast<OpenedDirectory*>(handle.handle);
    *outValue = directory == nullptr ? 0 : static_cast<int64_t>(directory->entries.size());
    return MakeResult(directory == nullptr ? err::Error_InvalidArgument : err::Error_None);
}

Result ReadDirectory(int64_t* outValue, DirectoryEntry* entryBuffer, DirectoryHandle handle, int64_t entryBufferCount) {
    *outValue = 0;
    OpenedDirectory* directory = static_cast<OpenedDirectory*>(handle.handle);
    if (directory == nullptr || entryBufferCount < 0) {
        return MakeResult(err::Error_InvalidArgument);
    }
    while (*outValue < entryBufferCount && directory->next < directory->entries.size()) {
        const Entry& from = directory->entries[directory->next++];
        DirectoryEntry& to = entryBuffer[(*outValue)++];
        memset(&to, 0, sizeof(to));
        memcpy(to.name, from.name.c_str(), from.name.size());
        to.type = from.isDirectory ? 0 : DirectoryEntryType_File;
        to.fileSize = from.size;
    }
    return MakeResult(err::Error_None);
}

void CloseDirectory(DirectoryHandle handle) { delete static_cast<OpenedDirectory*>(handle.handle); }

}  // namespace fs
}  // namespace nn
