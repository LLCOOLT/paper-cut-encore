// Paper Cut's "Button prompts" in every text of the game: its messages, the keys at the edge of its menus, its windows. The game
// writes a button as a character of its font of button pictures; here that font is asked through one of ours, which has another
// picture for it while player 1 plays with another controller or the keys. As in the game the pictures take the text's colour.

#include <math.h>
#include <string.h>

#include <algorithm>
#include <map>
#include <memory>
#include <new>
#include <string>
#include <utility>
#include <vector>

#include "../../host/src/vulkan/tiling.h"
#include "button_pictures.h"
#include "font/font_file.h"
#include "font/manager.h"
#include "framework/kit.h"
#include "gfx/manager.h"
#include "nn/gfx/gfx_Texture.h"
#include "paper_cut/comfort_prompts.h"
#include "port/tr.h"

namespace {

using nn::font::Glyph;

const size_t PAGE = 0x1000;  // the graphics memory begins and ends on one
const s32 BUTTON_FONT = 7;

/** The characters of the buttons, filled (in brackets the outlined ones), and each one's place in pce::input::Button. */
const struct {
    u32 filled, outlined;
    int button;
} CODES[] = {
    {0xe0e0, 0xe0a0, 0}, {0xe0e1, 0xe0a1, 1},  {0xe0e2, 0xe0a2, 2},  {0xe0e3, 0xe0a3, 3},  {0xe104, 0xe0c4, 4},   {0xe105, 0xe0c5, 5},
    {0xe0e4, 0xe0a4, 6}, {0xe0e5, 0xe0a5, 7},  {0xe0e6, 0xe0a6, 8},  {0xe0e7, 0xe0a7, 9},  {0xe0ef, 0xe0b3, 10},  {0xe0f0, 0xe0b4, 11},
    {0xe0f1, 0xe0b5, 10}, {0xe0f2, 0xe0b6, 11}, {0xe0ed, 0xe0b1, 12}, {0xe0eb, 0xe0af, 13}, {0xe0ee, 0xe0b2, 14}, {0xe0ec, 0xe0b0, 15},
};

/** A picture of ours. Kept until the program ends: a text on the screen may still show it. */
struct Picture {
    const void* reserved[4] = {};
    nn::gfx::DescriptorSlot slot;  // (where the game's text pane reads it: sdk/src/font/internal.h, TextureObject)
    int width = 0, height = 0, sheetWidth = 0, sheetHeight = 0;
    nn::gfx::MemoryPool pool;
    nn::gfx::Texture texture;
    nn::gfx::TextureView view;
};

/** The drawn button as the game's pictures are: the button covered, its letter left out. */
std::vector<u8> GetCoverage(const std::vector<uint8_t>& rgba) {
    const size_t count = rgba.size() / 4;
    const auto getLight = [&rgba](size_t i) { return (rgba[i * 4] * 3 + rgba[i * 4 + 1] * 6 + rgba[i * 4 + 2]) / 10; };
    int often[16] = {};
    for (size_t i = 0; i < count; i++) {
        often[getLight(i) / 16] += rgba[i * 4 + 3] > 250 ? 1 : 0;
    }
    const int ground = static_cast<int>(std::max_element(often, often + 16) - often) * 16 + 8;
    int most = 1;
    for (size_t i = 0; i < count; i++) {
        most = rgba[i * 4 + 3] > 250 ? std::max(most, abs(getLight(i) - ground)) : most;
    }
    std::vector<u8> coverage(count);
    for (size_t i = 0; i < count; i++) {
        const f32 letter = std::max(static_cast<f32>(abs(getLight(i) - ground) - 8) / most, 0.0f) * 1.3f;
        coverage[i] = static_cast<u8>(rgba[i * 4 + 3] * (1.0f - std::min(letter, 1.0f)) + 0.5f);
    }
    return coverage;
}

std::unique_ptr<Picture> MakePicture(const pce::button_prompts::Look& look, int height) {
    int width;
    const std::vector<u8> coverage = pce::button_prompts::DrawLook(look, height, &width);
    std::unique_ptr<Picture> picture(new Picture);
    picture->width = width;
    picture->height = height;
    picture->sheetWidth = (width + 2 + 15) / 16 * 16;
    picture->sheetHeight = (height + 2 + 15) / 16 * 16;
    // With a clear line round it, and upside down, as the fonts' sheets are.
    std::vector<u8> sheet(size_t(picture->sheetWidth) * picture->sheetHeight);
    for (int row = 0; row < height; row++) {
        memcpy(&sheet[size_t(picture->sheetHeight - 2 - row) * picture->sheetWidth + 1], &coverage[size_t(row) * width], width);
    }
    pce::vk::TextureShape shape;
    shape.width = static_cast<uint32_t>(picture->sheetWidth);
    shape.height = static_cast<uint32_t>(picture->sheetHeight);
    shape.levels = 1;
    shape.blockBytes = 1;
    const pce::vk::TileLayout layout = pce::vk::ComputeTileLayout(shape);
    const size_t size = (layout.size + PAGE - 1) / PAGE * PAGE;
    u8* const bytes = new (std::align_val_t(PAGE)) u8[size]();
    pce::vk::Tile(layout.levels[0], 1, sheet.data(), bytes + layout.levels[0].offset);

    nn::gfx::Device* const device = gfx::g_Manager->getDevice();
    nn::gfx::MemoryPoolInfo pool = {};
    pool.SetMemoryPoolProperty(nn::gfx::MemoryPoolProperty_CpuInvisible | nn::gfx::MemoryPoolProperty_GpuCached);
    pool.SetPoolMemory(bytes, size);
    picture->pool.Initialize(device, pool);
    nn::gfx::TextureInfo info = {};
    info.SetDefault();
    info.SetImageStorageDimension(nn::gfx::ImageStorageDimension_2d);
    info.SetGpuAccessFlags(nn::gfx::GpuAccess_Texture);
    info.SetImageFormat(nn::gfx::ImageFormat_R8_Unorm);
    info.SetWidth(picture->sheetWidth);
    info.SetHeight(picture->sheetHeight);
    info.SetMipCount(1);
    picture->texture.Initialize(device, info, &picture->pool, 0, size);
    // The same view as the fonts' sheets have: white, with the picture as alpha, and an array.
    nn::gfx::TextureViewInfo view = {};
    view.SetDefault();
    view.SetImageDimension(nn::gfx::ImageDimension_2dArray);
    view.SetImageFormat(nn::gfx::ImageFormat_R8_Unorm);
    const auto one = static_cast<nn::gfx::ChannelMapping>(1), red = static_cast<nn::gfx::ChannelMapping>(2);
    view.SetChannelMapping(one, one, one, red);
    view.SetTexturePtr(&picture->texture);
    view.EditSubresourceRange().EditArrayRange().SetArrayLength(1);
    view.EditSubresourceRange().EditMipRange().SetMipCount(1);
    picture->view.Initialize(device, view);
    picture->slot = gfx::g_Manager->registerTextureView(&picture->view);
    return picture;
}

/** The game's font of button pictures, with those of player 1's controller. All else it answers as the game's. */
class ButtonFont : public nn::font::Font {
public:
    const nn::font::Font* m_Own = nullptr;

