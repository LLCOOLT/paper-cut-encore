// Sound archives, their data managers and the sound heap: which sounds there are and where their samples are, in a
// group file that the game loaded or in the archive's own file.

#include "atk_internal.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <mutex>
#include <new>
#include <set>
#include <string>
#include <unordered_map>

#include "nn/fs/fs_File.h"

namespace {

using pce::snd::Block;
using pce::snd::Source;

const int OPEN_READ = 1;

struct Archive {
    bool isOpen = false;
    nn::fs::FileHandle file = {};
    bool hasFile = false;
    uint64_t fileSize = 0;
    const uint8_t* memory = nullptr;
    std::string directory;  // of the external files, with its separator
    Source info;            // the INFO block
    uint64_t fileBody = 0;  // the body of the FILE block, from the archive's start
    Block infoBlock, stringBlock;
    std::unordered_map<std::string, uint32_t> ids;
    std::unordered_map<uint32_t, std::string> labels;
    std::unordered_map<uint32_t, std::string> paths;  // external paths handed out by detail_ReadFileInfo
    // The wave sound files read so far (small ones: they only say which wave a sound plays). The loading thread's.
    struct Kept {
        uint8_t* data;
        uint32_t size;
    };
    std::unordered_map<uint32_t, Kept> soundFiles;
};

// Held while the loading thread reads an archive, so that it does not go away meanwhile.
std::mutex s_ReadMutex;

Archive* Get(const nn::atk::SoundArchive* archive) { return static_cast<Archive*>(archive->pad_08); }

Archive* Make(nn::atk::SoundArchive* archive) {
    if (archive->pad_08 == nullptr) {
        archive->pad_08 = new Archive();
    }
    return Get(archive);
}

void Release(nn::atk::SoundArchive* archive) {
    Archive* a = Get(archive);
    if (a != nullptr) {
        std::lock_guard<std::mutex> lock(s_ReadMutex);
        if (a->hasFile) {
            nn::fs::CloseFile(a->file);
        }
        for (auto& kept : a->soundFiles) {
            free(kept.second.data);
        }
        delete a;
        archive->pad_08 = nullptr;
    }
}

bool ReadFromHandle(void* context, uint64_t offset, void* out, size_t size) {
    nn::fs::FileHandle handle = *static_cast<nn::fs::FileHandle*>(context);
    return nn::fs::ReadFile(handle, static_cast<int64_t>(offset), out, size).IsSuccess();
}

Source FileSource(nn::fs::FileHandle* handle, uint64_t size) {
    Source s;
    s.read = ReadFromHandle;
    s.context = handle;
    s.size = size;
    return s;
}

// The whole archive, wherever it is.
Source Whole(Archive* a) {
    if (a->memory != nullptr) {
        return Source::Memory(a->memory, a->fileSize);
    }
    return a->hasFile ? FileSource(&a->file, a->fileSize) : Source();
}

struct DataState {
    const nn::atk::SoundArchive* archive = nullptr;
    struct File {
        const uint8_t* data;
        uint32_t size;
        const void* group;
    };
    std::unordered_multimap<uint32_t, File> files;
    std::set<uint32_t> loaded;
};

DataState* Get(const nn::atk::SoundDataManager* manager) { return static_cast<DataState*>(manager->SoundDataManagerBase::pad_00[0]); }

// The wave a sound plays, from the group files in memory. A sound file counts only if its waves are in the same group:
// one of the game's group files is left over from an older archive, whose file numbers mean something else.
bool FindWaveInGroups(Archive* a, const nn::atk::SoundDataManager* manager, const pce::snd::SoundEntry& entry,
                      pce::snd::WaveData* wave) {
    if (manager == nullptr || Get(manager) == nullptr) {
        return false;
    }
    const auto& files = Get(manager)->files;
    auto sounds = files.equal_range(entry.fileId);
    for (auto s = sounds.first; s != sounds.second; ++s) {
        uint32_t archiveId, waveIndex, archiveFile;
        if (!pce::snd::ReadWaveSound(Source::Memory(s->second.data, s->second.size), entry.waveIndex, &archiveId,
                                     &waveIndex) ||
            !pce::snd::ReadWaveArchiveFileId(a->info, archiveId, &archiveFile)) {
            continue;
        }
        auto waves = files.equal_range(archiveFile);
        for (auto w = waves.first; w != waves.second; ++w) {
            Source bytes;
            if (w->second.group == s->second.group &&
                pce::snd::FindWaveInArchive(Source::Memory(w->second.data, w->second.size), waveIndex, &bytes) &&
                pce::snd::ReadWaveData(bytes.memory + bytes.base, bytes.size, wave)) {
                return true;
            }
        }
    }
    return false;
}

// The place of an internal file in the archive; empty when only a group file has it.
Source ArchiveFile(Archive* a, uint32_t fileId) {
    pce::snd::FileEntry file;
    if (!pce::snd::ReadFileEntry(a->info, fileId, &file) || !file.inArchive) {
        return Source();
    }
    return Whole(a).Sub(a->fileBody + file.offset, file.size);
}

const uint32_t SOUND_FILE_MAX = 0x400000;
const uint64_t WAVE_MAX = 0x8000000;

// A wave sound file of the archive, kept in memory from the first use on.
Source SoundFile(Archive* a, uint32_t fileId) {
    auto found = a->soundFiles.find(fileId);
    if (found != a->soundFiles.end()) {
        return Source::Memory(found->second.data, found->second.size);
    }
    Source file = ArchiveFile(a, fileId);
    if (file.Empty() || file.size > SOUND_FILE_MAX) {
        return Source();
    }
    uint8_t* data = static_cast<uint8_t*>(malloc(file.size));
    if (data == nullptr || !file.Read(0, data, file.size)) {
        free(data);
        return Source();
    }
    a->soundFiles[fileId] = {data, static_cast<uint32_t>(file.size)};
    return Source::Memory(data, file.size);
}

bool ReadEntry(const nn::atk::SoundArchive* archive, uint32_t id, pce::snd::SoundEntry* entry) {
    Archive* a = Get(archive);
    return a != nullptr && a->isOpen && pce::snd::ReadSoundEntry(a->info, id, entry);
}

// The hook changes parameters only while it is enabled.
nn::atk::detail::SoundArchiveParametersHook* Hook(const nn::atk::SoundArchive* archive) {
    nn::atk::detail::SoundArchiveParametersHook* hook = archive->m_ParametersHook;
    return hook != nullptr && hook->m_IsEnabled ? hook : nullptr;
}

}  // namespace

