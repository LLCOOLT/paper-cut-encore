// Changes the pictures of the game to the colours of the Wardrobe: as a texture file is loaded, and again whenever an
// option has changed, so that a new colour shows within a moment.
//
// A picture is always changed from the game's own, never from a changed one. So the game's own bytes are kept beside every
// picture that was changed, as long as its file is loaded. Changing all pictures of a character takes one or two seconds. That
// happens on the thread that loads, or for a changed option on a thread of its own; the finished pictures are then put in
// between two frames.
#include <string.h>

#include <atomic>
#include <functional>
#include <map>
#include <memory>
#include <iterator>
#include <mutex>
#include <set>
#include <string>
#include <thread>
#include <vector>

#include "../framework/kit.h"
#include "encore/textures.h"
#include "gfx/manager.h"
#include "gfx/models/default_obj.h"
#include "nn/gfx/gfx_CommandBuffer.h"
#include "nn/gfx/gfx_Texture.h"
#include "skins.h"
#include "stage.h"
#include "wardrobe.h"
#include "wardrobe_costumes/figure.h"
#include "wld/base/model.h"
#include "wld/chr/chr.h"
#include "wld/fld/party/party.h"
#include "wld/fld/player/player.h"

bool pce_IsTextureReplaced(const nn::gfx::ResTexture* texture);  // features/mods

