// Texture packs: pictures in the place of the game's, by the name of the texture.
//
//   mods/NAME/textures/TEXTURE.png          every texture of that name; also in folders below, called as you like
//   mods/NAME/textures/FILE/TEXTURE.png     only the one in that texture file, when the file has such a name
//   textures/...                            the same in the save folder, for pictures that are no mod's; the mods come first. Each
//                                           folder and each .zip in it is a texture pack with its own switch (packs.h)
//
// A picture may be larger than the game's. .dds files are used as they are, .png files get their smaller sizes here.
// While the game runs, the folders are looked at every two seconds: a picture that was added or changed is put into the
// textures that are loaded, and where one was taken away the game's own is back.
#include <stdio.h>
#include <string.h>

#include <algorithm>
#include <atomic>
#include <chrono>
#include <functional>
#include <list>
#include <map>
#include <memory>
#include <mutex>
#include <new>
#include <set>
#include <string>
#include <thread>
#include <vector>

#include "../../host/src/vulkan/tiling.h"
#include "../../sdk/src/g3d/binary_file.h"
#include "../framework/kit.h"
#include "nn/fs/fs_Directory.h"
#include "nn/fs/fs_File.h"
#include "../framework/package.h"
#include "../framework/settings.h"
#include "../shared/desktop.h"
#include "../shared/shared.h"
#include "../wardrobe/png.h"
#include "gfx/manager.h"
#include "hd/remake_tex.h"
#include "loaded_textures.h"
#include "mods.h"
#include "nn/gfx/gfx_CommandBuffer.h"
#include "nn/gfx/gfx_Texture.h"
#include "packs.h"
#include "../paper_cut/comfort_setting.h"
#include "pictures.h"
#include "port/bindings.h"
#include "port/labs.h"
#include "port/settings.h"
#include "port/tr.h"
#include "port/texture_pack_memory.h"
#include "pouch/pouch.h"

bool pce_IsTextureReplaced(const nn::gfx::ResTexture* texture);

namespace pce {
namespace mods {
namespace {

namespace stdfs = std::filesystem;

const size_t PAGE = 0x1000;  // the graphics memory begins and ends on one
const int FRAMES_KEPT = 8;   // the graphics card may still be drawing with a texture that is gone

/** The memory of one replaced texture. */
struct Memory {
    const nn::gfx::ResTextureFile* file;
    const nn::gfx::ResTexture* texture;
    nn::gfx::MemoryPool pool;
    u8* bytes;
    size_t size = 0;
    int framesLeft = -1;  // counted once the file is gone, or the texture has a newer picture

