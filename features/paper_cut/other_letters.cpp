// The menus can be in a language that the game's text isn't in, and the game only opens the fonts of its own: its Start menu then
// had no letters for Russian, Polish, Chinese or Korean and showed those texts in English. The letters that the messages' font
// hasn't come from here: from the outlines that the game has for that language, from the outlines that it has open anyway
// (they hold Russian), and for Polish, which none of its fonts can write, from the font of Paper Cut's page. Buttons and titles have
// drawn letters of their own, in three fonts; the Korean and the Chinese game have such ones, too.
#include "other_letters.h"

#include <string.h>

#include <algorithm>
#include <iterator>

#include "encore/other_letters.h"
#include "font/font_file.h"
#include "font/manager.h"
#include "framework/kit.h"
#include "fs/manager.h"
#include "fs/memory.h"
#include "outline_font.h"
#include "port/tr.h"

extern "C" {
extern const unsigned char portFontNoto[];
extern const unsigned int portFontNoto_size;
}

namespace {

using nn::font::Font;
using nn::font::Glyph;

const s32 MESSAGES = 0, OUTLINES = 1;  // among the font files
const size_t SECOND = 16;              // where a pair keeps its second font, behind its first 8 bytes (font_Font.h)
const int POLISH = 8;                  // by the numbers of portTrLanguage
const int FIRST_LENT = 5;              // Japanese: those before it, and Portuguese and Dutch, have all their letters in every font

/** The game's outlines for a menu language; those of the languages that aren't here are in its font for Europe. */
const s32 STYLES[] = {2, 4, 5};  // among the font files: the letters of titles, of buttons, and of large buttons
const int STYLE_COUNT = static_cast<int>(std::size(STYLES));
const struct {
    int language;
    const char* outlines;
    const char* styles[STYLE_COUNT];
} FILES[] = {
    {5, "contents:/font/YoshiFont_JP.bfotf", {}},
    {10,
     "contents:/font/cn/YoshiFont_CN.bfttf",
     {"contents:/font/cn/DFP_GBHBC-Solid.bffnt", "contents:/font/cn/DFP_GBHBC-Outline.bffnt", "contents:/font/cn/DFP_GBHBC-OutlineL.bffnt"}},
    {11,
     "contents:/font/kr/YoshiFont_KR.bfttf",
     {"contents:/font/kr/AsiaKPONM-R-Solid.bffnt", "contents:/font/kr/AsiaKPONM-R-Outline.bffnt", "contents:/font/kr/AsiaKPONM-R-OutlineL.bffnt"}},
};

/**
 * The game's font with the letters lent by others. It keeps the measures of the game's, which a pair of fonts would not: a pair is as
 * high as the higher one, and every text of the game would move.
 */
class LendingFont : public Font {
public:
    Font* m_Own = nullptr;
    Font* m_Others[4] = {};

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
    bool IsBorderEffectEnabled() const override { return m_Own->IsBorderEffectEnabled(); }
    void SetAlternateChar(uint32_t code) override { m_Own->SetAlternateChar(code); }

    bool HasGlyph(uint32_t c) const override { return m_Own->HasGlyph(c) || find(c) != nullptr; }
    int GetKerning(uint32_t c0, uint32_t c1) const override {
        const Font *const first = choose(c0), *const second = choose(c1);
        return first == second ? first->GetKerning(c0, c1) : 0;
    }
    int GetCharWidth(uint32_t c) const override {
        Glyph glyph;
        const Font* const font = choose(c);
        return font != m_Own && pce::paper_cut::IsSpreadLetter(c) && GetGlyph(&glyph, c) ? glyph.charWidth : font->GetCharWidth(c);
    }
    bool GetGlyph(Glyph* glyph, uint32_t c) const override {
        const Font* const font = choose(c);
        const bool isThere = font->GetGlyph(glyph, c);
        if (font != m_Own) {
            glyph->baselinePos = static_cast<int16_t>(glyph->baselinePos + font->GetBaselinePos() - m_Own->GetBaselinePos());
            if (isThere && pce::paper_cut::IsSpreadLetter(c)) {
                glyph->charWidth = static_cast<uint16_t>(glyph->glyphWidth + 2 * GAP);
                glyph->left = GAP;
            }
        }
        return isThere;
    }

private:
    static const int GAP = 2;  // beside a letter, of the 50 that a line is high