namespace pce {
namespace snd {

bool ReadSound(const nn::atk::SoundArchive* archive, uint32_t id, SoundEntry* entry) {
    return archive != nullptr && ReadEntry(archive, id, entry);
}

bool FindLoadedWave(const nn::atk::SoundArchive* archive, const nn::atk::SoundDataManager* data,
                    const SoundEntry& entry, WaveData* wave) {
    return FindWaveInGroups(Get(archive), data, entry, wave);
}

bool GetStreamPath(const nn::atk::SoundArchive* archive, const SoundEntry& entry, std::string* path) {
    Archive* a = Get(archive);
    FileEntry file;
    if (!ReadFileEntry(a->info, entry.fileId, &file) || !file.external) {
        return false;
    }
    *path = a->directory + file.path;
    return true;
}

int GetPlayerLimit(const nn::atk::SoundArchive* archive, uint32_t playerId) {
    uint32_t limit;
    return ReadPlayerLimit(Get(archive)->info, playerId, &limit) && limit < 0x10000 ? static_cast<int>(limit) : 0x10000;
}

LoadedWave* LoadWave(const nn::atk::SoundArchive* archive, const SoundEntry& entry,
                     LoadedWave* (*find)(uint64_t key)) {
    std::lock_guard<std::mutex> lock(s_ReadMutex);
    Archive* a = Get(archive);
    if (a == nullptr || !a->isOpen) {
        return nullptr;
    }
    uint32_t archiveId, waveIndex, archiveFile;
    Source bytes;
    if (!ReadWaveSound(SoundFile(a, entry.fileId), entry.waveIndex, &archiveId, &waveIndex) ||
        !ReadWaveArchiveFileId(a->info, archiveId, &archiveFile) ||
        !FindWaveInArchive(ArchiveFile(a, archiveFile), waveIndex, &bytes) || bytes.size > WAVE_MAX) {
        return nullptr;
    }
    // The place in the file names the wave.
    uint64_t key = reinterpret_cast<uintptr_t>(a) * 31 + bytes.base;
    if (LoadedWave* known = find(key)) {
        return known;
    }
    LoadedWave* wave = static_cast<LoadedWave*>(malloc(sizeof(LoadedWave)));
    uint8_t* data = static_cast<uint8_t*>(malloc(bytes.size));
    WaveData read;
    if (wave == nullptr || data == nullptr || !bytes.Read(0, data, bytes.size) ||
        !ReadWaveData(data, bytes.size, &read)) {
        free(wave);
        free(data);
        return nullptr;
    }
    *wave = {data, bytes.size, read, key, 1, 0};
    return wave;
}

}  // namespace snd
}  // namespace pce