    ~Memory() {
        pool.Finalize(gfx::g_Manager->getDevice());
        ::operator delete[](bytes, std::align_val_t(PAGE));
    }
};
std::mutex s_Mutex;
std::list<Memory> s_Memory;
std::map<const nn::gfx::ResTexture*, stdfs::path> s_Shown;  // the mod's picture that a loaded texture has (s_Mutex)

std::string ToSmall(std::string text) {
    std::transform(text.begin(), text.end(), text.begin(), [](char c) { return c >= 'A' && c <= 'Z' ? static_cast<char>(c + 32) : c; });
    return text;
}

/** Whether one of the game's characters has a file of this name, in small letters. */
bool IsCharacterFile(const std::string& name) {
    static std::mutex s_NamesMutex;
    static std::set<std::string> s_Names;
    std::lock_guard<std::mutex> lock(s_NamesMutex);
    if (s_Names.empty()) {
        const std::string ENDING = ".bfres.zst", ROOT = "contents:/character/";
        const auto read = [](const std::string& path, int mode, const std::function<void(const std::string&)>& found) {
            nn::fs::DirectoryHandle folder = {};
            if (nn::fs::OpenDirectory(&folder, path.c_str(), mode).IsSuccess()) {
                nn::fs::DirectoryEntry entry;
                s64 count = 0;
                while (nn::fs::ReadDirectory(&count, &entry, folder, 1).IsSuccess() && count > 0) {
                    found(entry.name);
                }
                nn::fs::CloseDirectory(folder);
            }
        };
        const int OPEN_DIRECTORIES = 1;
        read(ROOT, OPEN_DIRECTORIES, [&](const std::string& kind) {
            read(ROOT + kind + "/", nn::fs::OpenDirectoryMode_File, [&](const std::string& file) {
                if (file.size() > ENDING.size() && file.compare(file.size() - ENDING.size(), ENDING.size(), ENDING) == 0) {
                    s_Names.insert(ToSmall(file.substr(0, file.size() - ENDING.size())));
                }
            });
        });
    }
    return s_Names.count(name) != 0;
}

/**
 * The pictures of all mods, by "texture" and by "folder/texture" in small letters. Those in a folder for one character are only by
 * the second: nearly all characters have a texture "Head.001".
 */
typedef std::map<std::string, stdfs::path> Pictures;

Pictures FindPictures(bool isTold) {
    Pictures pictures;
    const auto add = [&](const stdfs::path& folder, const std::string& name, bool isFlat = false) {
        int count = 0;
        std::error_code error;
        for (stdfs::recursive_directory_iterator it(folder, error); !error && it != stdfs::recursive_directory_iterator(); it.increment(error)) {
            if (isFlat) {
                it.disable_recursion_pending();
            }
            if (IsPicture(it->path())) {
                // The upper mod comes first and stays.
                const std::string texture = ToSmall(it->path().stem().u8string());
                const std::string parent = ToSmall(it->path().parent_path().filename().u8string());
                const bool isNew = pictures.emplace(parent + "/" + texture, it->path()).second;
                if (it->path().parent_path() == folder || !IsCharacterFile(parent)) {
                    pictures.emplace(texture, it->path());
                }
                count += isNew;
            }
        }
        if (isTold && count != 0) {
            fprintf(stderr, "[mods] %s: %d pictures\n", name.c_str(), count);
        }
    };
    for (const Mod& mod : GetMods()) {
        if (AreModsUsed() && mod.isOn) {
            add(mod.folder / "textures", mod.name);
        }
    }
    for (const Pack& pack : ReadPacks()) {
        if (pack.isOn && pack.problem.empty()) {
            add(pack.folder, pack.name.empty() ? "the textures folder" : pack.name, pack.id.empty());
        }
    }
    return pictures;
}

/** Never destroyed: threads that load files may ask until the very end. */
struct State {
    std::mutex mutex;
    std::shared_ptr<const Pictures> pictures = std::make_shared<const Pictures>(FindPictures(true));
    std::set<nn::gfx::ResTextureFile*> files;  // the texture files that the game has loaded
};
State& GetState() {
    static State* s_State = new State;
    return *s_State;
}

std::shared_ptr<const Pictures> GetPictures() {
    std::lock_guard<std::mutex> lock(GetState().mutex);
    return GetState().pictures;
}

/** The name of a texture file, which can be the folder of its pictures. */
std::string GetName(const nn::gfx::ResTextureFile* file) {
    const auto* header = reinterpret_cast<const g3d::BinaryFileHeader*>(file);
    return header->nameOffset != 0 ? reinterpret_cast<const char*>(file) + header->nameOffset : "";
}

/** The picture for a texture, or null. */
const stdfs::path* FindPicture(const Pictures& pictures, const std::string& file, const std::string& texture) {
    auto found = pictures.find(ToSmall(file) + "/" + ToSmall(texture));
    found = found != pictures.end() ? found : pictures.find(ToSmall(texture));
    return found != pictures.end() ? &found->second : nullptr;
}

/**
 * How much all pictures together may take with each choice of "Texture pack memory", from Low to Maximum. A picture that would
 * go beyond it is shown smaller. What the game doesn't use any more is let go with the game's own texture, so there is room
 * again in the next room.
 */
const size_t MEGABYTE = 1024 * 1024;
const size_t BUDGETS[] = {256 * MEGABYTE, 768 * MEGABYTE, 2048 * MEGABYTE, 6144 * MEGABYTE};
const u32 SMALLEST = 256;  // none is made smaller than this for the sake of memory

size_t GetRoomLeft() {
    const int level = std::min(std::max(portTexturePackLevel(), 1), 4);
    std::lock_guard<std::mutex> lock(s_Mutex);
    size_t used = 0;
    for (const Memory& memory : s_Memory) {
        used += memory.size;
    }
    return BUDGETS[level - 1] > used ? BUDGETS[level - 1] - used : 0;
}

size_t GetSize(const Picture& picture) {
    size_t size = 0;
    for (const auto& level : picture.levels) {
        size += level.size();
    }
    return size;
}

/**
 * Leaves out the largest sizes of a picture that is larger than the player wants. A picture without smaller sizes stays as
 * it is: a compressed one can't be made smaller here.
 */
void Shrink(Picture* picture) {
    const size_t room = GetRoomLeft();
    const unsigned largest = portTexturePackLargest();  // Paper Cut's "Texture pack memory"; 0: no limit
    const u32 limit = largest != 0 ? largest : 0xffffffff;
    while (picture->levels.size() > 1 && (std::max(picture->width, picture->height) > limit ||
                                             (GetSize(*picture) > room && std::max(picture->width, picture->height) > SMALLEST))) {
        picture->levels.erase(picture->levels.begin());
        picture->width = std::max(picture->width / 2, 1u);
        picture->height = std::max(picture->height / 2, 1u);
    }
}

/** The parts of a texture in a file that the game's header keeps to itself. */
struct TextureParts {
    struct Pool {
        u8 reserved00[0x10];
        void* memory;
        u8 reserved18[0x28 - 0x18];
        nn::gfx::MemoryPool* pool;
        u32 offset;
    };
    u8 flags;
    u8 dimensions;
    u8 reserved02[0x10 - 0x02];
    nn::gfx::TextureInfo info;
    u32 size;
    u8 reserved54[0x58 - 0x54];
    u8 channels[4];
    u8 dimension;
    u8 reserved5d[0x68 - 0x5d];
    const Pool* pool;
    u8* const* levels;
};
static_assert(offsetof(TextureParts, channels) == 0x58 && offsetof(TextureParts, levels) == 0x70, "as nn::gfx::ResTexture");

vk::TileLayout GetLayout(const Picture& picture) {
    vk::TextureShape shape;
    shape.width = picture.width;
    shape.height = picture.height;
    shape.levels = static_cast<uint32_t>(picture.levels.size());
    shape.blockWidth = shape.blockHeight = picture.blockSize;
    shape.blockBytes = picture.blockBytes;
    shape.layers = static_cast<uint32_t>(1 + picture.moreLayers.size());
    return vk::ComputeTileLayout(shape);
}

void TileTo(const Picture& picture, const vk::TileLayout& layout, u8* bytes) {
    for (size_t layer = 0; layer < 1 + picture.moreLayers.size(); layer++) {
        const auto& levels = layer == 0 ? picture.levels : picture.moreLayers[layer - 1];
        for (size_t i = 0; i < levels.size(); i++) {
            vk::Tile(layout.levels[i], picture.blockBytes, levels[i].data(), bytes + layer * layout.layerStride + layout.levels[i].offset);
        }
    }
}

/** The picture in the memory layout of the console, which the graphics code expects of every texture. */
u8* Tile(const Picture& picture, size_t* size) {
    const vk::TileLayout layout = GetLayout(picture);
    *size = (layout.size + PAGE - 1) / PAGE * PAGE;
    if (picture.tiled != nullptr && picture.tiled->size() == layout.size) {
        u8* const bytes = new (std::align_val_t(PAGE)) u8[*size];
        memcpy(bytes, picture.tiled->data(), layout.size);
        memset(bytes + layout.size, 0, *size - layout.size);
        return bytes;
    }
    u8* const bytes = new (std::align_val_t(PAGE)) u8[*size]();
    TileTo(picture, layout, bytes);
    return bytes;
}

void Put(nn::gfx::ResTextureFile* file, nn::gfx::ResTexture* texture, const Picture& picture);

/** Without the signs that no file's name can have. */
std::string ToFileName(std::string text) {
    for (char& c : text) {
        c = strchr("<>:\"/\\|?*", c) != nullptr ? '_' : c;
    }
    return text;
}

int CountLayers(const nn::gfx::ResTexture& texture) { return std::max<int>(reinterpret_cast<const TextureParts&>(texture).info.GetArrayLength(), 1); }

/** The file with one layer of a texture, beside the one that was found. */
stdfs::path GetLayerPath(const stdfs::path& found, int layer) {
    const std::string first = found.stem().u8string();
    return found.parent_path() / stdfs::u8path(first.substr(0, first.rfind('.')) + "." + std::to_string(layer) + found.extension().u8string());
}

/** As FindPicture. A texture with several layers has a file for each, "TEXTURE.0.png" and so on: the first that is there. */
const stdfs::path* FindPictureFor(const Pictures& pictures, const std::string& file, const nn::gfx::ResTexture& texture) {
    const int count = CountLayers(texture);
    if (count == 1) {
        return FindPicture(pictures, file, texture.GetName());
    }
    const stdfs::path* found = nullptr;
    for (int i = 0; found == nullptr && i < count; i++) {
        found = FindPicture(pictures, file, std::string(texture.GetName()) + "." + std::to_string(i));
    }
    return found;
}

/** The layers of a texture: those that have a file in the mod, and the game's own for the others. */
bool ReadLayers(const nn::gfx::ResTexture& texture, const stdfs::path& found, Picture* all) {
    for (int i = 0; i < CountLayers(texture); i++) {
        std::vector<u8> pixels;
        int width = 0, height = 0;
        if (!ReadTexture(texture, &pixels, &width, &height, i)) {
            fprintf(stderr, "[mods] %s: the game's texture is of a kind that can't be read here\n", found.u8string().c_str());
            return false;
        }
        const stdfs::path path = GetLayerPath(found, i);
        std::error_code error;
        Picture own;
        if (stdfs::exists(path, error) && ReadPicture(path, &own)) {
            // (all layers of a texture have one size and one format)
            if (own.channels != rtex::kR8G8B8A8 || own.width != static_cast<u32>(width) || own.height != static_cast<u32>(height)) {
                fprintf(stderr, "[mods] %s: a layer has to be a .png of %d by %d\n", path.u8string().c_str(), width, height);
                return false;
            }
            pixels = std::move(own.levels[0]);
        }
        Picture layer = MakePlainPicture(std::move(pixels), width, height, texture);
        if (i == 0) {
            *all = std::move(layer);
        } else {
            all->moreLayers.push_back(std::move(layer.levels));
        }
    }
    return true;
}

void Replace(nn::gfx::ResTextureFile* file, nn::gfx::ResTexture* texture, const stdfs::path& path) {
    const TextureParts& parts = *reinterpret_cast<const TextureParts*>(texture);
    if (CountLayers(*texture) > 1) {
        Picture picture;
        if (parts.info.GetDepth() <= 1 && ReadLayers(*texture, path, &picture)) {
            Put(file, texture, picture);
            std::lock_guard<std::mutex> lock(s_Mutex);
            s_Shown[texture] = path;
        }
        return;
    }
    // One with depth is a table of colours, no picture.
    if (parts.info.GetDepth() > 1 || parts.dimension != nn::gfx::ImageDimension_2d) {
        fprintf(stderr, "[mods] %s: this texture of the game isn't a single picture\n", path.u8string().c_str());
        return;
    }
    Picture picture;
    if (!ReadPacked(path, &picture) && !ReadPicture(path, &picture)) {
        return;
    }
    Shrink(&picture);
    Put(file, texture, picture);
    std::lock_guard<std::mutex> lock(s_Mutex);
    s_Shown[texture] = path;
}

/** The picture in the place of a texture's own. */
void Put(nn::gfx::ResTextureFile* file, nn::gfx::ResTexture* texture, const Picture& picture) {
    TextureParts& parts = *reinterpret_cast<TextureParts*>(texture);
    nn::gfx::Device* device = gfx::g_Manager->getDevice();
    size_t size = 0;
    Memory* memory;
    {
        std::lock_guard<std::mutex> lock(s_Mutex);
        for (Memory& older : s_Memory) {
            if (older.texture == texture && older.framesLeft < 0) {
                older.framesLeft = FRAMES_KEPT;
            }
        }
        s_Memory.emplace_back();
        memory = &s_Memory.back();
        memory->file = file;
        memory->texture = texture;
        memory->bytes = Tile(picture, &size);
        memory->size = size;
        nn::gfx::MemoryPoolInfo poolInfo = {};
        poolInfo.SetMemoryPoolProperty(nn::gfx::MemoryPoolProperty_CpuInvisible | nn::gfx::MemoryPoolProperty_GpuCached);
        poolInfo.SetPoolMemory(memory->bytes, size);
        memory->pool.Initialize(device, poolInfo);
    }
    // How the numbers are read, with the curve of colours or without, stays as the game has it for this texture. Only the
    // formats with that curve know the number, so the others are read plainly.
    const u32 UNORM = 1, SRGB = 6, BC4 = 0x1d, BC5 = 0x1e;
    const bool isColour = (parts.info.GetImageFormat() & 0xff) == SRGB && picture.channels != BC4 && picture.channels != BC5;
    nn::gfx::TextureInfo info = parts.info;
    *reinterpret_cast<u8*>(&info) &= ~1;  // the layout in memory is the usual one for the size, not the file's
    info.SetWidth(static_cast<s32>(picture.width));
    info.SetHeight(static_cast<s32>(picture.height));
    info.SetMipCount(static_cast<s32>(picture.levels.size()));
    info.SetImageFormat(static_cast<nn::gfx::ImageFormat>(picture.channels << 8 | (isColour ? SRGB : UNORM)));
    texture->GetTexture()->Finalize(device);
    texture->GetTextureView()->Finalize(device);
    texture->GetTexture()->Initialize(device, info, &memory->pool, 0, size);

    nn::gfx::TextureViewInfo view = {};
    view.SetDefault();
    // (a texture with layers keeps its kind, as the shaders ask for it)
    view.SetImageDimension(picture.moreLayers.empty() ? nn::gfx::ImageDimension_2d : static_cast<nn::gfx::ImageDimension>(parts.dimension));
    const auto channel = [&parts](int i) { return static_cast<nn::gfx::ChannelMapping>(parts.channels[i]); };
    view.SetChannelMapping(channel(0), channel(1), channel(2), channel(3));
    view.SetImageFormat(info.GetImageFormat());
    view.SetTexturePtr(texture->GetTexture());
    view.EditSubresourceRange().EditArrayRange().SetArrayLength(static_cast<int>(1 + picture.moreLayers.size()));
    view.EditSubresourceRange().EditMipRange().SetMipCount(info.GetMipCount());
    texture->GetTextureView()->Initialize(device, view);
}

/** The texture as its file has it, again. */
void PutBack(nn::gfx::ResTexture* texture) {
    const TextureParts& parts = *reinterpret_cast<const TextureParts*>(texture);
    nn::gfx::Device* device = gfx::g_Manager->getDevice();
    {
        std::lock_guard<std::mutex> lock(s_Mutex);
        for (Memory& memory : s_Memory) {
            if (memory.texture == texture && memory.framesLeft < 0) {
                memory.framesLeft = FRAMES_KEPT;
            }
        }
    }
    // (as nn::gfx::ResTextureFile::Initialize)
    const ptrdiff_t offset = static_cast<ptrdiff_t>(parts.pool->offset) + (parts.levels[0] - static_cast<u8*>(parts.pool->memory)) -
                             static_cast<ptrdiff_t>(sizeof(nn::util::BinaryBlockHeader));
    texture->GetTexture()->Finalize(device);
    texture->GetTextureView()->Finalize(device);
    texture->GetTexture()->Initialize(device, parts.info, parts.pool->pool, offset, parts.size);
    nn::gfx::TextureViewInfo view = {};
    view.SetDefault();
    view.SetImageDimension(static_cast<nn::gfx::ImageDimension>(parts.dimension));
    const auto channel = [&parts](int i) { return static_cast<nn::gfx::ChannelMapping>(parts.channels[i]); };
    view.SetChannelMapping(channel(0), channel(1), channel(2), channel(3));
    view.SetImageFormat(parts.info.GetImageFormat());
    view.SetTexturePtr(texture->GetTexture());
    view.EditSubresourceRange().EditArrayRange().SetArrayLength(parts.info.GetArrayLength());
    view.EditSubresourceRange().EditMipRange().SetMipCount(parts.info.GetMipCount());
    texture->GetTextureView()->Initialize(device, view);
}

/** What draws with the texture knows it by its place in the pool, so the changed one takes the same place. */
bool Change(nn::gfx::ResTexture* texture, const std::function<void()>& change) {
    gfx::Manager* manager = gfx::g_Manager;
    std::lock_guard<nn::os::Mutex> lock(manager->m_DescriptorMutex);
    const auto slot = manager->m_TextureViewSlots.find(texture->GetTextureView());
    if (slot == manager->m_TextureViewSlots.end()) {
        return false;
    }
    change();
    manager->m_TexturePool.BeginUpdate();
    manager->m_TexturePool.SetTextureView(slot->second, texture->GetTextureView());
    manager->m_TexturePool.EndUpdate();
    return true;
}

// Whoever has a picture for textures that no mod has one for (AddPictureSource).
std::vector<PictureSource>& GetSources() {
    static auto* s_Sources = new std::vector<PictureSource>;
    return *s_Sources;
}
std::mutex& s_BorrowedMutex = *new std::mutex;
std::map<const nn::gfx::ResTexture*, nn::gfx::ResTextureFile*>& s_Borrowed = *new std::map<const nn::gfx::ResTexture*, nn::gfx::ResTextureFile*>;

/** What the program itself changes in pictures of the game, by the texture's name. Set before main. */
std::map<std::string, PictureChange>& GetChanges() {
    static auto* s_Changes = new std::map<std::string, PictureChange>;
    return *s_Changes;
}

/** Puts the changed pictures into the textures that are loaded, between two frames; those without one any more get their own back. */
void ReplaceLoaded(const Pictures& pictures, const std::set<stdfs::path>& changed) {
    std::set<nn::gfx::ResTextureFile*> files;
    {
        std::lock_guard<std::mutex> lock(GetState().mutex);
        files = GetState().files;
    }
    int count = 0, back = 0;
    for (nn::gfx::ResTextureFile* file : files) {
        for (int i = 0; i < file->GetTextureCount(); i++) {
            nn::gfx::ResTexture* texture = file->GetResTexture(i);
            const stdfs::path* picture = FindPictureFor(pictures, GetName(file), *texture);
            bool isChanged = picture != nullptr && changed.count(*picture) != 0;
            for (int layer = 0; picture != nullptr && CountLayers(*texture) > 1 && layer < CountLayers(*texture); layer++) {
                isChanged = isChanged || changed.count(GetLayerPath(*picture, layer)) != 0;
            }
            stdfs::path shown;
            {
                std::lock_guard<std::mutex> lock(s_Mutex);
                const auto found = s_Shown.find(texture);
                shown = found != s_Shown.end() ? found->second : stdfs::path();
            }
            // Assumed: a frame that the graphics card is still drawing keeps what it needs of the old one.
            if (picture != nullptr && (*picture != shown || isChanged)) {
                count += Change(texture, [&] { Replace(file, texture, *picture); }) ? 1 : 0;
            } else if (picture == nullptr && !shown.empty() && Change(texture, [&] { PutBack(texture); })) {
                back++;
                std::lock_guard<std::mutex> lock(s_Mutex);
                s_Shown.erase(texture);
            }
        }
    }
    fprintf(stderr, "[mods] %d pictures changed, %d loaded textures replaced, %d of the game's own back\n", static_cast<int>(changed.size()), count, back);
}

/** What a look at the folders found, handed from the watching thread to the main one. */
struct Look {
    std::shared_ptr<const Pictures> pictures;
    std::set<stdfs::path> changed;
};
std::mutex s_LookMutex;
std::unique_ptr<Look> s_Look;
std::atomic<bool> s_IsKnown{false};  // the game has taken in what is there now

/** Looks at the folders as long as the program runs; a picture still being written is taken when it stays the same. */
void Watch() {
    typedef std::map<stdfs::path, std::pair<stdfs::file_time_type, std::uintmax_t>> Files;
    const auto look = [](const Pictures& pictures) {
        Files files;
        for (const auto& picture : pictures) {
            std::error_code error;
            files[picture.second] = {stdfs::last_write_time(picture.second, error), stdfs::file_size(picture.second, error)};
        }
        return files;
    };
    Files used = look(*GetPictures()), last = used;
    for (;;) {
        std::this_thread::sleep_for(std::chrono::seconds(2));
        static const paper_cut::Setting s_IsWatched("texture_packs_watch");
        if (!s_IsWatched.IsOn()) {
            continue;
        }
        const auto pictures = std::make_shared<const Pictures>(FindPictures(false));
        const Files now = look(*pictures);
        if (s_IsKnown.exchange(false)) {
            used = now;
        }
        if (now == last && now != used) {
            std::unique_ptr<Look> found(new Look);
            found->pictures = pictures;
            for (const auto& file : now) {
                const auto before = used.find(file.first);
                if (before == used.end() || before->second != file.second) {
                    found->changed.insert(file.first);
                }
            }
            used = now;
            std::lock_guard<std::mutex> lock(s_LookMutex);
            if (s_Look != nullptr) {
                found->changed.insert(s_Look->changed.begin(), s_Look->changed.end());
            }
            s_Look = std::move(found);
        }
        last = now;
    }
}

/** Only for somebody who has a texture pack: no one else needs the thread. */
void StartWatching() {
    static bool s_IsStarted = false;
    static u32 s_Frame = 0;
    if (s_IsStarted || s_Frame++ % 150 != 0) {
        return;
    }
    std::error_code error;
    bool isWanted = stdfs::is_directory(GetTexturesFolder(), error);
    for (size_t i = 0; !isWanted && AreModsUsed() && i < GetMods().size(); i++) {
        isWanted = GetMods()[i].isOn && stdfs::is_directory(GetMods()[i].folder / "textures", error);
    }
    if (isWanted) {
        s_IsStarted = true;
        std::thread(Watch).detach();
    }
}

/**
 * "Dump textures": writes each texture that is loaded, and that no pack replaces, as "texture_dumps/FILE/TEXTURE.dds" in the
 * save folder. In a folder of textures the same path puts a changed one back. A file in a frame, so that the game goes on.
 */
std::atomic<bool> s_IsSceneAsked{false};  // the key for it: what is loaded now, once
void DumpNext() {
    static std::set<nn::gfx::ResTextureFile*> s_Written;
    static int s_New = 0, s_Had = 0;
    if (portSettings()->dumpTextures == 0 && !s_IsSceneAsked) {
        s_Written.clear();
        s_New = s_Had = 0;
        return;
    }
    nn::gfx::ResTextureFile* file = nullptr;
    {
        std::lock_guard<std::mutex> lock(GetState().mutex);
        const auto& files = GetState().files;
        for (auto it = s_Written.begin(); it != s_Written.end();) {
            it = files.count(*it) != 0 ? std::next(it) : s_Written.erase(it);
        }
        const auto next = std::find_if(files.begin(), files.end(), [](nn::gfx::ResTextureFile* one) { return s_Written.count(one) == 0; });
        file = next != files.end() ? *next : nullptr;
    }
    if (file == nullptr) {
        if (s_IsSceneAsked.exchange(false)) {
            char text[200];
            snprintf(text, sizeof(text), portTr("%d new textures saved in texture_dumps (%d were there already)."), s_New, s_Had);
            shared::ShowNotice(features::ToWide(text));
        }
        return;
    }
    s_Written.insert(file);
    const auto pictures = GetPictures();
    const std::string fileName = GetName(file);
    const stdfs::path place = shared::GetSaveFolder() / "texture_dumps" / stdfs::u8path(ToFileName(fileName.empty() ? "unnamed" : fileName));
    std::error_code error;
    stdfs::create_directories(place, error);
    for (int i = 0; i < file->GetTextureCount(); i++) {
        const nn::gfx::ResTexture* texture = file->GetResTexture(i);
        const int layers = CountLayers(*texture);
        for (int layer = 0; layer < layers; layer++) {
            const std::string number = layers > 1 ? "." + std::to_string(layer) : "";
            const stdfs::path to = place / stdfs::u8path(ToFileName(texture->GetName()) + number + ".png");
            png::Picture picture;
            if (FindPictureFor(*pictures, fileName, *texture) != nullptr) {
                continue;
            }
            if (stdfs::exists(to, error)) {
                s_Had++;
            } else if (ReadTexture(*texture, &picture.pixels, &picture.width, &picture.height, layer)) {
                png::Write(to, picture);
                s_New++;
            }
        }
    }
    stdfs::remove(place, error);  // only if nothing is in it
}

[[maybe_unused]] const bool s_HasDumpKey = [] {
    portBindingsSetHandler(PORT_BIND_TEX_DUMP, [](int isDown, int repeat) {
        if (isDown == 0 || repeat != 0 || portLabOn("texture_packs") == 0) {
            return 0;
        }
        if (!s_IsSceneAsked.exchange(true)) {
            shared::ShowNotice(features::ToWide(portTr("Saving the scene's textures...")));
        }
        return 1;
    });
    return true;
}();

/** Takes in changed pictures, and frees the memory of textures that are gone for some frames. */
void Update() {
    StartWatching();
    DumpNext();
    std::unique_ptr<Look> look;
    {
        std::lock_guard<std::mutex> lock(s_LookMutex);
        look = std::move(s_Look);
    }
    if (look != nullptr) {
        {
            std::lock_guard<std::mutex> lock(GetState().mutex);
            GetState().pictures = look->pictures;
        }
        ReplaceLoaded(*look->pictures, look->changed);
        if (!look->changed.empty()) {
            shared::ShowNotice(shared::GetText("MODS_PICTURES_NEW", {features::ToWide(std::to_string(look->changed.size()))}));
        }
    }
    const std::vector<stdfs::path> packed = TakePacked();
    if (!packed.empty()) {
        ReplaceLoaded(*GetPictures(), std::set<stdfs::path>(packed.begin(), packed.end()));
    }
    std::lock_guard<std::mutex> lock(s_Mutex);
    for (auto it = s_Memory.begin(); it != s_Memory.end();) {
        if (it->framesLeft >= 0 && it->framesLeft-- == 0) {
            it = s_Memory.erase(it);
        } else {
            ++it;
        }
    }
}

shared::EachFrame s_EachFrame(Update);

}  // namespace

void RefreshPictures(bool readsAgain) {
    const auto pictures = std::make_shared<const Pictures>(FindPictures(true));
    s_IsKnown = true;
    {
        std::lock_guard<std::mutex> lock(GetState().mutex);
        GetState().pictures = pictures;
    }
    if (gfx::g_Manager != nullptr) {
        std::set<stdfs::path> changed;
        if (readsAgain) {
            std::lock_guard<std::mutex> lock(s_Mutex);
            for (const auto& shown : s_Shown) {
                changed.insert(shown.second);
            }
        }
        ReplaceLoaded(*pictures, changed);
    }
}

stdfs::path GetTexturesFolder() { return shared::GetSaveFolder() / "textures"; }

void AddPictureChange(const char* texture, PictureChange change) { GetChanges()[texture] = change; }

void AddPictureSource(PictureSource source) { GetSources().push_back(source); }

bool AskSources(const std::string& file, const nn::gfx::ResTexture& texture, Picture* picture) {
    return std::any_of(GetSources().begin(), GetSources().end(), [&](PictureSource source) { return source(file, texture, picture); });
}

static void AskAgain(const std::set<std::string>* only) {
    std::set<nn::gfx::ResTextureFile*> files;
    {
        std::lock_guard<std::mutex> lock(GetState().mutex);
        files = GetState().files;
    }
    const auto pictures = GetPictures();
    int put = 0, back = 0;
    for (nn::gfx::ResTextureFile* file : files) {
        const std::string name = GetName(file);
        for (int i = 0; i < file->GetTextureCount(); i++) {
            nn::gfx::ResTexture* texture = file->GetResTexture(i);
            if (only != nullptr && only->count(name + "/" + texture->GetName()) == 0) {
                continue;
            }
            bool isBorrowed;
            {
                std::lock_guard<std::mutex> lock(s_BorrowedMutex);
                isBorrowed = s_Borrowed.count(texture) != 0;
            }
            if (!isBorrowed && (pce_IsTextureReplaced(texture) || FindPictureFor(*pictures, name, *texture) != nullptr)) {
                continue;  // a mod's, or one that another feature has painted
            }
            Picture picture;
            if (AskSources(name, *texture, &picture)) {
                if (Change(texture, [&] { Put(file, texture, picture); })) {
                    std::lock_guard<std::mutex> lock(s_BorrowedMutex);
                    s_Borrowed[texture] = file;
                    put++;
                }
            } else if (isBorrowed) {
                Change(texture, [&] { PutBack(texture); });
                std::lock_guard<std::mutex> lock(s_BorrowedMutex);
                s_Borrowed.erase(texture);
                back++;
            }
        }
    }
    if (only == nullptr) {
        fprintf(stderr, "[pictures] %d borrowed, %d of the game's own back\n", put, back);
    }
}

void AskSourcesAgain() { AskAgain(nullptr); }
void AskSourcesAgain(const std::set<std::string>& only) { AskAgain(&only); }

bool HasColours(const nn::gfx::ResTexture& texture, int* width, int* height) {
    const nn::gfx::TextureInfo& info = reinterpret_cast<const TextureParts&>(texture).info;
    *width = info.GetWidth();
    *height = info.GetHeight();
    return (static_cast<u32>(info.GetImageFormat()) & 0xff) == 6;
}

std::string GetPicturePath(const nn::gfx::ResTexture& texture) {
    const std::string name = ToFileName(texture.GetName()) + (CountLayers(texture) > 1 ? ".0.png" : ".png");
    std::lock_guard<std::mutex> lock(GetState().mutex);
    for (nn::gfx::ResTextureFile* const file : GetState().files) {
        for (int i = 0; i < file->GetTextureCount(); i++) {
            if (file->GetResTexture(i) == &texture) {
                const std::string fileName = GetName(file);
                return (fileName.empty() ? "" : ToFileName(fileName) + "/") + name;
            }
        }
    }
    return name;
}

/** The layout of a texture of the game's; false: a kind that can't be read here. */
static bool GetLayout(const TextureParts& parts, vk::TextureShape* out, vk::TileLayout* layout) {
    const nn::gfx::TextureInfo& info = parts.info;
    int blockWidth = 0, blockHeight = 0, blockBytes = 0;
    if (!rtex::fmtBlock(static_cast<u32>(info.GetImageFormat()), blockWidth, blockHeight, blockBytes) || info.GetDepth() > 1) {
        return false;
    }
    vk::TextureShape& shape = *out;
    shape.width = static_cast<u32>(info.GetWidth());
    shape.height = static_cast<u32>(info.GetHeight());
    shape.levels = static_cast<u32>(info.GetMipCount());
    shape.blockWidth = static_cast<u32>(blockWidth);
    shape.blockHeight = static_cast<u32>(blockHeight);
    shape.blockBytes = static_cast<u32>(blockBytes);
    const u8* const raw = reinterpret_cast<const u8*>(&parts.info);
    shape.gobHeightLog2 = (raw[0] & 1) != 0 ? static_cast<int>(*reinterpret_cast<const u32*>(raw + 0x24) & 7) : -1;
    shape.layers = static_cast<u32>(std::max<int>(info.GetArrayLength(), 1));
    *layout = vk::ComputeTileLayout(shape);
    return true;
}

std::shared_ptr<const TextureCopy> CopyTexture(const nn::gfx::ResTexture& texture) {
    vk::TextureShape shape;
    vk::TileLayout layout;
    const TextureParts& parts = reinterpret_cast<const TextureParts&>(texture);
    if (!GetLayout(parts, &shape, &layout)) {
        return nullptr;
    }
    const auto copy = std::make_shared<TextureCopy>();
    memcpy(copy->texture, &texture, sizeof(copy->texture));
    copy->bytes.assign(parts.levels[0], parts.levels[0] + (shape.layers > 1 ? layout.layerStride : layout.size));
    copy->levels[0] = copy->bytes.data();
    reinterpret_cast<TextureParts*>(copy->texture)->levels = copy->levels;
    return copy;
}

bool ReadTexture(const nn::gfx::ResTexture& texture, std::vector<u8>* rgba, int* width, int* height, int layer) {
    const TextureParts& parts = reinterpret_cast<const TextureParts&>(texture);
    const nn::gfx::TextureInfo& info = parts.info;
    vk::TextureShape shape;
    vk::TileLayout layout;
    if (!GetLayout(parts, &shape, &layout) || layer < 0 || layer >= static_cast<int>(shape.layers)) {
        return false;
    }
    const u32 format = info.GetImageFormat() >> 8;
    const int blockWidth = static_cast<int>(shape.blockWidth), blockHeight = static_cast<int>(shape.blockHeight), blockBytes = static_cast<int>(shape.blockBytes);
    const vk::TileLevel level = layout.levels[0];
    std::vector<u8> blocks(static_cast<size_t>(level.columns) * level.rows * blockBytes);
    vk::Detile(level, static_cast<u32>(blockBytes), parts.levels[0] + layout.layerStride * layer, blocks.data());
    *width = info.GetWidth();
    *height = info.GetHeight();
    rgba->assign(static_cast<size_t>(*width) * *height * 4, 0);
    u8 texels[12 * 12 * 4];
    for (u32 row = 0; row < level.rows; row++) {
        for (u32 column = 0; column < level.columns; column++) {
            const u8* const block = &blocks[(static_cast<size_t>(row) * level.columns + column) * blockBytes];
            bool isRead = true;
            switch (format) {
            case rtex::kR8G8B8A8: memcpy(texels, block, 4); break;
            case rtex::kBC1: rtex::decodeBc1(block, texels, true); break;
            case rtex::kBC2: rtex::decodeBc2(block, texels); break;
            case rtex::kBC3: rtex::decodeBc3(block, texels); break;
            case rtex::kBC4: rtex::decodeBc4(block, texels); break;
            case rtex::kBC5: rtex::decodeBc5(block, texels); break;
            case rtex::kBC7: isRead = rtex::decodeBc7(block, texels); break;
            default: isRead = format >= rtex::kASTC4x4 && format <= rtex::kASTC12x12 && rtex::decodeAstc(block, blockWidth, blockHeight, texels); break;
            }
            if (!isRead) {
                return false;
            }
            for (int y = 0; y < blockHeight; y++) {
                for (int x = 0; x < blockWidth; x++) {
                    const int toX = static_cast<int>(column) * blockWidth + x, toY = static_cast<int>(row) * blockHeight + y;
                    if (toX >= *width || toY >= *height) {
                        continue;
                    }
                    const u8* const from = texels + (y * blockWidth + x) * 4;
                    u8* const to = &(*rgba)[(static_cast<size_t>(toY) * *width + toX) * 4];
                    for (int c = 0; c < 4; c++) {
                        // (0 and 1 are the numbers themselves, then red, green, blue and alpha)
                        const u8 source = parts.channels[c];
                        to[c] = source >= 2 ? from[std::min<int>(source - 2, 3)] : source == 1 ? 255 : 0;
                    }
                }
            }
        }
    }
    return true;
}

void LayOut(Picture* picture) {
    const vk::TileLayout layout = GetLayout(*picture);
    auto bytes = std::make_shared<std::vector<u8>>(layout.size, u8(0));
    TileTo(*picture, layout, bytes->data());
    picture->tiled = std::move(bytes);
    for (auto& level : picture->levels) {
        level = {};
    }
    for (auto& layer : picture->moreLayers) {
        for (auto& level : layer) {
            level = {};
        }
    }
}

Picture MakePlainPicture(std::vector<u8> rgba, int width, int height, const nn::gfx::ResTexture& texture) {
    // The view of the texture stays the game's: where it takes a channel from another place, the picture has it there.
    const TextureParts& parts = reinterpret_cast<const TextureParts&>(texture);
    std::vector<u8> mapped(rgba.size(), 0);
    for (size_t i = 0; i < rgba.size(); i += 4) {
        for (int c = 0; c < 4; c++) {
            if (parts.channels[c] >= 2) {
                mapped[i + std::min<int>(parts.channels[c] - 2, 3)] = rgba[i + c];
            }
        }
    }
    Picture picture;
    picture.channels = rtex::kR8G8B8A8;
    picture.width = static_cast<u32>(width);
    picture.height = static_cast<u32>(height);
    picture.levels.push_back(std::move(mapped));
    for (int w = width, h = height; w > 1 || h > 1;) {
        const int nextW = std::max(w / 2, 1), nextH = std::max(h / 2, 1);
        const std::vector<u8>& from = picture.levels.back();
        std::vector<u8> to(static_cast<size_t>(nextW) * nextH * 4);
        for (int y = 0; y < nextH; y++) {
            for (int x = 0; x < nextW; x++) {
                int sum[4] = {}, weights = 0;
                for (int i = 0; i < 4; i++) {
                    const u8* const p = &from[(static_cast<size_t>(std::min(y * 2 + (i >> 1), h - 1)) * w + std::min(x * 2 + (i & 1), w - 1)) * 4];
                    for (int c = 0; c < 3; c++) {
                        sum[c] += p[c] * (p[3] + 1);
                    }
                    sum[3] += p[3];
                    weights += p[3] + 1;
                }
                u8* const p = &to[(static_cast<size_t>(y) * nextW + x) * 4];
                for (int c = 0; c < 3; c++) {
                    p[c] = static_cast<u8>(sum[c] / weights);
                }
                p[3] = static_cast<u8>(sum[3] / 4);
            }
        }
        w = nextW;
        h = nextH;
        picture.levels.push_back(std::move(to));
    }
    return picture;
}

}  // namespace mods
}  // namespace pce

