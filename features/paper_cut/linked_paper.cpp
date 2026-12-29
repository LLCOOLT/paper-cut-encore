// A picture in the place of a character's model.
//
// It is drawn by the game itself, so that the light, the shadows and what stands before it are right: on the one flat piece of
// the Boo's model that is a whole picture, in the scene of the character, with the other pieces hidden. The character's own
// pieces are hidden for as long as it stands there. The piece takes a texture made here, one for each picture shown.
#include "linked_paper.h"

#include <math.h>
#include <string.h>

#include <algorithm>
#include <list>
#include <new>
#include <string>
#include <unordered_map>
#include <utility>

#include "../../host/src/vulkan/tiling.h"
#include "encore/features.h"
#include "encore/linked.h"
#include "framework/kit.h"
#include "gfx/anim/anim_set.h"
#include "gfx/manager.h"
#include "gfx/model_translucent_renderer.h"
#include "gfx/models/default_obj.h"
#include "gfx/models/pera_chara.h"
#include "gfx/shape.h"
#include "gfx/srt.h"
#include "math/matrix.h"
#include "nn/gfx/gfx_CommandBuffer.h"
#include "nn/gfx/gfx_State.h"
#include "nn/gfx/gfx_Texture.h"
#include "port/linked_tex.h"
#include "port/pm64.h"
#include "port/pm64_partner_rows.h"
#include "port/settings.h"
#include "wardrobe_costumes/figure.h"
#include "wld/base/model.h"

namespace linked {

using gfx::models::DefaultObj;
using math::Mtx43;
using math::Vec3;
using pce::wardrobe::Figure;
using pce::wardrobe::GetObj;
using wld::base::Model;

const char PAPER_FILE[] = "TRS";

namespace {

const size_t PAGE = 0x1000;  // the graphics memory begins and ends on one
const int FRAMES_KEPT = 8;   // the graphics card may still be drawing with a texture that is gone
const char PAPER_PIECE[] = "PoseAnm";
const char PAPER_TEXTURE[] = "PoseAnm.001";

/** What the graphics card holds of a picture. */
struct Memory {
    nn::gfx::MemoryPool pool;
    nn::gfx::Texture texture;
    nn::gfx::TextureView view;
    nn::gfx::DescriptorSlot slot;
    u8* bytes = nullptr;
    int framesLeft = FRAMES_KEPT;
};
std::list<std::unique_ptr<Memory>>& s_Gone = *new std::list<std::unique_ptr<Memory>>;

void Delete(Memory& memory) {
    nn::gfx::Device* const device = gfx::g_Manager->getDevice();
    gfx::g_Manager->unregisterTextureView(&memory.view);
    memory.view.Finalize(device);
    memory.texture.Finalize(device);
    memory.pool.Finalize(device);
    ::operator delete[](memory.bytes, std::align_val_t(PAGE));
}

typedef std::vector<uint8_t> Pixels;

/** Half the size: each pixel from four, the clear ones without a say in the colour. */
Pixels Halve(const Pixels& from, int width, int height) {
    const int w = std::max(width / 2, 1), h = std::max(height / 2, 1);
    Pixels to(static_cast<size_t>(w) * h * 4);
    for (int y = 0; y < h; y++) {
        for (int x = 0; x < w; x++) {
            int sum[4] = {};
            for (int i = 0; i < 4; i++) {
                const int fromX = std::min(x * 2 + (i & 1), width - 1), fromY = std::min(y * 2 + (i >> 1), height - 1);
                const uint8_t* const p = &from[(static_cast<size_t>(fromY) * width + fromX) * 4];
                for (int c = 0; c < 3; c++) {
                    sum[c] += p[c] * (p[3] + 1);
                }
                sum[3] += p[3];
            }
            uint8_t* const p = &to[(static_cast<size_t>(y) * w + x) * 4];
            for (int c = 0; c < 3; c++) {
                p[c] = static_cast<uint8_t>(sum[c] / (sum[3] + 4));
            }
            p[3] = static_cast<uint8_t>(sum[3] / 4);
        }
    }
    return to;
}

}  // namespace

struct Texture {
    std::unique_ptr<Memory> memory;

