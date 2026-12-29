// The buttons that are pictures of their own in battle: the round keys of the action commands, the two signs beside Mario ("X", "Y")
// and the one of the audience. While player 1 plays with another controller or the keys, the place where the graphics card finds
// such a texture holds another picture; the texture itself stays, so the game's own is back as soon as it is wanted.
#include <string.h>

#include <algorithm>
#include <map>
#include <memory>
#include <mutex>
#include <new>
#include <string>
#include <vector>

#include "../../host/src/vulkan/tiling.h"
#include "../mods/loaded_textures.h"
#include "framework/kit.h"
#include "gfx/manager.h"
#include "nn/gfx/gfx_Texture.h"
#include "paper_cut/comfort_prompts.h"
#include "paper_cut/game_pictures.h"
#include "wld/btl/battle.h"

namespace {

using pce::paper_cut::GetButtonLook;

const size_t PAGE = 0x1000;  // the graphics memory begins and ends on one

/** A picture of ours. Kept until the program ends: a frame that is still being drawn may show it. */
struct Picture {
    nn::gfx::MemoryPool pool;
    nn::gfx::Texture texture;
    nn::gfx::TextureView view;
};

std::unique_ptr<Picture> MakePicture(const std::vector<u8>& rgba, int width, int height) {
    std::unique_ptr<Picture> picture(new Picture);
    pce::vk::TextureShape shape;
    shape.width = static_cast<uint32_t>(width);
    shape.height = static_cast<uint32_t>(height);
    shape.levels = 1;
    shape.blockBytes = 4;
    const pce::vk::TileLayout layout = pce::vk::ComputeTileLayout(shape);
    const size_t size = (layout.size + PAGE - 1) / PAGE * PAGE;
    u8* const bytes = new (std::align_val_t(PAGE)) u8[size]();
    pce::vk::Tile(layout.levels[0], 4, rgba.data(), bytes + layout.levels[0].offset);

    nn::gfx::Device* const device = gfx::g_Manager->getDevice();
    nn::gfx::MemoryPoolInfo pool = {};
    pool.SetMemoryPoolProperty(nn::gfx::MemoryPoolProperty_CpuInvisible | nn::gfx::MemoryPoolProperty_GpuCached);
    pool.SetPoolMemory(bytes, size);
    picture->pool.Initialize(device, pool);
    nn::gfx::TextureInfo info = {};
    info.SetDefault();
    info.SetImageStorageDimension(nn::gfx::ImageStorageDimension_2d);
    info.SetGpuAccessFlags(nn::gfx::GpuAccess_Texture);
    info.SetImageFormat(nn::gfx::ImageFormat_R8_G8_B8_A8_Unorm);
    info.SetWidth(width);
    info.SetHeight(height);
    info.SetMipCount(1);
    picture->texture.Initialize(device, info, &picture->pool, 0, size);
    nn::gfx::TextureViewInfo view = {};
    view.SetDefault();
    view.SetImageDimension(nn::gfx::ImageDimension_2d);
    view.SetImageFormat(nn::gfx::ImageFormat_R8_G8_B8_A8_Unorm);
    view.SetTexturePtr(&picture->texture);
    view.EditSubresourceRange().EditArrayRange().SetArrayLength(1);
    view.EditSubresourceRange().EditMipRange().SetMipCount(1);
    picture->view.Initialize(device, view);
    return picture;
}

/** The picture `top` laid over `under` with its middle at (x, y). */
void Lay(std::vector<u8>* under, int width, int height, const std::vector<u8>& top, int topWidth, int topHeight, int x, int y) {
    for (int row = 0; row < topHeight; row++) {
        for (int column = 0; column < topWidth; column++) {
            const int toX = x - topWidth / 2 + column, toY = y - topHeight / 2 + row;
            if (toX < 0 || toY < 0 || toX >= width || toY >= height) {
                continue;
            }
            const u8* const from = &top[(size_t(row) * topWidth + column) * 4];
            u8* const to = &(*under)[(size_t(toY) * width + toX) * 4];
            const int share = from[3];
            for (int i = 0; i < 3; i++) {
                to[i] = static_cast<u8>((from[i] * share + to[i] * (255 - share)) / 255);
            }
            to[3] = static_cast<u8>(std::max<int>(to[3], share));
        }
    }
}

/** The round keys: their textures end with a number, the same one for the key's letter, its ground, its side and its glow. */
const struct {
    const char* number;
    int button;  // in pce::input::Button
} KEYS[] = {{"1", 0}, {"2", 1}, {"3", 2}, {"4", 3}, {"5", 8}, {"6", 9}};
const char* const KEY_PARTS[] = {"Key_Type.", "Key_Base_Color.", "Key_Base_Sub.", "Key_Glow."};
const int KEY_SIZE = 100;

/** The signs: a texture with a button on it, whose middle and size are measured on the game's picture. */
const struct {
    const char* texture;
    const char* path;  // for GetIconByName
    int button, width, height, x, y, size;
} SIGNS[] = {
    {"ActionXY_X", "battle/Action_XY/ActionXY_X", 2, 250, 100, 125, 51, 50},
    {"ActionXY_Y", "battle/Action_XY/ActionXY_Y", 3, 250, 100, 125, 51, 50},
    {"Acrobat_Icon", "battle/Acrobat_Icon/Acrobat_Icon", 0, 80, 80, 40, 37, 44},
};

/** The button as it is drawn, for a side of the cross the cross with that side lit: its words would be too small to read. */
std::vector<u8> DrawButton(GlyphSpec spec, const std::string& label, int width, int height) {
    const char* const SIDES[] = {"D-pad left", "D-pad up", "D-pad right", "D-pad down"};
    for (int side = 0; side < 4; side++) {
        if (spec.face != GlyphFace::Other || label != SIDES[side]) {
            continue;
        }
        spec.face = GlyphFace::DPad;
        spec.label = nullptr;
        std::vector<u8> cross = drawButtonGlyph(spec, width, height);
        for (int y = 0; y < height; y++) {
            for (int x = 0; x < width; x++) {
                const int right = x * 2 - width, down = y * 2 - height;
                const int out = side == 0 ? -right : side == 1 ? -down : side == 2 ? right : down;  // from the middle, towards the side
                const int aside = abs(side % 2 == 0 ? down : right);
                u8* const pixel = &cross[(size_t(y) * width + x) * 4];
                if (out > aside && pixel[0] > 60) {
                    pixel[0] = pixel[1] = pixel[2] = 255;
                }
            }
        }
        return cross;
    }
    return drawButtonGlyph(spec, width, height);
}

/** The letters that the Xbox controller has on its four buttons are the game's own, on other sides. */
bool HasGameLetters(GlyphStyle style, const GlyphSpec& spec) {
    return style != GlyphStyle::Keyboard && style != GlyphStyle::PlayStation && spec.face <= GlyphFace::North;
}

std::string GetName(GlyphStyle style, const GlyphSpec& spec, const std::string& label) {
    return std::to_string(static_cast<int>(style)) + " " + std::to_string(static_cast<int>(spec.face)) + " " + label;
}

/** Our picture of a button for a round key; null: nothing is set for it. */
nn::gfx::TextureView* GetKey(GlyphStyle style, GlyphSpec spec, const std::string& label) {
    static std::map<std::string, std::unique_ptr<Picture>> s_Pictures;
    if (label.empty() && (style == GlyphStyle::Keyboard || spec.face == GlyphFace::Other)) {
        return nullptr;
    }
    std::unique_ptr<Picture>& picture = s_Pictures[GetName(style, spec, label)];
    if (picture == nullptr) {
        spec.label = label.empty() ? nullptr : label.c_str();
        picture = MakePicture(DrawButton(spec, label, KEY_SIZE, KEY_SIZE), KEY_SIZE, KEY_SIZE);
    }
    return &picture->view;
}

/** The game's sign with our button in the place of its letter; null while the game's picture isn't read. */
nn::gfx::TextureView* GetSign(size_t sign, GlyphStyle style, GlyphSpec spec, const std::string& label) {
    static std::map<std::string, std::unique_ptr<Picture>> s_Pictures;
    const auto& known = SIGNS[sign];
    if (label.empty() && (style == GlyphStyle::Keyboard || spec.face == GlyphFace::Other)) {
        return nullptr;
    }
    std::unique_ptr<Picture>& picture = s_Pictures[std::to_string(sign) + " " + GetName(style, spec, label)];
    if (picture == nullptr) {
        int width = 0, height = 0;
        const auto own = pce::paper_cut::GetIconByName(known.path, known.width, &width, &height);
        if (own == nullptr || width != known.width || height != known.height) {
            return nullptr;
        }
        std::vector<u8> whole = *own;
        spec.label = label.empty() ? nullptr : label.c_str();
        // A key with a long name is wider than the round letter.
        const int buttonWidth = label.size() > 1 && style == GlyphStyle::Keyboard ? std::min(known.size + 12 * static_cast<int>(label.size()), known.size * 2) : known.size;
        Lay(&whole, width, height, DrawButton(spec, label, buttonWidth, known.size), buttonWidth, known.size, known.x, known.y);
        picture = MakePicture(whole, width, height);
    }
    return &picture->view;
}

/** Shows `view` wherever the game shows the texture `name`; null: its own picture. */
void Show(const std::string& name, nn::gfx::TextureView* view) {
    nn::gfx::ResTexture* const texture = pce_FindLoadedTexture(name.c_str());
    if (texture == nullptr) {
        return;
    }
    gfx::Manager* const manager = gfx::g_Manager;
    std::lock_guard<nn::os::Mutex> lock(manager->m_DescriptorMutex);
    const auto slot = manager->m_TextureViewSlots.find(texture->GetTextureView());
    if (slot != manager->m_TextureViewSlots.end()) {
        manager->m_TexturePool.BeginUpdate();
        manager->m_TexturePool.SetTextureView(slot->second, view != nullptr ? view : texture->GetTextureView());
        manager->m_TexturePool.EndUpdate();
    }
}

void ShowAll(bool isOther, GlyphStyle style) {
    for (const auto& key : KEYS) {
        std::string label;
        const GlyphSpec spec = isOther ? GetButtonLook(key.button, style, &label) : GlyphSpec();
        for (const char* part : KEY_PARTS) {
            nn::gfx::TextureView* view = nullptr;
            if (isOther && HasGameLetters(style, spec)) {
                const char* const LETTERS[] = {"1", "2", "3", "4"};  // south, east, west, north: A, B, X, Y
                nn::gfx::ResTexture* const other = pce_FindLoadedTexture((part + std::string(LETTERS[static_cast<int>(spec.face)])).c_str());
                view = other != nullptr ? other->GetTextureView() : nullptr;
            } else if (isOther && part == KEY_PARTS[0]) {
                view = GetKey(style, spec, label);
            }
            Show(part + std::string(key.number), view);
        }
    }
    for (size_t i = 0; i < sizeof(SIGNS) / sizeof(SIGNS[0]); i++) {
        std::string label;
        const GlyphSpec spec = isOther ? GetButtonLook(SIGNS[i].button, style, &label) : GlyphSpec();
        Show(SIGNS[i].texture, isOther ? GetSign(i, style, spec, label) : nullptr);
    }
}

/** The layouts come and go with the battle, and a loaded one has its own pictures again: so it is said anew, a few times a second. */
pce::features::EachFrame s_Frame([] {
    const int INTERVAL = 10;
    static int s_Wait = 0;
    static GlyphStyle s_Style = GlyphStyle::Switch;
    if (wld::btl::g_BattleWork == nullptr || !wld::btl::g_BattleWork->m_Active || gfx::g_Manager == nullptr) {
        s_Wait = 0;
        return;
    }
    GlyphStyle style = GlyphStyle::Switch;
    if (!pce::paper_cut::GetPromptStyle(&style)) {
        style = GlyphStyle::Switch;
    }
    if (style == s_Style && (style == GlyphStyle::Switch || --s_Wait > 0)) {
        return;
    }
    s_Style = style;
    s_Wait = INTERVAL;
    ShowAll(style != GlyphStyle::Switch, style);
});

}  // namespace