    int GetWidth() const override { return m_Own->GetWidth(); }
    int GetHeight() const override { return m_Own->GetHeight(); }
    int GetAscent() const override { return m_Own->GetAscent(); }
    int GetDescent() const override { return m_Own->GetDescent(); }
    int GetMaxCharWidth() const override { return m_Own->GetMaxCharWidth(); }
    int GetType() const override { return m_Own->GetType(); }
    int GetTextureFormat() const override { return m_Own->GetTextureFormat(); }
    int GetLineFeed() const override { return m_Own->GetLineFeed(); }
    int GetBaselinePos() const override { return m_Own->GetBaselinePos(); }
    int GetCharacterCode() const override { return m_Own->GetCharacterCode(); }
    int GetKerning(uint32_t c0, uint32_t c1) const override { return m_Own->GetKerning(c0, c1); }
    bool HasGlyph(uint32_t c) const override { return m_Own->HasGlyph(c); }
    bool IsBorderEffectEnabled() const override { return m_Own->IsBorderEffectEnabled(); }

    int GetCharWidth(uint32_t c) const override {
        Glyph glyph;
        return find(c, &glyph) ? glyph.charWidth : m_Own->GetCharWidth(c);
    }
    bool GetGlyph(Glyph* glyph, uint32_t c) const override { return find(c, glyph) || m_Own->GetGlyph(glyph, c); }

private:
    static bool find(uint32_t code, Glyph* glyph);
};

ButtonFont s_Font;

bool ButtonFont::find(uint32_t code, Glyph* glyph) {
    pce::button_prompts::Look look;
    if (!pce::button_prompts::FindLook(code, &look)) {
        return false;
    }
    if (look.code != 0) {
        return s_Font.m_Own->GetGlyph(glyph, look.code);
    }
    if (!s_Font.m_Own->GetGlyph(glyph, (code & 0xffe0) == 0xe0a0 || (code & 0xffe0) == 0xe0c0 ? 0xe0a0 : 0xe0e0) || glyph->cellHeight == 0) {
        return false;
    }
    static std::map<std::string, std::unique_ptr<Picture>> s_Pictures;
    std::unique_ptr<Picture>& picture = s_Pictures[look.name + " " + std::to_string(glyph->cellHeight)];
    if (picture == nullptr) {
        picture = MakePicture(look, glyph->cellHeight);
    }
    glyph->charWidth = static_cast<u16>(glyph->charWidth - glyph->glyphWidth + picture->width);
    glyph->glyphWidth = glyph->widthsPad = static_cast<u16>(picture->width);
    glyph->texWidth = static_cast<u16>(picture->sheetWidth);
    glyph->texHeight = static_cast<u16>(picture->sheetHeight);
    glyph->cellX = glyph->cellY = 1;
    glyph->sheetIndex = 0;
    glyph->pTextureObject = picture.get();
    return true;
}

/** Puts our font before the game's own, wherever a pair of fonts has that one first; the game sets the pairs anew at times. */
pce::features::EachFrame s_Frame([] {
    font::Manager* const fonts = font::g_Manager;
    GlyphStyle style;
    if (fonts == nullptr || !fonts->m_IsReady || fonts->m_Files[BUTTON_FONT] == nullptr ||
        (s_Font.m_Own == nullptr && (!pce::paper_cut::GetPromptStyle(&style) || style == GlyphStyle::Switch) &&
         pce::paper_cut::GetConsoleButton(0) == 0 && pce::paper_cut::GetConsoleButton(1) == 1)) {
        return;
    }
    nn::font::Font* const own = fonts->m_Files[BUTTON_FONT]->getFont();
    s_Font.m_Own = own;
    for (s32 i = 0; i < font::Manager::PAIR_FONT_COUNT; i++) {
        nn::font::Font* first;
        memcpy(&first, fonts->pairFont(i).storage_08 + 8, sizeof(first));
        if (first == own) {
            first = &s_Font;
            memcpy(fonts->pairFont(i).storage_08 + 8, &first, sizeof(first));
        }
    }
});

}  // namespace

