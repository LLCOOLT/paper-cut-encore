// The Chinese title letters have signs for the words that stand on the game's tabs and buttons, Mario's name among them, but not for
// Peach's name nor, in Simplified Chinese, Bowser's. The messages' letters have all of them, so they lend the missing ones, drawn as
// big as the title's.

#include <math.h>
#include <string.h>

#include "../framework/kit.h"
#include "font/font_file.h"
#include "font/manager.h"
#include "nn/font/font_Font.h"
#include "nn/settings/settings_Language.h"
#include "script/game.h"

namespace {

using nn::font::Font;
using nn::font::Glyph;

const s32 MESSAGES = 0;           // among the font files
const s32 TITLE = 3;              // the pair of fonts for titles: the country's own signs, then the letters of all languages
const s32 FIRST = 16, SECOND = 24;  // where a pair keeps its two fonts

bool IsSign(uint32_t code) { return code >= 0x4e00 && code <= 0x9fef; }

/** The title's signs with the lent ones. All else it answers as the game's. */
class TitleFont : public Font {
public:
    const Font* m_Own = nullptr;
    const Font* m_Letters = nullptr;   // asked next by the pair
    const Font* m_Messages = nullptr;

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
    int GetKerning(uint32_t c0, uint32_t c1) const override { return IsLent(c0) || IsLent(c1) ? 0 : m_Own->GetKerning(c0, c1); }
    bool IsBorderEffectEnabled() const override { return m_Own->IsBorderEffectEnabled(); }
    bool HasGlyph(uint32_t c) const override { return m_Own->HasGlyph(c) || IsLent(c); }

    int GetCharWidth(uint32_t c) const override {
        return IsLent(c) ? static_cast<int>(lroundf(m_Messages->GetCharWidth(c) * GetSize() / 64.0f)) : m_Own->GetCharWidth(c);
    }

    bool GetGlyph(Glyph* glyph, uint32_t c) const override {
        if (!IsLent(c)) {
            return m_Own->GetGlyph(glyph, c);
        }
        if (!m_Messages->GetGlyph(glyph, c)) {
            return false;
        }
        const s32 size = GetSize();
        glyph->left = static_cast<int16_t>(lroundf(glyph->left * size / 64.0f));
        glyph->charWidth = static_cast<uint16_t>(lroundf(glyph->charWidth * size / 64.0f));
        glyph->pad2a[0] = static_cast<uint8_t>(size);  // (read by the letters' writer)
        return true;
    }

private:
    bool IsLent(uint32_t c) const { return IsSign(c) && !m_Own->HasGlyph(c) && !m_Letters->HasGlyph(c) && m_Messages->HasGlyph(c); }

    /** How big the lent signs are, in 64ths: both fonts' signs stand on their base line and reach up from it by its height. */
    s32 GetSize() const {
        const int own = m_Own->GetBaselinePos(), lent = m_Messages->GetBaselinePos();
        return own > 0 && lent > 0 ? static_cast<s32>(fminf(roundf(own * 64.0f / lent), 255.0f)) : 64;
    }
};
TitleFont s_Font;

bool IsChinese() {
    switch (static_cast<s32>(sys::g_Language)) {
    case nn::settings::Language_Chinese:
    case nn::settings::Language_SimplifiedChinese:
    case nn::settings::Language_Taiwanese:
    case nn::settings::Language_TraditionalChinese:
        return true;
    default:
        return false;
    }
}

/** The game sets its pairs anew when the language changes. */
pce::features::EachFrame s_Frame([] {
    font::Manager* const fonts = font::g_Manager;
    if (fonts == nullptr || !fonts->m_IsReady || !IsChinese() || fonts->m_Files[MESSAGES] == nullptr) {
        return;
    }
    u8* const pair = reinterpret_cast<u8*>(&fonts->pairFont(TITLE));
    Font *first, *second;
    memcpy(&first, pair + FIRST, sizeof(first));
    memcpy(&second, pair + SECOND, sizeof(second));
    if (first == nullptr || second == nullptr || first == &s_Font) {
        return;
    }
    s_Font.m_Own = first;
    s_Font.m_Letters = second;
    s_Font.m_Messages = fonts->m_Files[MESSAGES]->getFont();
    first = &s_Font;
    memcpy(pair + FIRST, &first, sizeof(first));
});

}  // namespace
