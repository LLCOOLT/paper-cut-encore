// nn::font::Font and PairFont: the calls every font answers, and two fonts used as one.

#include "internal.h"

namespace pce {
namespace font {
namespace {

struct PairData {
    FontHead head;
    nn::font::Font* primary;    // 0x10
    nn::font::Font* alternate;  // 0x18
    uint32_t alternateChar;     // 0x20
    uint32_t hasAlternateChar;  // 0x24
};
static_assert(sizeof(PairData) == sizeof(nn::font::PairFont));

const FontHead& Head(const nn::font::Font* font) { return *reinterpret_cast<const FontHead*>(font); }
PairData& Pair(nn::font::Font* font) { return *reinterpret_cast<PairData*>(font); }
const PairData& Pair(const nn::font::Font* font) { return *reinterpret_cast<const PairData*>(font); }

/** The font of the pair that the pair's lines are measured by: the taller one. */
const nn::font::Font* TallerFont(const PairData& pair) {
    if (pair.primary == nullptr || pair.alternate == nullptr) {
        return pair.primary != nullptr ? pair.primary : pair.alternate;
    }
    return pair.primary->GetHeight() >= pair.alternate->GetHeight() ? pair.primary : pair.alternate;
}

/** The larger answer of the pair's two fonts. */
int Larger(const PairData& pair, int (nn::font::Font::*get)() const) {
    int first = pair.primary != nullptr ? (pair.primary->*get)() : 0;
    int second = pair.alternate != nullptr ? (pair.alternate->*get)() : 0;
    return first > second ? first : second;
}

const nn::font::Font* FontWith(const PairData& pair, uint32_t code) {
    if (pair.primary != nullptr && pair.primary->HasGlyph(code)) {
        return pair.primary;
    }
    if (pair.alternate != nullptr && pair.alternate->HasGlyph(code)) {
        return pair.alternate;
    }
    return nullptr;
}

/** The font that draws `*code`, which becomes the alternate character when neither font has it. */
const nn::font::Font* Resolve(const PairData& pair, uint32_t* code) {
    const nn::font::Font* font = FontWith(pair, *code);
    if (font == nullptr && pair.hasAlternateChar) {
        font = FontWith(pair, pair.alternateChar);
        if (font != nullptr) {
            *code = pair.alternateChar;
        }
    }
    // Neither: the first font shows what it has for such characters.
    return font != nullptr ? font : pair.primary;
}

Metrics GetMetrics(const nn::font::Font* font) {
    switch (Head(font).kind) {
    case KIND_BITMAP:
        return bitmap::GetMetrics(font);
    case KIND_SCALABLE:
        return scalable::GetMetrics(font);
    case KIND_PAIR: {
        const PairData& pair = Pair(font);
        Metrics metrics;
        metrics.width = Larger(pair, &nn::font::Font::GetWidth);
        metrics.height = Larger(pair, &nn::font::Font::GetHeight);
        metrics.lineFeed = Larger(pair, &nn::font::Font::GetLineFeed);
        metrics.maxCharWidth = Larger(pair, &nn::font::Font::GetMaxCharWidth);
        if (const nn::font::Font* taller = TallerFont(pair)) {
            metrics.ascent = taller->GetAscent();
            metrics.baseline = taller->GetBaselinePos();
        }
        return metrics;
    }
    }
    return Metrics();
}

/** The readers are members of nn::font::CharStrmReader, which declares none; its position is its first member. */
struct Readers : nn::font::CharStrmReader {
    uint32_t ReadUtf16() {
        // One unit at a time: the tags of a text hold numbers, which may look like the half of a character.
        const uint16_t* text = static_cast<const uint16_t*>(GetCurrentPos());
        Set(text + 1);
        return *text;
    }
    uint32_t ReadUtf8() {
        const uint8_t* text = static_cast<const uint8_t*>(GetCurrentPos());
        uint32_t code = text[0];
        int more = code >= 0xf0 && code < 0xf8 ? 3 : code >= 0xe0 && code < 0xf0 ? 2 : code >= 0xc0 && code < 0xe0 ? 1 : 0;
        int length = 1;
        if (more != 0) {
            code &= 0x3f >> more;
            while (length <= more && (text[length] & 0xc0) == 0x80) {
                code = code << 6 | (text[length++] & 0x3f);
            }
        }
        if (length <= more || (more == 0 && code >= 0x80)) {
            code = 0xfffd;
        }
        Set(reinterpret_cast<const char*>(text) + length);
        return code;
    }
};

}  // namespace

nn::font::CharStrmReader MakeUtf8Reader() {
    return nn::font::CharStrmReader(static_cast<nn::font::CharStrmReader::ReadNextCharFunc>(&Readers::ReadUtf8));
}

void SetNoGlyph(Glyph* glyph) {
    *glyph = Glyph();
    glyph->cellWidth = 1;  // more than the texture's height
}

}  // namespace font
}  // namespace pce