    Texture(const Pixels& rgba, int width, int height) : memory(new Memory) {
        const u32 FORMAT = 0x0b06;  // red, green, blue and alpha with the curve of colours
        std::vector<Pixels> levels{rgba};
        for (int w = width, h = height; levels.size() < 4 && std::min(w, h) >= 8; w /= 2, h /= 2) {
            levels.push_back(Halve(levels.back(), w, h));
        }
        pce::vk::TextureShape shape;
        shape.width = static_cast<uint32_t>(width);
        shape.height = static_cast<uint32_t>(height);
        shape.levels = static_cast<uint32_t>(levels.size());
        shape.blockBytes = 4;
        const pce::vk::TileLayout layout = pce::vk::ComputeTileLayout(shape);
        const size_t size = (layout.size + PAGE - 1) / PAGE * PAGE;
        memory->bytes = new (std::align_val_t(PAGE)) u8[size]();
        for (size_t i = 0; i < levels.size(); i++) {
            pce::vk::Tile(layout.levels[i], 4, levels[i].data(), memory->bytes + layout.levels[i].offset);
        }

        nn::gfx::Device* const device = gfx::g_Manager->getDevice();
        nn::gfx::MemoryPoolInfo pool = {};
        pool.SetMemoryPoolProperty(nn::gfx::MemoryPoolProperty_CpuInvisible | nn::gfx::MemoryPoolProperty_GpuCached);
        pool.SetPoolMemory(memory->bytes, size);
        memory->pool.Initialize(device, pool);

        nn::gfx::TextureInfo info = {};
        info.SetDefault();
        info.SetImageStorageDimension(nn::gfx::ImageStorageDimension_2d);
        info.SetGpuAccessFlags(nn::gfx::GpuAccess_Texture);
        info.SetImageFormat(static_cast<nn::gfx::ImageFormat>(FORMAT));
        info.SetWidth(width);
        info.SetHeight(height);
        info.SetMipCount(static_cast<s32>(levels.size()));
        memory->texture.Initialize(device, info, &memory->pool, 0, size);

        nn::gfx::TextureViewInfo view = {};
        view.SetDefault();
        view.SetImageDimension(nn::gfx::ImageDimension_2d);
        view.SetImageFormat(static_cast<nn::gfx::ImageFormat>(FORMAT));
        view.SetTexturePtr(&memory->texture);
        view.EditSubresourceRange().EditArrayRange().SetArrayLength(1);
        view.EditSubresourceRange().EditMipRange().SetMipCount(static_cast<s32>(levels.size()));
        memory->view.Initialize(device, view);
        memory->slot = gfx::g_Manager->registerTextureView(&memory->view);
    }