/** Called when the game has made the textures of a file, before anything is drawn with them (gfx::Manager). */
void pce_ReplaceTextures(nn::gfx::ResTextureFile* file) {
    using namespace pce;
    const auto pictures = mods::GetPictures();
    for (int i = 0; !pictures->empty() && i < file->GetTextureCount(); i++) {
        if (const auto* picture = mods::FindPictureFor(*pictures, mods::GetName(file), *file->GetResTexture(i))) {
            mods::Replace(file, file->GetResTexture(i), *picture);
        }
    }
    for (int i = 0; i < file->GetTextureCount(); i++) {
        nn::gfx::ResTexture* texture = file->GetResTexture(i);
        auto change = mods::GetChanges().find(mods::GetName(file) + "/" + texture->GetName());
        change = change != mods::GetChanges().end() ? change : mods::GetChanges().find(texture->GetName());
        mods::Picture picture;
        // (a mod's picture is shown as it is)
        if (change != mods::GetChanges().end() && mods::FindPictureFor(*pictures, mods::GetName(file), *texture) == nullptr &&
            change->second(*texture, &picture)) {
            mods::Put(file, texture, picture);
        } else if (!mods::GetSources().empty() && mods::FindPictureFor(*pictures, mods::GetName(file), *texture) == nullptr &&
                   mods::AskSources(mods::GetName(file), *texture, &picture)) {
            mods::Put(file, texture, picture);
            std::lock_guard<std::mutex> lock(mods::s_BorrowedMutex);
            mods::s_Borrowed[texture] = file;
        }
    }
    std::lock_guard<std::mutex> lock(mods::GetState().mutex);
    mods::GetState().files.insert(file);
}

