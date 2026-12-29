#pragma once
// What the parts of nn::font share. The game's headers do not say which functions of nn::font::Font each kind of
// font overrides, so every call ends in the functions of Font itself; they look at the kind to find the right code.

#include <stddef.h>
#include <stdint.h>

#include "font/font_file.h"
#include "nn/font/font_Font.h"
#include "nn/gfx/gfx_DescriptorSlot.h"

extern "C" [[noreturn]] void pce_missing(const char* what);

namespace pce {
namespace font {

using nn::font::Glyph;

enum Kind : uint32_t {
    KIND_BITMAP = 0x46534552,    // 'RESF'
    KIND_PAIR = 0x52494150,      // 'PAIR'
    KIND_SCALABLE = 0x4c414353,  // 'SCAL'
};

/** What every font starts with, after its vtable. The game itself clears `kerning` of the scalable fonts. */
struct FontHead {
    const void* vtable;
    uint8_t kerning;  // 0x08
    uint8_t reserved[3];
    uint32_t kind;  // 0x0c
};
static_assert(offsetof(FontHead, kerning) == 8 && offsetof(FontHead, kind) == 0xc);

/** The game's text pane reads the slot at 0x20 of the texture a character names. */
struct TextureObject {
    const void* reserved[4];
    nn::gfx::DescriptorSlot slot;
};
static_assert(offsetof(TextureObject, slot) == 0x20);

struct Metrics {
    int width = 0;
    int height = 0;
    int ascent = 0;
    int lineFeed = 0;
    int maxCharWidth = 0;
    int baseline = 0;
};

// The two fields of Glyph that the game's header calls the cell's size are used as follows: `cellWidth` is the height
// of the picture, because TextWriterBase leaves out a character whose `cellWidth` is more than the texture's height;
// `cellHeight` is the same height. The width of the picture is `glyphWidth`.

/** Reads UTF-8 texts. */
nn::font::CharStrmReader MakeUtf8Reader();

/** A glyph the text writer leaves out. */
void SetNoGlyph(Glyph* glyph);

// Bitmap fonts (bitmap_font.cpp).
namespace bitmap {
Metrics GetMetrics(const nn::font::Font* font);
int GetTextureFormat(const nn::font::Font* font);
bool HasGlyph(const nn::font::Font* font, uint32_t code);
bool GetGlyph(const nn::font::Font* font, Glyph* glyph, uint32_t code);
int GetCharWidth(const nn::font::Font* font, uint32_t code);
int GetKerning(const nn::font::Font* font, uint32_t first, uint32_t second);
void SetAlternateChar(nn::font::Font* font, uint32_t code);
}  // namespace bitmap

// Fonts drawn from outlines (scalable_font.cpp).
namespace scalable {
Metrics GetMetrics(const nn::font::Font* font);
bool HasGlyph(const nn::font::Font* font, uint32_t code);
bool GetGlyph(const nn::font::Font* font, Glyph* glyph, uint32_t code);
int GetCharWidth(const nn::font::Font* font, uint32_t code);
int GetKerning(const nn::font::Font* font, uint32_t first, uint32_t second);
void SetAlternateChar(nn::font::Font* font, uint32_t code);
}  // namespace scalable

/** What a .bffnt file holds, checked. Its pointers go into the file. */
struct BitmapFile;
/** Null when the file is damaged. `size` is how much memory there is; the file's own size may not be more. */
BitmapFile* ParseBitmapFile(const void* data, size_t size);
void DeleteBitmapFile(BitmapFile* file);

/**
 * Finds the plain font in a .ttf, .otf, .bfttf or .bfotf file. The two last ones are the same fonts with every word
 * changed by one value, which the file itself gives away: the first word of a font is known, and the word before it
 * holds the size. Returns the size of the font, 0 when there is none; `*offset` is where it starts, `*mask` the value.
 */
size_t FindOutlineFont(const uint8_t* data, size_t size, size_t* offset, uint32_t* mask);
/** Whether every table of the font lies in it and those used for drawing have the checksums the font says. */
bool IsFontIntact(const uint8_t* data, size_t size);

}  // namespace font
}  // namespace pce