bool pce::button_prompts::FindLook(u32 code, Look* look) {
    GlyphStyle style;
    if (code < 0xe0a0 || code > 0xe105) {
        return false;
    }
    const auto* const known = std::find_if(std::begin(CODES), std::end(CODES), [code](const auto& one) { return one.filled == code || one.outlined == code; });
    if (known == std::end(CODES)) {
        return false;
    }
    const bool isFilled = code == known->filled;
    look->code = 0;
    if (!pce::paper_cut::GetPromptStyle(&style) || style == GlyphStyle::Switch) {
        const int button = pce::paper_cut::GetConsoleButton(known->button);
        look->code = isFilled ? CODES[button].filled : CODES[button].outlined;
        return button != known->button;
    }
    look->spec = pce::paper_cut::GetButtonLook(known->button, style, &look->label);
    const bool isKey = style == GlyphStyle::Keyboard;
    if ((isKey || look->spec.face == GlyphFace::Other) && look->label.empty()) {
        return false;  // nothing is set for it: the game's own tells what it is
    }
    if (!isKey && style != GlyphStyle::PlayStation && look->spec.face <= GlyphFace::North) {
        // The game has these letters itself, on other sides of the controller: south, east, west, north are A, B, X, Y.
        look->code = (isFilled ? 0xe0e0u : 0xe0a0u) + static_cast<u32>(look->spec.face);
        return true;
    }
    if (!isKey) {
        // Neither does it need the words for a side of the cross: it has a picture of each.
        const std::pair<const char*, int> SIDES[] = {{"D-pad left", 12}, {"D-pad up", 13}, {"D-pad right", 14}, {"D-pad down", 15}};
        for (const auto& side : SIDES) {
            if (look->label == side.first || look->label == portTr(side.first)) {
                const auto* const own = std::find_if(std::begin(CODES), std::end(CODES), [&side](const auto& one) { return one.button == side.second; });
                look->code = isFilled ? own->filled : own->outlined;
                return true;
            }
        }
    }
    look->name = std::to_string(static_cast<int>(style)) + " " + std::to_string(static_cast<int>(look->spec.face)) + " " + look->label;
    return true;
}

std::vector<u8> pce::button_prompts::DrawLook(const Look& look, int height, int* width) {
    GlyphSpec spec = look.spec;
    const bool isWide = spec.face == GlyphFace::LeftShoulder || spec.face == GlyphFace::RightShoulder || spec.face == GlyphFace::LeftTrigger ||
                        spec.face == GlyphFace::RightTrigger;
    const f32 share = look.label.size() > 1 ? 0.3f + 0.5f * static_cast<f32>(look.label.size()) : isWide ? 1.5f : 1.0f;
    *width = static_cast<int>(height * share + 0.5f);
    spec.label = look.label.empty() ? nullptr : look.label.c_str();
    spec.textScale = look.label.size() > 1 ? 0.55f : 0.0f;  // (a longer name is drawn too small to read here)
    return GetCoverage(drawButtonGlyph(spec, *width, height));
}