namespace pce {
namespace wardrobe {
namespace {

typedef std::vector<u8> Bytes;

const int FRAMES_WAITED = 15;  // an option has to stay as it is for so long, since many are often changed one after the other

/** The start of a texture file. */
struct FileParts {
    u8 reserved00[0x10];
    u32 nameOffset;
};

/** The parts of a texture in a file that the game's header keeps to itself. */
struct TextureParts {
    u8 reserved00[0x16];
    u16 levelCount;
    u8 reserved18[0x24 - 0x18];
    s32 width, height;
    u8 reserved2c[0x34 - 0x2c];
    s32 layout;
    u8 reserved38[0x68 - 0x38];
    struct Pool {
        u8 reserved00[0x10];
        u8* memory;
        u8 reserved18[0x28 - 0x18];
        nn::gfx::MemoryPool* pool;
        u32 offset;
    }* pool;
    u8* const* levels;
};
static_assert(offsetof(TextureParts, width) == 0x24 && offsetof(TextureParts, layout) == 0x34 && offsetof(TextureParts, levels) == 0x70,
              "as nn::gfx::ResTexture");
const size_t POOL_START = 0x10;  // the memory of a file's pool begins behind the header of its block

const TextureParts& GetParts(const nn::gfx::ResTexture* texture) { return *reinterpret_cast<const TextureParts*>(texture); }
u8* GetBytes(const nn::gfx::ResTexture* texture) { return GetParts(texture).levels[0]; }

const char* GetName(const nn::gfx::ResTextureFile* file) {
    return reinterpret_cast<const char*>(file) + reinterpret_cast<const FileParts*>(file)->nameOffset;
}

/** The picture of a texture; its bytes are in `bytes`, the file's own or a copy of them. */
Image GetImage(const nn::gfx::ResTextureFile* file, const nn::gfx::ResTexture* texture, u8* bytes) {
    const TextureParts& parts = GetParts(texture);
    Image image = {};
    image.file = GetName(file);
    image.name = texture->GetName();
    image.format = static_cast<u32>(texture->GetTextureInfo().GetImageFormat()) >> 8;
    image.width = parts.width;
    image.height = parts.height;
    image.pieces = 1 << (parts.layout & 7);
    image.size = texture->GetDataSize();
    for (s32 i = 0; i < parts.levelCount; i++) {
        image.levels.push_back(bytes + (parts.levels[i] - parts.levels[0]));
    }
    return image;
}

/** A texture file that the game has loaded and that has a look. */
struct File {
    u32 id;  // another file can get the same address later
    const Look* look;
    Style style;
    bool isMixed;                    // some of its pictures came from a file that had other colours
    std::map<s32, Bytes> originals;  // of the changed pictures, by their number
};
std::mutex s_Mutex;
std::map<nn::gfx::ResTextureFile*, File> s_Files;
u32 s_NextId = 1;

/** Work for the other thread: some pictures of one file. */
struct Job {
    nn::gfx::ResTextureFile* file;
    std::string fileName;
    u32 id;
    const Look* look;
    Style style;
    struct Picture {
        s32 number;
        std::string name;
        Image image;  // points into `bytes`
        Bytes bytes;
        bool isChanged;
    };
    std::vector<Picture> pictures;
    std::atomic<bool> isDone{false};
};
std::shared_ptr<Job> s_Job;

/** Copies the game's own pictures of a file whose colours are no longer the wanted ones. */
std::shared_ptr<Job> MakeJob(nn::gfx::ResTextureFile* address, const File& file, const Style& style) {
    std::shared_ptr<Job> job(new Job);
    job->file = address;
    job->fileName = GetName(address);
    job->id = file.id;
    job->look = file.look;
    job->style = style;
    job->pictures.reserve(address->GetTextureCount());
    for (s32 i = 0; i < address->GetTextureCount(); i++) {
        const nn::gfx::ResTexture* texture = address->GetResTexture(i);
        const auto original = file.originals.find(i);
        const bool isChanged = CanChange(*file.look, style, GetImage(address, texture, GetBytes(texture)));
        if (!isChanged && original == file.originals.end()) {
            continue;
        }
        job->pictures.emplace_back();
        Job::Picture& picture = job->pictures.back();
        picture.number = i;
        picture.name = texture->GetName();
        picture.bytes = original != file.originals.end() ? original->second : Bytes(GetBytes(texture), GetBytes(texture) + texture->GetDataSize());
        picture.image = GetImage(address, texture, picture.bytes.data());
        // The file can go before the work is done.
        picture.image.name = picture.name.c_str();
        picture.image.file = job->fileName.c_str();
        picture.isChanged = isChanged;
    }
    return job;
}

void Work(const std::shared_ptr<Job>& job) {
    for (const Job::Picture& picture : job->pictures) {
        if (picture.isChanged) {
            Change(*job->look, job->style, picture.image);
        }
    }
    job->isDone = true;
}

/**
 * Makes a texture anew from its bytes. What draws with it knows it by its place among the descriptors, so it keeps that.
 * Assumed: what the graphics card still draws with the old one keeps what it needs of it.
 */
void Renew(nn::gfx::ResTexture* texture) {
    if (pce_IsTextureReplaced(texture)) {
        return;  // a mod's picture stays as the mod has it
    }
    gfx::Manager* manager = gfx::g_Manager;
    std::lock_guard<nn::os::Mutex> lock(manager->m_DescriptorMutex);
    const auto slot = manager->m_TextureViewSlots.find(texture->GetTextureView());
    if (slot == manager->m_TextureViewSlots.end()) {
        return;
    }
    const TextureParts& parts = GetParts(texture);
    const ptrdiff_t offset = static_cast<ptrdiff_t>(parts.pool->offset) + (parts.levels[0] - parts.pool->memory) - POOL_START;
    texture->GetTexture()->Finalize(manager->getDevice());
    texture->GetTexture()->Initialize(manager->getDevice(), texture->GetTextureInfo(), parts.pool->pool, offset, texture->GetDataSize());
    manager->m_TexturePool.BeginUpdate();
    manager->m_TexturePool.SetTextureView(slot->second, texture->GetTextureView());
    manager->m_TexturePool.EndUpdate();
}

/** Puts the finished pictures into their file, if it is still there. */
void Finish(const Job& job) {
    std::lock_guard<std::mutex> lock(s_Mutex);
    const auto found = s_Files.find(job.file);
    if (found == s_Files.end() || found->second.id != job.id) {
        return;
    }
    File& file = found->second;
    for (const Job::Picture& picture : job.pictures) {
        nn::gfx::ResTexture* texture = job.file->GetResTexture(picture.number);
        u8* bytes = GetBytes(texture);
        if (picture.isChanged) {
            file.originals.emplace(picture.number, Bytes(bytes, bytes + picture.bytes.size()));
        } else {
            file.originals.erase(picture.number);
        }
        memcpy(bytes, picture.bytes.data(), picture.bytes.size());
        Renew(texture);
    }
    file.style = job.style;
    file.isMixed = false;
}

/** The textures that a character on the field is drawn with now: each has several files, one for each kind of movement. */
void AddShown(const wld::chr::Chr* chr, std::set<const nn::gfx::TextureView*>* views) {
    const wld::base::Model* const model = chr != nullptr ? chr->m_ModelLoads.m_Model.get() : nullptr;
    gfx::models::DefaultObj* const obj = model != nullptr ? GetObj(model, model->m_CurrentObj) : nullptr;
    for (int i = 0; obj != nullptr && i < obj->m_G3dModel.GetMaterialCount(); i++) {
        const nn::g3d::MaterialObj* const material = obj->m_G3dModel.GetMaterial(i);
        for (int k = 0; k < material->GetResource()->GetTextureCount(); k++) {
            views->insert(material->GetTexture(k).pTextureView);
        }
    }
}

bool IsShown(nn::gfx::ResTextureFile* file, const std::set<const nn::gfx::TextureView*>& views) {
    for (int i = 0; i < file->GetTextureCount(); i++) {
        if (views.count(file->GetResTexture(i)->GetTextureView()) != 0) {
            return true;
        }
    }
    return false;
}

/**
 * In every frame: one file at a time gets the colours that the options say now. That of the character on the Wardrobe's stage comes
 * first, where the player sees what he chooses, then those of Mario (or who is played) and his partner as they stand there, then
 * the one loaded last.
 */
void Update() {
    if (s_Job != nullptr) {
        if (s_Job->isDone) {
            Finish(*s_Job);
            s_Job = nullptr;
        }
        return;
    }
    static int s_Frame = 0;
    if (++s_Frame % FRAMES_WAITED != 0) {
        return;
    }
    TakeColours();
    static std::map<const Look*, Style> s_Styles;  // as they were at the last look
    std::map<const Look*, Style> styles;
    std::lock_guard<std::mutex> lock(s_Mutex);
    const std::pair<nn::gfx::ResTextureFile* const, File>* next = nullptr;
    const std::string stage = GetFileOnStage();
    std::set<const nn::gfx::TextureView*> shown;
    if (const wld::fld::player::Player* const mario = features::GetPlayer()) {
        AddShown(mario, &shown);
        AddShown(mario->m_Party, &shown);
    }
    int nextRank = 0;
    for (const auto& file : s_Files) {
        const Look* look = file.second.look;
        if (styles.count(look) == 0) {
            styles[look] = GetStyle(*look);
        }
        const auto before = s_Styles.find(look);
        const Style& style = styles[look];
        const int rank = !stage.empty() && stage == GetName(file.first) ? 2 : IsShown(file.first, shown) ? 1 : 0;
        const bool isBefore = next == nullptr || (rank != nextRank ? rank > nextRank : file.second.id > next->second.id);
        if (isBefore && (file.second.isMixed || !(style == file.second.style)) &&
            before != s_Styles.end() && before->second == style) {
            next = &file;
            nextRank = rank;
        }
    }
    if (next != nullptr) {
        s_Job = MakeJob(next->first, next->second, styles[next->second.look]);
    }
    s_Styles = std::move(styles);
    if (s_Job != nullptr) {
        std::thread(Work, s_Job).detach();
    }
}

features::EachFrame s_EachFrame(Update);

}  // namespace

void ForEachOwnPicture(const std::string& who, const std::function<void(const Image& image)>& run) {
    std::lock_guard<std::mutex> lock(s_Mutex);
    for (auto& entry : s_Files) {
        const char* name = GetWho(*entry.second.look);
        if (name == nullptr || (!who.empty() && who != name)) {
            continue;
        }
        for (s32 i = 0; i < entry.first->GetTextureCount(); i++) {
            const nn::gfx::ResTexture* texture = entry.first->GetResTexture(i);
            const auto original = entry.second.originals.find(i);
            run(GetImage(entry.first, texture, original != entry.second.originals.end() ? original->second.data() : GetBytes(texture)));
        }
    }
}
}  // namespace wardrobe
}  // namespace pce