namespace nn {
namespace font {

using namespace pce::font;

Font::~Font() {}
void Font::Finalize() {}

int Font::GetWidth() const { return GetMetrics(this).width; }
int Font::GetHeight() const { return GetMetrics(this).height; }
int Font::GetAscent() const { return GetMetrics(this).ascent; }
int Font::GetDescent() const {
    Metrics metrics = GetMetrics(this);
    return metrics.height - metrics.ascent;
}
int Font::GetMaxCharWidth() const { return GetMetrics(this).maxCharWidth; }
int Font::GetLineFeed() const { return GetMetrics(this).lineFeed; }
int Font::GetBaselinePos() const { return GetMetrics(this).baseline; }

// The numbers the SDK gives the kinds are not known, and nothing asks for them.
int Font::GetType() const { return Head(this).kind == KIND_BITMAP ? 1 : Head(this).kind == KIND_PAIR ? 2 : 3; }

int Font::GetTextureFormat() const {
    switch (Head(this).kind) {
    case KIND_BITMAP:
        return bitmap::GetTextureFormat(this);
    case KIND_PAIR:
        return Pair(this).primary != nullptr ? Pair(this).primary->GetTextureFormat() : 0;
    }
    return 0;
}

int Font::GetCharacterCode() const { return 1; }

void Font::SetAlternateChar(uint32_t code) {
    switch (Head(this).kind) {
    case KIND_BITMAP:
        bitmap::SetAlternateChar(this, code);
        break;
    case KIND_SCALABLE:
        scalable::SetAlternateChar(this, code);
        break;
    case KIND_PAIR:
        static_cast<PairFont*>(this)->PairFont::SetAlternateChar(code);
        break;
    }
}

int Font::GetCharWidth(uint32_t c) const {
    switch (Head(this).kind) {
    case KIND_BITMAP:
        return bitmap::GetCharWidth(this, c);
    case KIND_SCALABLE:
        return scalable::GetCharWidth(this, c);
    case KIND_PAIR:
        if (const Font* font = Resolve(Pair(this), &c)) {
            return font->GetCharWidth(c);
        }
        break;
    }
    return 0;
}

bool Font::GetGlyph(Glyph* glyph, uint32_t c) const {
    switch (Head(this).kind) {
    case KIND_BITMAP:
        return bitmap::GetGlyph(this, glyph, c);
    case KIND_SCALABLE:
        return scalable::GetGlyph(this, glyph, c);
    case KIND_PAIR:
        if (const Font* font = Resolve(Pair(this), &c)) {
            bool found = font->GetGlyph(glyph, c);
            // The writer takes the pair's baseline off; the glyph lies on its own font's.
            glyph->baselinePos = static_cast<int16_t>(glyph->baselinePos + font->GetBaselinePos() - GetBaselinePos());
            return found;
        }
        break;
    }
    SetNoGlyph(glyph);
    return false;
}

bool Font::HasGlyph(uint32_t c) const {
    switch (Head(this).kind) {
    case KIND_BITMAP:
        return bitmap::HasGlyph(this, c);
    case KIND_SCALABLE:
        return scalable::HasGlyph(this, c);
    case KIND_PAIR:
        return FontWith(Pair(this), c) != nullptr;
    }
    return false;
}

int Font::GetKerning(uint32_t c0, uint32_t c1) const {
    // The writer asks with 0 at both ends of a line.
    if (!Head(this).kerning || c0 == 0 || c1 == 0) {
        return 0;
    }
    switch (Head(this).kind) {
    case KIND_BITMAP:
        return bitmap::GetKerning(this, c0, c1);
    case KIND_SCALABLE:
        return scalable::GetKerning(this, c0, c1);
    case KIND_PAIR: {
        const Font* first = Resolve(Pair(this), &c0);
        const Font* second = Resolve(Pair(this), &c1);
        return first != nullptr && first == second ? first->GetKerning(c0, c1) : 0;
    }
    }
    return 0;
}

const CharStrmReader Font::GetCharStrmReader(char) const { return MakeUtf8Reader(); }
const CharStrmReader Font::GetCharStrmReader(uint16_t) const {
    return CharStrmReader(static_cast<CharStrmReader::ReadNextCharFunc>(&Readers::ReadUtf16));
}

// Not called by the game, and what they do is not known.
void Font::Slot12() { pce_missing("nn::font::Font::Slot12"); }
void Font::Slot13() { pce_missing("nn::font::Font::Slot13"); }
void Font::Slot14() { pce_missing("nn::font::Font::Slot14"); }
void Font::Slot17() { pce_missing("nn::font::Font::Slot17"); }
void Font::Slot25() { pce_missing("nn::font::Font::Slot25"); }
void Font::Slot26() { pce_missing("nn::font::Font::Slot26"); }
void Font::Slot27() { pce_missing("nn::font::Font::Slot27"); }
void Font::Slot28() { pce_missing("nn::font::Font::Slot28"); }
void Font::Slot29() { pce_missing("nn::font::Font::Slot29"); }
void Font::Slot30() { pce_missing("nn::font::Font::Slot30"); }
void Font::Slot31() { pce_missing("nn::font::Font::Slot31"); }
void Font::Slot32() { pce_missing("nn::font::Font::Slot32"); }

PairFont::PairFont() {
    PairData& pair = Pair(this);
    pair.head.kerning = 1;
    pair.head.kind = KIND_PAIR;
    pair.primary = nullptr;
    pair.alternate = nullptr;
    pair.alternateChar = 0;
    pair.hasAlternateChar = 0;
}

PairFont::~PairFont() {}

void PairFont::SetFont(Font* primary, Font* alternate) {
    Pair(this).primary = primary;
    Pair(this).alternate = alternate;
}

void PairFont::SetAlternateChar(uint32_t code) {
    Pair(this).alternateChar = code;
    Pair(this).hasAlternateChar = 1;
}

bool PairFont::Slot21Direct(uint32_t code) const { return FontWith(Pair(this), code) != nullptr; }

}  // namespace font
}  // namespace nn