    ~Texture() { s_Gone.push_back(std::move(memory)); }
};

// ---- Pictures ----

namespace {

/** Gives the clear pixels beside a drawn one its colour, so that no dark line shows where the two are mixed. */
void Bleed(Pixels* rgba, int width, int height) {
    const Pixels from = *rgba;
    const auto at = [width](int x, int y) { return (static_cast<size_t>(y) * width + x) * 4; };
    for (int y = 0; y < height; y++) {
        for (int x = 0; x < width; x++) {
            if (from[at(x, y) + 3] != 0) {
                continue;
            }
            for (int i = 0; i < 9; i++) {
                const int nx = x + i % 3 - 1, ny = y + i / 3 - 1;
                if (nx >= 0 && ny >= 0 && nx < width && ny < height && from[at(nx, ny) + 3] != 0) {
                    memcpy(&(*rgba)[at(x, y)], &from[at(nx, ny)], 3);
                    break;
                }
            }
        }
    }
}

/** White paper `reach` pixels round what is drawn. */
void AddEdge(Pixels* rgba, int width, int height, float reach) {
    const Pixels from = *rgba;
    const int r = static_cast<int>(ceilf(reach));
    for (int y = 0; y < height; y++) {
        for (int x = 0; x < width; x++) {
            uint8_t* const p = &(*rgba)[(static_cast<size_t>(y) * width + x) * 4];
            if (p[3] == 255) {
                continue;
            }
            float nearest = 1e9f;
            for (int dy = -r; dy <= r; dy++) {
                for (int dx = -r; dx <= r; dx++) {
                    const int nx = x + dx, ny = y + dy;
                    if (nx >= 0 && ny >= 0 && nx < width && ny < height && from[(static_cast<size_t>(ny) * width + nx) * 4 + 3] >= 128) {
                        nearest = std::min(nearest, static_cast<float>(dx * dx + dy * dy));
                    }
                }
            }
            const float paper = std::clamp(reach + 0.5f - sqrtf(nearest), 0.0f, 1.0f);
            const float own = p[3] / 255.0f, all = own + paper * (1.0f - own);
            for (int c = 0; c < 3 && all > 0.0f; c++) {
                p[c] = static_cast<uint8_t>((p[c] * own + 246.0f * paper * (1.0f - own)) / all);
            }
            p[3] = static_cast<uint8_t>(all * 255.0f + 0.5f);
        }
    }
}

int GetChoice(const char* key, int low, int high) {
    const int* const value = portSettingsDeclare(key, 0, low, high);
    return value != nullptr ? *value : 0;
}

}  // namespace

std::shared_ptr<const Picture> MakePicture(const uint8_t* rgba, int width, int height, float footX, float footY, float pixel, bool hasEdge) {
    if (rgba == nullptr || width <= 0 || height <= 0 || width > 2048 || height > 2048 || gfx::g_Manager == nullptr) {
        return nullptr;
    }
    // Clear pixels all round: past its border a texture goes on with its last ones.
    const float reach = hasEdge ? std::max(1.5f, 0.09f / pixel) : 0.0f;
    const int margin = 2 + static_cast<int>(ceilf(reach));
    const int w = width + 2 * margin, h = height + 2 * margin;
    Pixels pixels(static_cast<size_t>(w) * h * 4, 0);
    for (int y = 0; y < height; y++) {
        memcpy(&pixels[(static_cast<size_t>(y + margin) * w + margin) * 4], rgba + static_cast<size_t>(y) * width * 4, static_cast<size_t>(width) * 4);
    }
    if (hasEdge) {
        AddEdge(&pixels, w, h, reach);
    }
    Bleed(&pixels, w, h);
    auto picture = std::make_shared<Picture>();
    picture->texture = std::make_shared<Texture>(pixels, w, h);
    picture->left = -(footX + margin) * pixel;
    picture->right = picture->left + w * pixel;
    picture->bottom = -(footY + margin) * pixel;
    picture->top = picture->bottom + h * pixel;
    return picture;
}

float GetSpritePixel() {
    // A sprite's pixel is half a length of the GameCube game, times 0.81 to stand beside its Mario as in Paper Mario 64
    // (that Mario is 21.8 lengths high, this game's about 4).
    return 0.5f * 0.81f * 4.0f / 21.8f;
}

bool ComposeSprite(const Pm64Anim& anim, bool isSmooth, SpriteImage* out) {
    // Each part turned about its own point (x first, then z, then y, as that game does) and seen from the front.
    struct Layer {
        Pixels rgba;
        int width, height;                // the sprite's
        int pixelsAcross, pixelsUp;       // the picture's: a texture pack's can be finer
        float m[2][2], x, y;
    };
    std::vector<Layer> layers;
    int finest = 1;
    float left = 1e9f, right = -1e9f, bottom = 1e9f, top = -1e9f;
    for (int i = 0; i < anim.count; i++) {
        const Pm64Part& part = anim.part[i];
        Layer layer;
        if (part.raster < 0 || !portPm64SpriteRaster(anim.sprite, part.raster, &layer.width, &layer.height, nullptr) || layer.width <= 0 ||
            layer.height <= 0 || layer.width > 512 || layer.height > 512) {
            continue;
        }
        const uint8_t* const own = portPm64SpritePack(anim.sprite, part.raster, part.palette, &layer.pixelsAcross, &layer.pixelsUp);
        if (own != nullptr && layer.pixelsAcross > 0 && layer.pixelsUp > 0) {
            layer.rgba.assign(own, own + static_cast<size_t>(layer.pixelsAcross) * layer.pixelsUp * 4);
            finest = std::max(finest, (layer.pixelsAcross + layer.width - 1) / layer.width);
        } else {
            layer.pixelsAcross = layer.width;
            layer.pixelsUp = layer.height;
            layer.rgba.resize(static_cast<size_t>(layer.width) * layer.height * 4);
            if (!portPm64SpriteRGBA(anim.sprite, part.raster, part.palette, layer.rgba.data())) {
                continue;
            }
        }
        const float turn = 0.017453292f;
        const float sa = sinf(part.rx * turn), ca = cosf(part.rx * turn), sb = sinf(part.ry * turn), cb = cosf(part.ry * turn),
                    sc = sinf(part.rz * turn), cc = cosf(part.rz * turn);
        layer.m[0][0] = cc * cb * part.sx;
        layer.m[0][1] = (sa * sb - ca * sc * cb) * part.sy;
        layer.m[1][0] = sc * part.sx;
        layer.m[1][1] = ca * cc * part.sy;
        layer.x = part.x;
        layer.y = part.y;
        for (int corner = 0; corner < 4; corner++) {
            const float px = static_cast<float>((corner & 1 ? layer.width : 0) - layer.width / 2), py = corner & 2 ? layer.height : 0.0f;
            const float x = layer.x + layer.m[0][0] * px + layer.m[0][1] * py, y = layer.y + layer.m[1][0] * px + layer.m[1][1] * py;
            left = std::min(left, x);
            right = std::max(right, x);
            bottom = std::min(bottom, y);
            top = std::max(top, y);
        }
        layers.push_back(std::move(layer));
    }
    left = floorf(left);
    bottom = floorf(bottom);
    const float across = ceilf(right) - left, up = ceilf(top) - bottom;
    if (layers.empty() || across < 1.0f || up < 1.0f || across > 512.0f || up > 512.0f) {
        return false;
    }
    {
        // The sprite's pixels stay square and sharp: each is several of the texture's.
        int fine = std::max(across, up) <= 128.0f ? 4 : std::max(across, up) <= 256.0f ? 2 : 1;
        while (fine < finest && std::max(across, up) * fine * 2 <= 1024.0f) {
            fine *= 2;
        }
        const int width = static_cast<int>(across) * fine, height = static_cast<int>(up) * fine;
        Pixels& canvas = out->rgba;
        canvas.assign(static_cast<size_t>(width) * height * 4, 0);
        for (const Layer& layer : layers) {
            const float whole = layer.m[0][0] * layer.m[1][1] - layer.m[0][1] * layer.m[1][0];
            if (fabsf(whole) < 1e-3f) {
                continue;  // seen from its edge
            }
            const float finerAcross = static_cast<float>(layer.pixelsAcross) / layer.width, finerUp = static_cast<float>(layer.pixelsUp) / layer.height;
            const bool isMixed = isSmooth || layer.pixelsAcross != layer.width;
            for (int y = 0; y < height; y++) {
                for (int x = 0; x < width; x++) {
                    const float dx = left + (x + 0.5f) / fine - layer.x, dy = bottom + up - (y + 0.5f) / fine - layer.y;
                    const float u = ((layer.m[1][1] * dx - layer.m[0][1] * dy) / whole + layer.width / 2) * finerAcross;
                    const float v = (layer.height - (layer.m[0][0] * dy - layer.m[1][0] * dx) / whole) * finerUp;
                    float color[4] = {};
                    const auto add = [&](int px, int py, float share) {
                        if (px < 0 || py < 0 || px >= layer.pixelsAcross || py >= layer.pixelsUp || share <= 0.0f) {
                            return;
                        }
                        const uint8_t* const p = &layer.rgba[(static_cast<size_t>(py) * layer.pixelsAcross + px) * 4];
                        const float alpha = p[3] / 255.0f * share;
                        color[0] += p[0] * alpha;
                        color[1] += p[1] * alpha;
                        color[2] += p[2] * alpha;
                        color[3] += alpha;
                    };
                    if (isMixed) {
                        const float fu = floorf(u - 0.5f), fv = floorf(v - 0.5f), tu = u - 0.5f - fu, tv = v - 0.5f - fv;
                        for (int k = 0; k < 4; k++) {
                            add(static_cast<int>(fu) + (k & 1), static_cast<int>(fv) + (k >> 1), (k & 1 ? tu : 1.0f - tu) * (k >> 1 ? tv : 1.0f - tv));
                        }
                    } else {
                        add(static_cast<int>(floorf(u)), static_cast<int>(floorf(v)), 1.0f);
                    }
                    if (color[3] <= 0.0f) {
                        continue;
                    }
                    uint8_t* const p = &canvas[(static_cast<size_t>(y) * width + x) * 4];
                    const float under = p[3] / 255.0f * (1.0f - color[3]), all = color[3] + under;
                    for (int c = 0; c < 3; c++) {
                        p[c] = static_cast<uint8_t>(std::clamp((color[c] + p[c] * under) / all, 0.0f, 255.0f));
                    }
                    p[3] = static_cast<uint8_t>(std::min(all, 1.0f) * 255.0f + 0.5f);
                }
            }
        }
        out->width = width;
        out->height = height;
        out->footX = -left * fine;
        out->footY = -bottom * fine;
        out->fine = fine;
    }
    return true;
}

namespace {

/** Sunglasses as this game's characters wear them (host/src/vulkan/shaders/look.glsl): `x` and `y` from -1 to 1 across their box. */
bool GetGlasses(float x, float y, float color[4]) {
    const float side = fabsf(x), lens = (side - 0.54f) / 0.44f;
    // Round below, straight above.
    const float shape = y > 0.0f ? std::max(fabsf(lens), y) : powf(powf(fabsf(lens), 2.6f) + powf(fabsf(y), 2.6f), 1.0f / 2.6f);
    const bool isBar = y > 0.55f && y < 1.0f && side < 1.0f;
    if (shape >= 1.0f && !isBar) {
        return false;
    }
    const float slant = lens + y * 0.8f;
    const bool isGlint = shape < 0.86f && slant > -0.45f && slant < -0.05f;
    color[0] = isGlint ? 107.0f : 9.0f;
    color[1] = isGlint ? 115.0f : 9.0f;
    color[2] = isGlint ? 140.0f : 13.0f;
    color[3] = shape < 0.86f ? 0.94f : 1.0f;
    return true;
}

/** Where a partner's glasses first sit in his picture: across, up, and how wide they are. Paper Cut's places. */
const float PARTNER_GLASSES[PM64_PARTNER_COUNT][3] = {
    {0.0f, 0.0f, 0.0f},    {0.40f, 0.55f, 0.55f}, {0.32f, 0.77f, 0.45f}, {0.40f, 0.54f, 0.38f}, {0.30f, 0.70f, 0.38f},
    {0.45f, 0.54f, 0.42f}, {0.25f, 0.62f, 0.35f}, {0.35f, 0.66f, 0.40f}, {0.40f, 0.60f, 0.45f},
};
const float ANYBODYS_GLASSES[3] = {0.42f, 0.72f, 0.45f};  // while none of his pictures has shown his eyes

int FindPartner(const Pm64Sprite* sprite) {
    const int BATTLE_SPRITE = 8;  // so far behind the one for the field
    for (int partner = 1; partner < PM64_PARTNER_COUNT; partner++) {
        const int own = gPm64PartnerWho[partner].sprite;
        if (sprite == portPm64NpcSprite(own) || sprite == portPm64NpcSprite(own + BATTLE_SPRITE)) {
            return partner;
        }
    }
    return 0;
}

/** Cool Mode: sunglasses over the eyes, `faces` remembers where they were on each sprite. */
void PutGlassesOn(const Pm64Anim& anim, std::unordered_map<const Pm64Sprite*, Pm64Face>* faces, SpriteImage* image) {
    const int partner = FindPartner(anim.sprite);
    const Pm64Anim* const list[] = {&anim};
    float box[4], at[3];
    if (!portPm64AnimFace(list, 1, &(*faces)[anim.sprite], partner == 0, partner != 0 ? PARTNER_GLASSES[partner] : ANYBODYS_GLASSES, box, at, nullptr)) {
        return;
    }
    const float SHAPE = 32.0f / 72.0f;                          // their height by their width
    const float scale = 2.0f * static_cast<float>(image->fine);  // that code counts in half pixels of the sprite
    const float halfWidth = fabsf(box[1] - box[0]) * at[2] * 0.5f * scale, halfHeight = halfWidth * SHAPE;
    float middleX = image->footX + (box[0] + (box[1] - box[0]) * at[0]) * scale;
    const float middleY = static_cast<float>(image->height) - image->footY - (box[2] + (box[3] - box[2]) * at[1]) * scale;
    if (halfWidth < 2.0f || halfWidth > 512.0f) {
        return;
    }
    // They may reach over the picture's sides.
    const int more = static_cast<int>(ceilf(std::max({0.0f, halfWidth - middleX, middleX + halfWidth - static_cast<float>(image->width)})));
    if (more > 0) {
        const int width = image->width + 2 * more;
        Pixels wider(static_cast<size_t>(width) * image->height * 4, 0);
        for (int y = 0; y < image->height; y++) {
            memcpy(&wider[(static_cast<size_t>(y) * width + more) * 4], &image->rgba[static_cast<size_t>(y) * image->width * 4], static_cast<size_t>(image->width) * 4);
        }
        image->rgba = std::move(wider);
        image->width = width;
        image->footX += static_cast<float>(more);
        middleX += static_cast<float>(more);
    }
    const int top = std::max(static_cast<int>(middleY - halfHeight), 0), bottom = std::min(static_cast<int>(ceilf(middleY + halfHeight)), image->height);
    const int left = std::max(static_cast<int>(middleX - halfWidth), 0), right = std::min(static_cast<int>(ceilf(middleX + halfWidth)), image->width);
    for (int y = top; y < bottom; y++) {
        for (int x = left; x < right; x++) {
            float color[4];
            if (!GetGlasses((static_cast<float>(x) + 0.5f - middleX) / halfWidth, (middleY - static_cast<float>(y) - 0.5f) / halfHeight, color)) {
                continue;
            }
            uint8_t* const p = &image->rgba[(static_cast<size_t>(y) * image->width + x) * 4];
            const float under = p[3] / 255.0f * (1.0f - color[3]), all = color[3] + under;
            for (int c = 0; c < 3; c++) {
                p[c] = static_cast<uint8_t>((color[c] * color[3] + p[c] * under) / all);
            }
            p[3] = static_cast<uint8_t>(all * 255.0f + 0.5f);
        }
    }
}

}  // namespace

std::shared_ptr<const Picture> GetSpritePicture(const Pm64Anim& anim, bool isSomebody) {
    struct Known {
        std::shared_ptr<const Picture> picture;
        unsigned used;
    };
    static auto& s_Known = *new std::unordered_map<uint64_t, Known>;  // (never deleted: the game may be gone first)
    static auto& s_Faces = *new std::unordered_map<const Pm64Sprite*, Pm64Face>;
    static unsigned s_Asked = 0, s_Generation = 0;
    if (anim.sprite == nullptr || portPm64Linked() == PM64_NONE) {
        return nullptr;
    }
    if (s_Generation != portPm64Generation()) {
        s_Generation = portPm64Generation();
        s_Known.clear();
        s_Faces.clear();
    }
    const bool isSmooth = GetChoice("pm64_sprite_smooth", 0, 1) != 0, hasEdge = GetChoice("pm64_paper_look", 0, 1) != 0;

    uint64_t key = 14695981039346656037ull;
    const auto mix = [&key](int64_t value) { key = (key ^ static_cast<uint64_t>(value)) * 1099511628211ull; };
    mix(static_cast<int64_t>(reinterpret_cast<intptr_t>(anim.sprite)));
    const bool isCool = isSomebody && pce_GetOption("fun.cool_mode") != 0;
    mix(isCool * 4 + isSmooth * 2 + hasEdge);
    mix(portLinkedTexGeneration());
    for (int i = 0; i < anim.count; i++) {
        const Pm64Part& part = anim.part[i];
        mix(part.raster);
        mix(part.palette);
        for (const float value : {part.x, part.y, part.rx, part.ry, part.rz, part.sx * 8.0f, part.sy * 8.0f}) {
            mix(lroundf(value * 4.0f));
        }
    }
    const auto known = s_Known.find(key);
    if (known != s_Known.end()) {
        known->second.used = ++s_Asked;
        return known->second.picture;
    }

    std::shared_ptr<const Picture> picture;
    SpriteImage image;
    if (ComposeSprite(anim, isSmooth, &image)) {
        if (isCool) {
            PutGlassesOn(anim, &s_Faces, &image);
        }
        picture = MakePicture(image.rgba.data(), image.width, image.height, image.footX, image.footY, GetSpritePixel() / image.fine, hasEdge);
    }
    if (s_Known.size() >= 160) {
        // Half of them go, the ones not asked for the longest time.
        std::vector<std::pair<unsigned, uint64_t>> byUse;
        for (const auto& entry : s_Known) {
            byUse.emplace_back(entry.second.used, entry.first);
        }
        std::sort(byUse.begin(), byUse.end());
        for (size_t i = 0; i < byUse.size() / 2; i++) {
            s_Known.erase(byUse[i].second);
        }
    }
    s_Known[key] = {picture, ++s_Asked};
    return picture;
}

// ---- The paper ----

namespace {

/** The index of the shape on the bone `bone`, or -1. */
int FindShape(const DefaultObj* obj, const char* bone) {
    const nn::g3d::ModelObj& model = obj->m_G3dModel;
    const int index = model.GetSkeleton()->GetResource()->FindBoneIndex(bone);
    for (int i = 0; index >= 0 && i < model.GetShapeCount(); i++) {
        if (model.GetShape(i)->GetResource()->GetBoneIndex() == index) {
            return i;
        }
    }
    return -1;
}

/** Where the bone is in the model as it was put together. */
Vec3 GetPlace(const DefaultObj* obj, int bone) {
    const nn::g3d::ResSkeleton* const skeleton = obj->m_G3dModel.GetSkeleton()->GetResource();
    Vec3 place(0.0f, 0.0f, 0.0f);
    while (bone >= 0 && bone < skeleton->GetBoneCount()) {
        const nn::g3d::ResBone* const res = skeleton->GetBone(bone);
        const nn::util::Float3& move = res->GetTranslate();
        place += Vec3(move.x, move.y, move.z);
        bone = res->GetParentIndex();
    }
    return place;
}

/** The character's paper: turned, grey, gold, its white back, its shadows, how see-through it is. */
void CopyPaper(DefaultObj* to, const DefaultObj* from) {
    to->m_CastShadow = from->m_CastShadow;
    to->m_CastOmniShadow = from->m_CastOmniShadow;
    to->m_DisplayType = from->m_DisplayType;
    to->m_RenderPass = from->m_RenderPass;
    to->m_MenuDrawMode = from->m_MenuDrawMode;
    const auto component = from->m_Components.find(gfx::ModelTranslucentComponent::KIND);
    if (component != from->m_Components.end() && component->second != nullptr) {
        to->setTranslucentOpacity(static_cast<const gfx::ModelTranslucentComponent*>(component->second)->m_Ctrl->m_Opacity);
    }
    if (!to->isPeraChara() || !from->isPeraChara()) {
        return;
    }
    auto* const paper = static_cast<gfx::models::PeraChara*>(to);
    const auto* const own = static_cast<const gfx::models::PeraChara*>(from);
    paper->m_IsFlipped = own->m_IsFlipped;
    paper->m_ShowsWhiteBack = own->m_ShowsWhiteBack;
    paper->m_UsesWhiteBackValue = own->m_UsesWhiteBackValue;
    paper->m_WhiteBackValue = own->m_WhiteBackValue;
    paper->m_Param0f = own->m_Param0f;
    memcpy(paper->m_YFlipBits, own->m_YFlipBits, sizeof(paper->m_YFlipBits));
}

}  // namespace

std::shared_ptr<const Picture> MakeWholePicture(const uint8_t* rgba, int width, int height) {
    if (rgba == nullptr || width <= 0 || height <= 0 || gfx::g_Manager == nullptr) {
        return nullptr;
    }
    auto picture = std::make_shared<Picture>();
    picture->texture = std::make_shared<Texture>(Pixels(rgba, rgba + static_cast<size_t>(width) * height * 4), width, height);
    return picture;
}

void GetTextureRef(const Picture& picture, void* ref) {
    nn::g3d::TextureRef* const to = static_cast<nn::g3d::TextureRef*>(ref);
    to->descriptorSlot = picture.texture->memory->slot;
    to->pTextureView = &picture.texture->memory->view;
}

void SetTexture(DefaultObj* obj, const char* name, const Picture& picture) {
    nn::g3d::TextureRef ref;
    ref.descriptorSlot = picture.texture->memory->slot;
    ref.pTextureView = &picture.texture->memory->view;
    for (int i = 0; i < obj->m_G3dModel.GetMaterialCount(); i++) {
        nn::g3d::MaterialObj* const material = obj->m_G3dModel.GetMaterial(i);
        for (int j = 0; j < material->GetResource()->GetTextureCount(); j++) {
            if (strcmp(material->GetResource()->GetTextureName(j), name) == 0) {
                material->SetTexture(j, ref);
            }
        }
    }
}

void SetMaterialTextures(DefaultObj* obj, const char* name, const Picture& picture) {
    nn::g3d::TextureRef ref;
    ref.descriptorSlot = picture.texture->memory->slot;
    ref.pTextureView = &picture.texture->memory->view;
    for (int i = 0; i < obj->m_G3dModel.GetMaterialCount(); i++) {
        nn::g3d::MaterialObj* const material = obj->m_G3dModel.GetMaterial(i);
        if (strcmp(material->GetResource()->GetName(), name) == 0) {
            for (int j = 0; j < material->GetResource()->GetTextureCount(); j++) {
                material->SetTexture(j, ref);
            }
        }
    }
}

bool PaperPiece::Prepare(DefaultObj* obj) {
    const int shape = FindShape(obj, PAPER_PIECE);
    if (shape < 0) {
        return false;
    }
    for (size_t i = 0; i < obj->m_Shapes.size(); i++) {
        obj->m_Shapes[i]->m_Visible = static_cast<int>(i) == shape;
    }
    // As the model's file has it, a middle and how far it reaches from there. (The boxes of the shape itself are where it
    // stood at the last picture, and a model just made has none yet.)
    const size_t BOUNDS = 0x38;  // in nn::g3d::ResShape
    const float* bounds;
    const nn::g3d::ResShape* const res = obj->m_G3dModel.GetShape(shape)->GetResource();
    memcpy(&bounds, reinterpret_cast<const char*>(res) + BOUNDS, sizeof(bounds));
    if (bounds == nullptr) {
        return false;
    }
    bounds += 6 * res->GetSubMeshCount();  // a box for each part of the shape, then the one round all
    const Vec3 place = GetPlace(obj, res->GetBoneIndex());
    m_Min = Vec3(bounds[0] - bounds[3], bounds[1] - bounds[4], bounds[2] - bounds[5]) + place;
    m_Max = Vec3(bounds[0] + bounds[3], bounds[1] + bounds[4], bounds[2] + bounds[5]) + place;
    return m_Max.get_x() > m_Min.get_x() && m_Max.get_y() > m_Min.get_y();
}

bool PaperPiece::Put(DefaultObj* obj, const std::shared_ptr<const Picture>& picture, Vec3* scale, Vec3* move) {
    if (obj == nullptr) {
        return false;
    }
    if (m_Obj != obj) {
        m_Obj = obj;
        m_Picture.reset();
        m_IsGood = Prepare(obj);
    }
    if (!m_IsGood) {
        return false;
    }
    if (m_Picture != picture) {
        SetTexture(obj, PAPER_TEXTURE, *picture);
        m_Picture = picture;
    }
    const float x = (picture->right - picture->left) / (m_Max.get_x() - m_Min.get_x());
    const float y = (picture->top - picture->bottom) / (m_Max.get_y() - m_Min.get_y());
    *scale = Vec3(x, y, 1.0f);
    *move = Vec3(picture->left - m_Min.get_x() * x, picture->bottom - m_Min.get_y() * y, -m_Min.get_z());
    return true;
}

struct StandIn::State {
    bool isBattle;
    std::unique_ptr<Figure> figure;
    PaperPiece paper;
    Vec3 scale, move;  // of the figure with the picture that it has
    // The character's pieces that are hidden, and which of them were shown before.
    const Model* hidden = nullptr;
    std::vector<std::vector<bool>> wereShown;