nn::gfx::ResTexture* pce_FindLoadedTexture(const char* name) {
    std::lock_guard<std::mutex> lock(pce::mods::GetState().mutex);
    for (nn::gfx::ResTextureFile* file : pce::mods::GetState().files) {
        const int index = file->GetTextureDic()->FindIndex(name);
        if (index >= 0) {
            return file->GetResTexture(index);
        }
    }
    return nullptr;
}

/** Whether a mod's picture is in the place of this texture. */
bool pce_IsTextureReplaced(const nn::gfx::ResTexture* texture) {
    std::lock_guard<std::mutex> lock(pce::mods::s_Mutex);
    return std::any_of(pce::mods::s_Memory.begin(), pce::mods::s_Memory.end(),
                       [texture](const pce::mods::Memory& memory) { return memory.texture == texture && memory.framesLeft < 0; });
}

/** Called when the game gives the textures of a file back. */
void pce_ReleaseTextures(nn::gfx::ResTextureFile* file) {
    {
        std::lock_guard<std::mutex> lock(pce::mods::GetState().mutex);
        pce::mods::GetState().files.erase(file);
    }
    {
        std::lock_guard<std::mutex> lock(pce::mods::s_BorrowedMutex);
        for (auto it = pce::mods::s_Borrowed.begin(); it != pce::mods::s_Borrowed.end();) {
            it = it->second == file ? pce::mods::s_Borrowed.erase(it) : std::next(it);
        }
    }
    std::lock_guard<std::mutex> lock(pce::mods::s_Mutex);
    for (int i = 0; i < file->GetTextureCount(); i++) {
        pce::mods::s_Shown.erase(file->GetResTexture(i));
    }
    for (pce::mods::Memory& memory : pce::mods::s_Memory) {
        if (memory.file == file && memory.framesLeft < 0) {
            memory.framesLeft = pce::mods::FRAMES_KEPT;
        }
    }
}