namespace nn {
namespace atk {

// ---- SoundArchive ----

SoundArchive::~SoundArchive() { Release(this); }
void SoundArchive::Slot2() {}
void SoundArchive::Slot3() {}
void SoundArchive::FileAccessBegin() {}
void SoundArchive::FileAccessEnd() {}
bool SoundArchive::IsAvailable() const { return Get(this) != nullptr && Get(this)->isOpen; }
void SoundArchive::Slot7() {}
void SoundArchive::Slot8() {}

SoundArchive::ItemId SoundArchive::GetItemId(const char* label) const {
    Archive* a = Get(this);
    if (a == nullptr || label == nullptr) {
        return InvalidId;
    }
    auto found = a->ids.find(label);
    return found != a->ids.end() ? found->second : InvalidId;
}

const char* SoundArchive::GetItemLabel(ItemId id) const {
    Archive* a = Get(this);
    if (a == nullptr) {
        return nullptr;
    }
    auto found = a->labels.find(id);
    return found != a->labels.end() ? found->second.c_str() : nullptr;
}

uint32_t SoundArchive::GetItemFileId(ItemId id) const {
    Archive* a = Get(this);
    if (a == nullptr) {
        return InvalidId;
    }
    pce::snd::SoundEntry entry;
    if (ReadEntry(this, id, &entry)) {
        return entry.fileId;
    }
    uint32_t fileId;
    if (id >> 24 == 5 && pce::snd::ReadWaveArchiveFileId(a->info, id, &fileId)) {
        return fileId;
    }
    return InvalidId;
}

bool SoundArchive::detail_ReadFileInfo(uint32_t fileId, FileInfo* info) const {
    Archive* a = Get(this);
    pce::snd::FileEntry file;
    if (a == nullptr || !pce::snd::ReadFileEntry(a->info, fileId, &file)) {
        return false;
    }
    if (file.external) {
        // For an external file the "address" is its path.
        std::string& path = a->paths[fileId];
        path = file.path;
        info->fileSize = 0xffffffffffffffff;
        info->address = path.c_str();
    } else {
        info->fileSize = file.size;
        info->address = file.inArchive && a->memory != nullptr ? a->memory + a->fileBody + file.offset : nullptr;
    }
    return true;
}

int32_t SoundArchive::GetSoundType(ItemId id) const {
    pce::snd::SoundEntry entry;
    return ReadEntry(this, id, &entry) ? entry.kind : SoundType_Invalid;
}

bool SoundArchive::ReadSoundInfo(SoundInfo* info, ItemId id) const {
    memset(info, 0, sizeof(*info));
    pce::snd::SoundEntry entry;
    return ReadEntry(this, id, &entry);
}

bool SoundArchive::ReadSound3DInfo(Sound3DInfo* info, ItemId id) const {
    info->flags = 0;
    info->decayRatio = 1.0f;
    info->decayCurve = 1;
    info->dopplerFactor = 0;
    if (Hook(this) != nullptr && Hook(this)->ReadSound3DInfo(GetItemLabel(id), info)) {
        return true;
    }
    pce::snd::SoundEntry entry;
    if (!ReadEntry(this, id, &entry) || !entry.has3d) {
        return false;
    }
    info->flags = entry.flags3d;
    info->decayRatio = entry.decayRatio;
    info->decayCurve = entry.decayCurve;
    info->dopplerFactor = entry.dopplerFactor;
    return true;
}

bool SoundArchive::ReadSoundUserParam(uint32_t* value, ItemId id, int index) const {
    pce::snd::SoundEntry entry;
    // Only the first user parameter is read (the game asks for no other).
    if (index != 0 || !ReadEntry(this, id, &entry) || !entry.hasUserParam) {
        return false;
    }
    *value = entry.userParam;
    return true;
}

bool SoundArchive::ReadStreamSoundInfo(StreamSoundInfo* /*info*/, ItemId /*id*/) const {
    // Only asked for with a hardware decoder, which this game does not use: the caller's defaults stay.
    return false;
}

uint32_t detail::SoundArchiveFile::FileHeader::GetHeaderSize() const {
    uint32_t size;
    memcpy(&size, pad_00, 4);
    return size;
}
uint32_t detail::SoundArchiveFile::FileHeader::GetStringBlockSize() const {
    uint32_t size;
    memcpy(&size, pad_00 + 4, 4);
    return size;
}

// ---- FsSoundArchive: the game reads the INFO and STRG blocks into its own buffers. ----

FsSoundArchive::FsSoundArchive() : m_IsUserFile(false) {
    pad_08 = nullptr;
    m_ParametersHook = nullptr;
    memset(m_FileHeader.pad_00, 0, sizeof(m_FileHeader.pad_00));
}

FsSoundArchive::~FsSoundArchive() {}

bool FsSoundArchive::Open(const char* path) {
    Close();
    Archive* a = Make(this);
    int64_t size = 0;
    if (nn::fs::OpenFile(&a->file, path, OPEN_READ).IsFailure()) {
        return false;
    }
    a->hasFile = true;
    Block file;
    if (nn::fs::GetFileSize(&size, a->file).IsFailure()) {
        return false;
    }
    a->fileSize = static_cast<uint64_t>(size);
    Source whole = Whole(a);
    if (!pce::snd::FindBlock(whole, "FSAR", 0x2001, &a->infoBlock) ||
        !pce::snd::FindBlock(whole, "FSAR", 0x2000, &a->stringBlock) ||
        !pce::snd::FindBlock(whole, "FSAR", 0x2002, &file) || a->infoBlock.size > a->fileSize ||
        a->stringBlock.size > a->fileSize) {
        a->infoBlock = Block();
        a->stringBlock = Block();
        return false;
    }
    a->fileBody = file.offset + 8ull;
    a->directory = path;
    a->directory.erase(a->directory.find_last_of("/:") + 1);
    memcpy(m_FileHeader.pad_00, &a->infoBlock.size, 4);
    memcpy(m_FileHeader.pad_00 + 4, &a->stringBlock.size, 4);
    return true;
}

void FsSoundArchive::Close() {
    Release(this);
    memset(m_FileHeader.pad_00, 0, sizeof(m_FileHeader.pad_00));
}

bool FsSoundArchive::LoadHeader(void* buffer, size_t size) {
    Archive* a = Get(this);
    if (a == nullptr || a->infoBlock.size == 0 || size < a->infoBlock.size ||
        !Whole(a).Read(a->infoBlock.offset, buffer, a->infoBlock.size)) {
        return false;
    }
    a->info = Source::Memory(buffer, a->infoBlock.size);
    a->isOpen = true;
    return true;
}

bool FsSoundArchive::LoadLabelStringData(void* buffer, size_t size) {
    Archive* a = Get(this);
    if (a == nullptr || a->stringBlock.size == 0 || size < a->stringBlock.size ||
        !Whole(a).Read(a->stringBlock.offset, buffer, a->stringBlock.size)) {
        return false;
    }
    return pce::snd::ReadLabels(Source::Memory(buffer, a->stringBlock.size), &a->ids, &a->labels);
}

// ---- MemorySoundArchive ----

MemorySoundArchive::MemorySoundArchive() {
    pad_08 = nullptr;
    m_ParametersHook = nullptr;
}

MemorySoundArchive::~MemorySoundArchive() {}

bool MemorySoundArchive::Initialize(const void* data) {
    Release(this);
    Archive* a = Make(this);
    if (data == nullptr) {
        return false;
    }
    // The size is in the header; nothing else says how much there is.
    uint32_t size = 0;
    memcpy(&size, static_cast<const uint8_t*>(data) + 12, 4);
    a->memory = static_cast<const uint8_t*>(data);
    a->fileSize = size;
    Source whole = Whole(a);
    Block file;
    if (!pce::snd::FindBlock(whole, "FSAR", 0x2001, &a->infoBlock) ||
        !pce::snd::FindBlock(whole, "FSAR", 0x2000, &a->stringBlock) ||
        !pce::snd::FindBlock(whole, "FSAR", 0x2002, &file)) {
        return false;
    }
    a->fileBody = file.offset + 8ull;
    a->info = whole.Sub(a->infoBlock.offset, a->infoBlock.size);
    pce::snd::ReadLabels(whole.Sub(a->stringBlock.offset, a->stringBlock.size), &a->ids, &a->labels);
    a->isOpen = true;
    return true;
}

void MemorySoundArchive::Finalize() { Release(this); }

void MemorySoundArchive::SetExternalFileRoot(const char* root) {
    Archive* a = Make(this);
    a->directory = root;
    if (!a->directory.empty() && a->directory.back() != '/') {
        a->directory += '/';
    }
}

// ---- SoundDataManager ----

SoundDataManager::SoundDataManager() {
    for (void*& pad : SoundDataManagerBase::pad_00) {
        pad = nullptr;
    }
}

SoundDataManager::~SoundDataManager() { Finalize(); }

size_t SoundDataManager::GetRequiredMemSize(const SoundArchive* /*archive*/) const { return 0x100; }

bool SoundDataManager::Initialize(const SoundArchive* archive, void* /*buffer*/, size_t /*size*/) {
    Finalize();
    DataState* state = new DataState();
    state->archive = archive;
    SoundDataManagerBase::pad_00[0] = state;
    return true;
}

void SoundDataManager::Finalize() {
    delete Get(this);
    SoundDataManagerBase::pad_00[0] = nullptr;
}

bool SoundDataManager::SetFileAddressInGroupFile(const void* data, size_t size) {
    std::vector<pce::snd::GroupItem> items;
    if (Get(this) == nullptr || !pce::snd::ReadGroup(Source::Memory(data, size), &items)) {
        return false;
    }
    pce::snd::SoundLock lock;
    for (const pce::snd::GroupItem& item : items) {
        Get(this)->files.insert({item.fileId, {static_cast<const uint8_t*>(data) + item.offset, item.size, data}});
    }
    return true;
}

// The game gives a whole container of group files at once here, and frees its memory next.
void SoundDataManager::ClearFileAddressInGroupFile(const void* data, size_t size) {
    if (Get(this) == nullptr) {
        return;
    }
    pce::snd::SoundLock lock;
    const uint8_t* begin = static_cast<const uint8_t*>(data);
    for (auto it = Get(this)->files.begin(); it != Get(this)->files.end();) {
        const uint8_t* group = static_cast<const uint8_t*>(it->second.group);
        it = group >= begin && group < begin + size ? Get(this)->files.erase(it) : std::next(it);
    }
    pce::snd::StopSoundsIn(data, size);
}

// Loading moves no samples here: a wave that no group file holds is read when it is played. It is only remembered.
bool SoundArchiveLoader::IsDataLoaded(SoundArchive::ItemId id, uint32_t /*flags*/) const {
    const SoundDataManager* manager = static_cast<const SoundDataManager*>(this);
    return Get(manager) != nullptr && Get(manager)->loaded.count(id) != 0;
}

bool SoundArchiveLoader::LoadData(SoundArchive::ItemId id, SoundHeap* /*heap*/, uint32_t /*flags*/, size_t /*size*/) {
    SoundDataManager* manager = static_cast<SoundDataManager*>(this);
    if (Get(manager) == nullptr) {
        return false;
    }
    Get(manager)->loaded.insert(id);
    return true;
}

// ---- SoundHeap: nothing is stored in it, so it stays empty; only its levels are counted. ----

namespace {
struct HeapState {
    size_t size;
    int32_t level;
};
HeapState* State(SoundHeap* heap) { return reinterpret_cast<HeapState*>(heap->pad_30); }
}  // namespace

SoundHeap::SoundHeap() {
    nn::os::InitializeMutex(&m_Mutex, true, 0);
    m_FrameHeap.m_Handle = nullptr;
    memset(pad_30, 0, sizeof(pad_30));
}

SoundHeap::~SoundHeap() {
    Destroy();
    nn::os::FinalizeMutex(&m_Mutex);
}

bool SoundHeap::Create(void* buffer, size_t size) {
    m_FrameHeap.m_Handle = buffer;
    State(this)->size = size;
    State(this)->level = 0;
    return buffer != nullptr;
}

void SoundHeap::Destroy() {
    m_FrameHeap.m_Handle = nullptr;
    State(this)->size = 0;
}

int32_t SoundHeap::SaveState() { return m_FrameHeap.m_Handle != nullptr ? ++State(this)->level : -1; }

void SoundHeap::LoadState(int32_t level) {
    if (level >= 0 && level <= State(this)->level) {
        State(this)->level = level > 0 ? level - 1 : 0;
    }
}

size_t detail::FrameHeap::GetSize() const {
    // Only reached through a SoundHeap, whose state follows.
    const SoundHeap* heap =
        reinterpret_cast<const SoundHeap*>(reinterpret_cast<const uint8_t*>(this) - offsetof(SoundHeap, m_FrameHeap));
    return State(const_cast<SoundHeap*>(heap))->size;
}

size_t detail::FrameHeap::GetFreeSize() const { return GetSize(); }

}  // namespace atk
}  // namespace nn
