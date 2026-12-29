// Pictures of the player's disk on the game's layouts (sheets.h): a thread reads them, the graphics card gets them as textures.
#include <string.h>

#include <algorithm>
#include <condition_variable>
#include <deque>
#include <filesystem>
#include <list>
#include <map>
#include <memory>
#include <mutex>
#include <new>
#include <string>
#include <thread>
#include <vector>

#include "../../host/src/vulkan/tiling.h"
#include "framework/kit.h"
#include "gfx/manager.h"
#include "nn/g3d/g3d_MaterialObj.h"
#include "nn/g3d/g3d_ModelObj.h"
#include "nn/gfx/gfx_Texture.h"
#include "sheets.h"
#include "wardrobe/png.h"

namespace pce {
namespace game_ui {

namespace {

const size_t PAGE = 0x1000;  // the graphics memory begins and ends on one
const int FRAMES_KEPT = 8;   // the graphics card may still be drawing with a texture that is gone

/** `from` at another size, each place the middle of all that fall on it. */
png::Picture Shrink(const png::Picture& from, int left, int top, int width, int height, int toWidth, int toHeight) {
    png::Picture to;
    to.width = toWidth;
    to.height = toHeight;
    to.pixels.resize(static_cast<size_t>(toWidth) * toHeight * 4);
    for (int y = 0; y < toHeight; y++) {
        const int y0 = top + y * height / toHeight, y1 = std::max(top + (y + 1) * height / toHeight, y0 + 1);
        for (int x = 0; x < toWidth; x++) {
            const int x0 = left + x * width / toWidth, x1 = std::max(left + (x + 1) * width / toWidth, x0 + 1);
            u32 sum[4] = {}, count = 0;
            for (int fromY = y0; fromY < y1; fromY++) {
                const u8* p = &from.pixels[(static_cast<size_t>(fromY) * from.width + x0) * 4];
                for (int fromX = x0; fromX < x1; fromX++, p += 4) {
                    for (int c = 0; c < 4; c++) {
                        sum[c] += p[c];
                    }
                    count++;
                }
            }
            u8* const p = &to.pixels[(static_cast<size_t>(y) * toWidth + x) * 4];
            for (int c = 0; c < 4; c++) {
                p[c] = static_cast<u8>(sum[c] / count);
            }
        }
    }
    return to;
}

}  // namespace

/** What the thread makes: the picture and its smaller sizes. */
struct Picture::Work {
    std::string path;
    int most = 0;
    bool isSquare = false;
    std::mutex mutex;
    bool isDone = false;  // under the mutex; the rest belongs to the thread until then
    std::vector<png::Picture> levels;
    int width = 0, height = 0;

    void run() {
        png::Picture picture;
        if (png::Read(std::filesystem::u8path(path), &picture) && picture.width > 0 && picture.height > 0) {
            width = picture.width;
            height = picture.height;
            const int side = std::min(width, height);
            const int w = isSquare ? side : width, h = isSquare ? side : height;
            const f32 scale = std::min(1.0f, static_cast<f32>(most) / static_cast<f32>(std::max(w, h)));
            const int toWidth = std::max(static_cast<int>(static_cast<f32>(w) * scale), 1), toHeight = std::max(static_cast<int>(static_cast<f32>(h) * scale), 1);
            levels.push_back(toWidth == width && toHeight == height ? std::move(picture)
                                                                    : Shrink(picture, (width - w) / 2, (height - h) / 2, w, h, toWidth, toHeight));
            for (size_t i = 3; i < levels[0].pixels.size(); i += 4) {
                levels[0].pixels[i] = 255;  // (a picture of the screen has no holes)
            }
            while (levels.size() < 6 && std::min(levels.back().width, levels.back().height) >= 16) {
                const png::Picture& last = levels.back();
                levels.push_back(Shrink(last, 0, 0, last.width, last.height, last.width / 2, last.height / 2));
            }
        }
        const std::lock_guard<std::mutex> lock(mutex);
        isDone = true;
    }
};

/** What the graphics card has. */
struct Picture::Card {
    nn::gfx::MemoryPool pool;
    nn::gfx::Texture texture;
    nn::gfx::TextureView view;
    nn::gfx::DescriptorSlot slot;
    u8* bytes = nullptr;
    int framesLeft = FRAMES_KEPT;

    explicit Card(const std::vector<png::Picture>& levels) {
        const nn::gfx::ImageFormat FORMAT = nn::gfx::ImageFormat_R8_G8_B8_A8_Unorm;  // (the menus' colours are drawn as they are)
        pce::vk::TextureShape shape;
        shape.width = static_cast<uint32_t>(levels[0].width);
        shape.height = static_cast<uint32_t>(levels[0].height);
        shape.levels = static_cast<uint32_t>(levels.size());
        shape.blockBytes = 4;
        const pce::vk::TileLayout layout = pce::vk::ComputeTileLayout(shape);
        const size_t size = (layout.size + PAGE - 1) / PAGE * PAGE;
        bytes = new (std::align_val_t(PAGE)) u8[size]();
        for (size_t i = 0; i < levels.size(); i++) {
            pce::vk::Tile(layout.levels[i], 4, levels[i].pixels.data(), bytes + layout.levels[i].offset);
        }
        nn::gfx::Device* const device = ::gfx::g_Manager->getDevice();
        nn::gfx::MemoryPoolInfo memory = {};
        memory.SetMemoryPoolProperty(nn::gfx::MemoryPoolProperty_CpuInvisible | nn::gfx::MemoryPoolProperty_GpuCached);
        memory.SetPoolMemory(bytes, size);
        pool.Initialize(device, memory);
        nn::gfx::TextureInfo info = {};
        info.SetDefault();
        info.SetImageStorageDimension(nn::gfx::ImageStorageDimension_2d);
        info.SetGpuAccessFlags(nn::gfx::GpuAccess_Texture);
        info.SetImageFormat(FORMAT);
        info.SetWidth(levels[0].width);
        info.SetHeight(levels[0].height);
        info.SetMipCount(static_cast<s32>(levels.size()));
        texture.Initialize(device, info, &pool, 0, size);
        nn::gfx::TextureViewInfo whole = {};
        whole.SetDefault();
        whole.SetImageDimension(nn::gfx::ImageDimension_2d);
        whole.SetImageFormat(FORMAT);
        whole.SetTexturePtr(&texture);
        whole.EditSubresourceRange().EditArrayRange().SetArrayLength(1);
        whole.EditSubresourceRange().EditMipRange().SetMipCount(static_cast<s32>(levels.size()));
        view.Initialize(device, whole);
        slot = ::gfx::g_Manager->registerTextureView(&view);
    }