void pce_ChangeTextures(void* data) {
    using namespace pce::wardrobe;
    if (data == nullptr) {
        return;
    }
    auto* address = static_cast<nn::gfx::ResTextureFile*>(data);
    const Look* look = FindLook(GetName(address));
    if (look == nullptr) {
        return;
    }
    {
        std::lock_guard<std::mutex> lock(s_Mutex);
        if (s_Files.count(address) != 0) {
            return;  // the game may set a file up more than once
        }
    }
    File file = {};
    file.look = look;
    file.style = GetStyle(*look);
    for (s32 i = 0; i < address->GetTextureCount(); i++) {
        const nn::gfx::ResTexture* texture = address->GetResTexture(i);
        const Image image = GetImage(address, texture, GetBytes(texture));
        if (CanChange(*look, file.style, image)) {
            file.originals.emplace(i, Bytes(GetBytes(texture), GetBytes(texture) + texture->GetDataSize()));
            Change(*look, file.style, image);
        }
    }
    std::lock_guard<std::mutex> lock(s_Mutex);
    file.id = s_NextId++;
    s_Files.emplace(address, std::move(file));
}

void pce_CopyTextures(void* to, void* from) {
    using namespace pce::wardrobe;
    auto* toAddress = static_cast<nn::gfx::ResTextureFile*>(to);
    auto* fromAddress = static_cast<nn::gfx::ResTextureFile*>(from);
    std::lock_guard<std::mutex> lock(s_Mutex);
    const auto file = s_Files.find(toAddress);
    if (file == s_Files.end()) {
        return;
    }
    // Only the graphics card has copied. The bytes have to follow, or the next change of colours would undo it.
    const auto other = s_Files.find(fromAddress);
    file->second.isMixed = file->second.isMixed || !((other != s_Files.end() ? other->second.style : Style{}) == file->second.style);
    for (s32 i = 0; i < toAddress->GetTextureCount(); i++) {
        const nn::gfx::ResTexture* texture = toAddress->GetResTexture(i);
        const int number = fromAddress->FindTextureIndex(texture->GetName());
        if (number < 0 || fromAddress->GetResTexture(number)->GetDataSize() != texture->GetDataSize() ||
            fromAddress->GetResTexture(number)->GetTextureInfo().GetImageFormat() != texture->GetTextureInfo().GetImageFormat()) {
            continue;
        }
        memcpy(GetBytes(texture), GetBytes(fromAddress->GetResTexture(number)), texture->GetDataSize());
        file->second.originals.erase(i);
        if (other != s_Files.end() && other->second.originals.count(number) != 0) {
            file->second.originals[i] = other->second.originals[number];
        }
    }
    file->second.id = s_NextId++;  // what is being made of the pictures before is no longer wanted
}

void pce_ForgetTextures(void* data) {
    using namespace pce::wardrobe;
    auto* address = static_cast<nn::gfx::ResTextureFile*>(data);
    std::lock_guard<std::mutex> lock(s_Mutex);
    const auto file = s_Files.find(address);
    if (file == s_Files.end()) {
        return;
    }
    // The game may set up the same memory again, and then the pictures have to be its own.
    for (const auto& original : file->second.originals) {
        memcpy(GetBytes(address->GetResTexture(original.first)), original.second.data(), original.second.size());
    }
    s_Files.erase(file);
}
