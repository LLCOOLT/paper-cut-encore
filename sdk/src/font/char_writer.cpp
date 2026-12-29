// nn::font::CharWriter and DispStringBuffer: characters become entries in a list, one rectangle each. The game's text
// pane (gfx::shapes::TextPane) reads the list and does all the drawing itself.

#include "internal.h"
#include "nn/font/font_CharWriter.h"

#include "gfx/shapes/text_pane.h"

namespace pce {
namespace font {
namespace {

/** One character: `CharEntry` in the game's TextPane::draw. */
struct CharEntry {
    float width;
    float height;
    float x;
    float y;
    nn::util::Color4u8 colors[2];  // top and bottom
    float u0, v0, u1, v1;
    const void* texture;  // a TextureObject
    uint16_t reserved30;
    uint8_t sheet;
    uint8_t flags;  // the writer's draw flags
    uint32_t reserved34;
};
static_assert(sizeof(CharEntry) == 0x38 && offsetof(CharEntry, u0) == 0x18 && offsetof(CharEntry, texture) == 0x28 &&
              offsetof(CharEntry, sheet) == 0x32 && offsetof(CharEntry, flags) == 0x33);

/** nn::font::DispStringBuffer's memory. The header gives the class less; the text pane has the rest as members. */
struct BufferData {
    uint8_t reserved[0x98];
    uint32_t charCountMax;  // 0x98
    int32_t charCount;      // 0x9c
    CharEntry* entries;     // 0xa0
};

typedef gfx::shapes::TextPane TextPane;
static_assert(offsetof(TextPane, m_DispCharCount) - offsetof(TextPane, m_DispString) ==
              offsetof(BufferData, charCount));
static_assert(offsetof(TextPane, m_DispStringWork) - offsetof(TextPane, m_DispString) ==
              offsetof(BufferData, entries));

BufferData& Data(nn::font::DispStringBuffer* buffer) { return *reinterpret_cast<BufferData*>(buffer); }

}  // namespace
}  // namespace font
}  // namespace pce

namespace nn {
namespace font {

using namespace pce::font;

DispStringBuffer::DispStringBuffer() : m_Visible(true), m_Alpha(1.0f) {}
DispStringBuffer::~DispStringBuffer() {}

size_t DispStringBuffer::GetRequiredMemorySize(const InitializeArg& arg) {
    // Never 0, so that the game always gets a pointer.
    return (arg.charCountMax != 0 ? arg.charCountMax : 1) * sizeof(CharEntry);
}

void DispStringBuffer::Initialize(gfx::Device*, const InitializeArg& arg) {
    BufferData& data = Data(this);
    data.charCountMax = arg.pDrawBuffer != nullptr ? arg.charCountMax : 0;
    data.charCount = 0;
    data.entries = static_cast<CharEntry*>(arg.pDrawBuffer);
}

void DispStringBuffer::Finalize(gfx::Device*) {
    // The memory is the game's.
    Data(this).charCountMax = 0;
    Data(this).charCount = 0;
    Data(this).entries = nullptr;
}

CharWriter::CharWriter()
    : pad_8{},
      m_ScaleX(1.0f),
      m_ScaleY(1.0f),
      m_CursorX(0.0f),
      m_CursorY(0.0f),
      pad_1c{},
      m_FixedWidth(0.0f),
      m_FontSize(0.0f),
      m_pFont(nullptr),
      m_pDispStringBuffer30(nullptr),
      m_IsWidthFixed(false),
      m_DrawFlags(0),
      pad_3a{},
      pad_54{},
      pad_63{} {
    nn::util::Color4u8 white;
    white.r = white.g = white.b = white.a = 255;
    m_TextColors[0] = m_TextColors[1] = white;
}

CharWriter::~CharWriter() {}

void CharWriter::StartPrint() {
    if (m_pDispStringBuffer30 != nullptr) {
        Data(m_pDispStringBuffer30).charCount = 0;
    }
}

void CharWriter::EndPrint() {}

float CharWriter::GetFontHeight() const {
    return m_pFont != nullptr ? static_cast<float>(m_pFont->GetHeight()) * m_ScaleY : 0.0f;
}

float CharWriter::GetFontAscent() const {
    return m_pFont != nullptr ? static_cast<float>(m_pFont->GetAscent()) * m_ScaleY : 0.0f;
}

float CharWriter::PrintGlyph(const Glyph* glyph) {
    float advance = static_cast<float>(glyph->charWidth) * m_ScaleX;
    float left = static_cast<float>(glyph->left) * m_ScaleX;
    if (m_IsWidthFixed) {
        left += (m_FixedWidth - advance) * 0.5f;
        advance = m_FixedWidth;
    }
    // Without a buffer the text is only measured.
    if (m_pDispStringBuffer30 != nullptr) {
        BufferData& data = Data(m_pDispStringBuffer30);
        if (data.charCount < static_cast<int32_t>(data.charCountMax)) {
            CharEntry& entry = data.entries[data.charCount++];
            float texWidth = glyph->texWidth != 0 ? static_cast<float>(glyph->texWidth) : 1.0f;
            float texHeight = glyph->texHeight != 0 ? static_cast<float>(glyph->texHeight) : 1.0f;
            // Encore's own: a letter that a smaller font lends to a bigger one says its size in 64ths, 0 being its picture's
            // (features/play_as/title_letters.cpp).
            const float size = glyph->pad2a[0] != 0 ? static_cast<float>(glyph->pad2a[0]) / 64.0f : 1.0f;
            entry.width = static_cast<float>(glyph->glyphWidth) * size * m_ScaleX;
            entry.height = static_cast<float>(glyph->cellHeight) * size * m_ScaleY;
            entry.x = m_CursorX + left;
            entry.y = m_CursorY;
            entry.colors[0] = m_TextColors[0];
            entry.colors[1] = m_TextColors[1];
            entry.u0 = static_cast<float>(glyph->cellX) / texWidth;
            // The sheets are stored upside down, and the shader takes v as it is.
            entry.v0 = 1.0f - static_cast<float>(glyph->cellY) / texHeight;
            entry.u1 = static_cast<float>(glyph->cellX + glyph->glyphWidth) / texWidth;
            entry.v1 = 1.0f - static_cast<float>(glyph->cellY + glyph->cellHeight) / texHeight;
            entry.texture = glyph->pTextureObject;
            entry.reserved30 = 0;
            entry.sheet = glyph->sheetIndex;
            entry.flags = m_DrawFlags;
            entry.reserved34 = 0;
        }
    }
    m_CursorX += advance;
    return advance;
}

}  // namespace font
}  // namespace nn