    void release() {
        nn::gfx::Device* const device = ::gfx::g_Manager->getDevice();
        ::gfx::g_Manager->unregisterTextureView(&view);
        view.Finalize(device);
        texture.Finalize(device);
        pool.Finalize(device);
        ::operator delete[](bytes, std::align_val_t(PAGE));
    }

    static std::list<std::unique_ptr<Card>>& gone() {
        static std::list<std::unique_ptr<Card>>* const s_Gone = new std::list<std::unique_ptr<Card>>;
        return *s_Gone;
    }
};

namespace {

/** One thread for all of them, in the order in which they were asked for. It and what it needs stay until the program ends. */
struct Reader {
    std::mutex mutex;
    std::condition_variable isThere;
    std::deque<std::function<void()>> works;
};

void ReadLater(std::function<void()> work) {
    static Reader* const s_Reader = [] {
        Reader* const reader = new Reader;
        std::thread([reader] {
            for (;;) {
                std::function<void()> next;
                {
                    std::unique_lock<std::mutex> lock(reader->mutex);
                    reader->isThere.wait(lock, [reader] { return !reader->works.empty(); });
                    next = std::move(reader->works.front());
                    reader->works.pop_front();
                }
                next();
            }
        }).detach();
        return reader;
    }();
    const std::lock_guard<std::mutex> lock(s_Reader->mutex);
    s_Reader->works.push_back(std::move(work));
    s_Reader->isThere.notify_one();
}

}  // namespace

void DropPictures() {
    std::list<std::unique_ptr<Picture::Card>>& gone = Picture::Card::gone();
    for (auto card = gone.begin(); card != gone.end();) {
        if (--(*card)->framesLeft > 0) {
            ++card;
            continue;
        }
        (*card)->release();
        card = gone.erase(card);
    }
}
static features::EachFrame s_Frame(DropPictures);

Picture::~Picture() {
    if (m_Card != nullptr) {
        Card::gone().push_back(std::move(m_Card));
    }
}

Picture::State Picture::getState() {
    if (m_State != STATE_LOADING || ::gfx::g_Manager == nullptr) {
        return m_State;
    }
    {
        const std::lock_guard<std::mutex> lock(m_Work->mutex);
        if (!m_Work->isDone) {
            return m_State;
        }
    }
    m_State = m_Work->levels.empty() ? STATE_FAILED : STATE_READY;
    if (m_State == STATE_READY) {
        m_Card.reset(new Card(m_Work->levels));
        m_Work->levels.clear();
        m_Work->levels.shrink_to_fit();
    }
    return m_State;
}

int Picture::getWidth() const { return m_State == STATE_READY ? m_Work->width : 0; }
int Picture::getHeight() const { return m_State == STATE_READY ? m_Work->height : 0; }

bool Picture::put(ui::Layer& layer, const char* part, const char* texture) {
    ui::BindModel* const model = layer.m_Model == nullptr ? nullptr : part != nullptr ? layer.findPartModel(part) : layer.m_Model;
    if (model == nullptr || getState() != STATE_READY) {
        return false;
    }
    nn::g3d::TextureRef ref;
    ref.descriptorSlot = m_Card->slot;
    ref.pTextureView = &m_Card->view;
    nn::g3d::ModelObj* const object = static_cast<nn::g3d::ModelObj*>(model->m_Obj->getG3dModel());
    bool isThere = false;
    for (int i = 0; i < object->GetMaterialCount(); i++) {
        nn::g3d::MaterialObj* const material = object->GetMaterial(i);
        for (int j = 0; j < material->GetResource()->GetTextureCount(); j++) {
            if (strcmp(material->GetResource()->GetTextureName(j), texture) == 0) {
                material->SetTexture(j, ref);
                isThere = true;
            }
        }
    }
    return isThere;
}

std::shared_ptr<Picture> LoadPicture(const std::string& path, int most, bool isSquare) {
    static std::map<std::string, std::weak_ptr<Picture>> s_Known;
    for (auto known = s_Known.begin(); known != s_Known.end();) {
        known = known->second.expired() ? s_Known.erase(known) : std::next(known);
    }
    const std::string name = path + "|" + std::to_string(most) + (isSquare ? "s" : "");
    if (std::shared_ptr<Picture> known = s_Known[name].lock()) {
        return known;
    }
    std::shared_ptr<Picture> picture(new Picture);
    picture->m_Work = std::make_shared<Picture::Work>();
    picture->m_Work->path = path;
    picture->m_Work->most = most;
    picture->m_Work->isSquare = isSquare;
    s_Known[name] = picture;
    ReadLater([work = picture->m_Work, asked = std::weak_ptr<Picture>(picture)] {
        if (!asked.expired()) {  // (else nobody waits for it any more)
            work->run();
        }
    });
    return picture;
}

}  // namespace game_ui
}  // namespace pce