    /** All that there are: two can stand for one character for a moment, when one look follows another. */
    static std::vector<State*>& GetStates() {
        static auto& s_States = *new std::vector<State*>;
        return s_States;
    }

    /** The model is still there: it takes the figure with it when it goes (figure.h). */
    bool IsHidden() const { return hidden != nullptr && figure != nullptr && !figure->isGone() && figure->getHost() == hidden; }

    void Restore() {
        const bool isStillTaken = std::any_of(GetStates().begin(), GetStates().end(), [this](const State* other) {
            return other != this && other->IsHidden() && other->hidden == hidden;
        });
        if (IsHidden() && !isStillTaken) {
            for (size_t i = 0; i < wereShown.size(); i++) {
                DefaultObj* const obj = GetObj(hidden, i);
                for (size_t k = 0; obj != nullptr && k < wereShown[i].size() && k < obj->m_Shapes.size(); k++) {
                    obj->m_Shapes[k]->m_Visible = wereShown[i][k];
                }
            }
        }
        hidden = nullptr;
        wereShown.clear();
    }

    void Hide(const Model* character) {
        if (!IsHidden()) {
            wereShown.clear();
            // (another look has hidden him already: what it found is what he goes back to)
            for (const State* const other : GetStates()) {
                if (other != this && other->IsHidden() && other->hidden == character) {
                    wereShown = other->wereShown;
                }
            }
        }
        hidden = character;
        // (a model can get more of them while it is shown)
        for (size_t i = 0; i < character->m_Objs.size(); i++) {
            DefaultObj* const obj = GetObj(character, i);
            if (i >= wereShown.size()) {
                wereShown.emplace_back();
                for (size_t k = 0; obj != nullptr && k < obj->m_Shapes.size(); k++) {
                    wereShown[i].push_back(obj->m_Shapes[k]->m_Visible);
                }
            }
            for (size_t k = 0; obj != nullptr && k < obj->m_Shapes.size(); k++) {
                obj->m_Shapes[k]->m_Visible = false;
            }
        }
    }
};

StandIn::StandIn(bool isBattle) : m_State(new State{isBattle}) { State::GetStates().push_back(m_State.get()); }

StandIn::~StandIn() {
    m_State->Restore();
    std::vector<State*>& states = State::GetStates();
    states.erase(std::find(states.begin(), states.end(), m_State.get()));
}

bool StandIn::IsTaken(const Model* character) const {
    return character != nullptr && std::any_of(State::GetStates().begin(), State::GetStates().end(), [&](const State* other) {
               return other != m_State.get() && other->IsHidden() && other->hidden == character;
           });
}

bool StandIn::Hold(Model* character, const std::shared_ptr<const Picture>& picture) {
    State& state = *m_State;
    if (state.figure != nullptr && (state.figure->isGone() || state.figure->getHost() != character)) {
        state.Restore();
        state.figure.reset();
    }
    if (character == nullptr || picture == nullptr) {
        state.Restore();
        if (state.figure != nullptr) {
            state.figure->show(false);
        }
        return false;
    }
    if (state.figure == nullptr) {
        state.figure = std::make_unique<Figure>(character, std::vector<std::string>{PAPER_FILE}, state.isBattle);
        state.paper = PaperPiece();
    }
    if (state.figure->build()) {
        state.paper = PaperPiece();
    }
    // (until the paper is there, he is himself)
    return state.figure->getModel() != nullptr && character->hasCurrentObj() &&
           state.paper.Put(GetObj(state.figure->getModel(), 0), picture, &state.scale, &state.move);
}

void StandIn::Update(Model* character, const std::shared_ptr<const Picture>& picture) {
    if (!Hold(character, picture)) {
        return;
    }
    State& state = *m_State;
    state.Hide(character);
    state.figure->show(character->m_Visible);
    if (!character->m_Visible) {
        return;
    }
    CopyPaper(GetObj(state.figure->getModel(), 0), character->getObj());
    character->getSrt().update();
    state.figure->setPlace(Mtx43::MakeScale(state.scale) * Mtx43::MakeTranslation(state.move) * Mtx43(character->getSrt().m_WorldMatrix._m));
}

void StandIn::Stand(Model* beside, const std::shared_ptr<const Picture>& picture, const Vec3& foot, float length, float turn) {
    if (!Hold(beside, picture)) {
        return;
    }
    State& state = *m_State;
    state.figure->show(true);
    state.figure->setPlace(Mtx43::MakeScale(state.scale) * Mtx43::MakeTranslation(state.move) * Mtx43::MakeScale(Vec3(length, length, length)) * Mtx43::MakeRotation(Vec3(0.0f, turn, 0.0f)) * Mtx43::MakeTranslation(foot));
}

void StandIn::Stand(Model* beside, const std::shared_ptr<const Picture>& picture, const Mtx43& place, float opacity) {
    if (!Hold(beside, picture)) {
        return;
    }
    State& state = *m_State;
    state.figure->show(true);
    GetObj(state.figure->getModel(), 0)->setTranslucentOpacity(opacity);
    state.figure->setPlace(Mtx43::MakeScale(state.scale) * Mtx43::MakeTranslation(state.move) * place);
}

// ---- What he does ----

const char* GetAnimeName(const Model* character) {
    if (character == nullptr || !character->hasCurrentObj()) {
        return "";
    }
    const DefaultObj* const obj = character->getObj();
    const gfx::ModelAnim* const anime = obj->m_AnimSet != nullptr ? obj->m_AnimSet->getAnime(0) : nullptr;
    return anime != nullptr && anime->m_Name != nullptr ? anime->m_Name : "";
}

Doing GetDoing(const Model* character) {
    static const struct {
        const char* part;
        Doing doing;
    } NAMES[] = {
        {"Walk", DOING_WALK},     {"Run", DOING_RUN},       {"Fall", DOING_FALL},     {"Land", DOING_IDLE},     {"JumpB", DOING_FALL},
        {"JumpA2", DOING_FALL},   {"Jump", DOING_JUMP},     {"Talk", DOING_TALK},     {"Damage", DOING_HURT},   {"Bound", DOING_HURT},
        {"Crash", DOING_HURT},    {"Surprise", DOING_JUMP}, {"Dead", DOING_DEAD},     {"Tired", DOING_TIRED},   {"Sleep", DOING_SLEEP},
        {"Dizzy", DOING_DIZZY},   {"Confu", DOING_DIZZY},   {"Guard", DOING_GUARD},   {"Appeal", DOING_APPEAL}, {"Item", DOING_ITEM},
        {"Happy", DOING_GLAD},    {"Joy", DOING_GLAD},      {"Win", DOING_GLAD},      {"Victory", DOING_GLAD},  {"Cheer", DOING_GLAD},
        {"Attack", DOING_ACT},    {"Kiss", DOING_ACT},      {"Fire", DOING_BURN},     {"Burn", DOING_BURN},     {"Freeze", DOING_STILL},
        {"Stop", DOING_IDLE},
    };
    const char* const name = GetAnimeName(character);
    for (const auto& known : NAMES) {
        if (strstr(name, known.part) != nullptr) {
            return known.doing;
        }
    }
    return DOING_IDLE;
}

// ---- The frame ----

namespace {
std::vector<void (*)()>& GetFunctions() {
    static std::vector<void (*)()> s_Functions;
    return s_Functions;
}
}  // namespace

AfterWorld::AfterWorld(void (*run)()) { GetFunctions().push_back(run); }

}  // namespace linked

void pce_UpdateLinked() {
    for (void (*const run)() : linked::GetFunctions()) {
        run();
    }
    for (auto it = linked::s_Gone.begin(); it != linked::s_Gone.end();) {
        if (*it != nullptr && --(*it)->framesLeft > 0) {
            ++it;
            continue;
        }
        if (*it != nullptr) {
            linked::Delete(**it);
        }
        it = linked::s_Gone.erase(it);
    }
}