    const Font* find(uint32_t c) const {
        for (const Font* const font : m_Others) {
            if (font != nullptr && font->HasGlyph(c)) {
                return font;
            }
        }
        return nullptr;
    }
    /** The font that draws a letter; one that nobody has is the game's own to show. */
    const Font* choose(uint32_t c) const {
        const Font* const other = m_Own->HasGlyph(c) ? nullptr : find(c);
        return other != nullptr ? other : m_Own;
    }
};

LendingFont s_Font, s_Styles[STYLE_COUNT];
font::FontFile* s_File = nullptr;
font::FontFile* s_StyleFiles[STYLE_COUNT] = {};
int s_Language = -1;

void ReadFile(int language) {
    s_File = nullptr;
    std::fill(std::begin(s_StyleFiles), std::end(s_StyleFiles), nullptr);
    for (const auto& one : FILES) {
        if (one.language != language) {
            continue;
        }
        // (they stay: a text may still show them)
        if (fs::g_Manager->exists(one.outlines)) {
            s_File = fs::g_Manager->open<font::ScalableFontFile>(one.outlines, &fs::g_Memory);
        }
        for (int i = 0; i < STYLE_COUNT; i++) {
            if (one.styles[i] != nullptr && fs::g_Manager->exists(one.styles[i])) {
                s_StyleFiles[i] = fs::g_Manager->open<font::BitmapFontFile>(one.styles[i], &fs::g_Memory);
            }
        }
    }
}

Font* GetFont(font::FontFile* file) { return file != nullptr && file->isFlag(fs::File::FLAG_READY) ? file->getFont() : nullptr; }

/** The game sets its pairs anew when its language changes, and the readable letters do when they are switched. */
pce::features::EachFrame s_Frame([] {
    font::Manager* const fonts = font::g_Manager;
    if (fonts == nullptr || !fonts->m_IsReady || fs::g_Manager == nullptr) {
        return;
    }
    const int language = portTrLanguage();
    if (language != s_Language) {
        s_Language = language;
        ReadFile(language);
    }
    if (fonts->m_Files[MESSAGES] == nullptr || fonts->m_Files[OUTLINES] == nullptr) {
        return;
    }
    static Font* s_Polish = nullptr;
    static bool s_IsTried = false;
    if (language == POLISH && !s_IsTried) {
        s_IsTried = true;
        s_Polish = pce::paper_cut::MakeOutlineFont(portFontNoto, portFontNoto_size, *fonts->m_Files[MESSAGES]->getFont());
    }
    // The language's own first: Chinese, Japanese and Korean write some signs in other shapes.
    Font* const others[4] = {nullptr, GetFont(s_File), fonts->m_Files[OUTLINES]->getFont(), language == POLISH ? s_Polish : nullptr};
    for (int i = 0; i < STYLE_COUNT; i++) {
        font::FontFile* const file = fonts->m_Files[STYLES[i]];
        s_Styles[i].m_Own = file != nullptr ? file->getFont() : nullptr;
        memcpy(s_Styles[i].m_Others, others, sizeof(others));
        s_Styles[i].m_Others[0] = GetFont(s_StyleFiles[i]);
    }
    u8* const pair = fonts->pairFont(0).storage_08 + SECOND;
    Font* second;
    memcpy(&second, pair, sizeof(second));
    if (second == nullptr || (second == &s_Font && memcmp(others, s_Font.m_Others, sizeof(others)) == 0)) {
        return;
    }
    memcpy(s_Font.m_Others, others, sizeof(others));
    if (second != &s_Font) {
        s_Font.m_Own = second;
        second = &s_Font;
        memcpy(pair, &second, sizeof(second));
    }
    pce::paper_cut::ForgetKnownLetters();
});

}  // namespace

const Font* pce_LendLetters(u32 file, const Font* own) {
    if (s_Language < FIRST_LENT || s_Language == 6 || s_Language == 9) {
        return own;
    }
    for (int i = 0; i < STYLE_COUNT; i++) {
        if (static_cast<u32>(STYLES[i]) == file && s_Styles[i].m_Own == own) {
            return &s_Styles[i];
        }
    }
    return own;
}

bool pce::paper_cut::IsSpreadLetter(unsigned int code) { return code >= 0x400 && code < 0x530; }

const font::FontFile* pce::paper_cut::GetOtherOutlines() { return s_File != nullptr && s_File->isFlag(fs::File::FLAG_READY) ? s_File : nullptr; }
