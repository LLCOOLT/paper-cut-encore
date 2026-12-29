// The words with buttons that the game's layouts are built with ("(A) Equip/Remove"): they are written once and stay, so they are
// written again here when player 1 takes another controller or the keys.
#include <string.h>

#include <string>
#include <unordered_map>

#include "encore/button_prompts.h"
#include "gfx/shapes/text_pane.h"
#include "msg/lms.h"
#include "msg/manager.h"
#include "msg/text_writer.h"
#include "paper_cut/comfort_prompts.h"
#include "ui/layer.h"
#include "ui/ui.h"

namespace {

// A printed character in the pane's memory (sdk/src/font/char_writer.cpp, CharEntry).
const size_t ENTRY_SIZE = 0x38, ENTRY_U = 0x18;

bool IsButton(u32 code) { return code >= 0xe0a0 && code <= 0xe105; }

/** The characters of a message, without its tags. */
std::u16string GetLetters(const char* label) {
    const u16* text = msg::g_Manager->getText(label);
    std::u16string letters;
    while (text != nullptr && *text != 0) {
        if (*text == LMS_CHAR_TAG) {
            text += 4 + text[3] / 2;
        } else if (*text == LMS_CHAR_TAG_END) {
            text += 3;
        } else {
            letters += static_cast<char16_t>(*text++);
        }
    }
    return letters;
}

/** Whether the pane still shows the words it was built with: the game writes others into some later. */
bool Shows(const gfx::shapes::TextPane& pane, const msg::TextWriter& writer, const std::u16string& letters) {
    const u8* entry = static_cast<const u8*>(pane.m_DispStringWork);
    s32 count = 0;
    for (const char16_t letter : letters) {
        if (letter == u'\n') {
            continue;
        }
        if (entry == nullptr || count++ >= pane.m_DispCharCount) {
            return false;
        }
        nn::font::Glyph glyph;
        if (!IsButton(letter) && letter != u' ' && writer.GetFont()->GetGlyph(&glyph, letter)) {
            f32 u;
            memcpy(&u, entry + ENTRY_U, sizeof(u));
            if (u != static_cast<f32>(glyph.cellX) / glyph.texWidth) {
                return false;
            }
        }
        entry += ENTRY_SIZE;
    }
    return count == pane.m_DispCharCount;
}

void WriteAgain(ui::UI* ui, const ui::UIModelData::Part& part) {
    if (ui == nullptr || part.m_FontName == nullptr || strncmp(part.m_Locator, "Txt_", 4) != 0 || !ui->m_TextPane.isValid()) {
        return;
    }
    const std::u16string letters = GetLetters(part.m_FontName);
    bool hasButton = false;
    for (const char16_t letter : letters) {
        hasButton = hasButton || IsButton(letter);
    }
    gfx::shapes::TextPane* const pane = hasButton ? ui->m_TextPane.operator->() : nullptr;
    if (pane == nullptr || pane->m_Writer == nullptr || !Shows(*pane, *pane->m_Writer, letters)) {
        return;
    }
    // As the game's SetupTextUI does (game/src/ui/layer.cpp).
    msg::TextWriter* const writer = pane->m_Writer.get();
    writer->StartPrint();
    writer->resetCursor();
    writer->SetTextColor(part.m_Color != nullptr ? msg::GetColorByLabel(part.m_Color) : msg::g_Manager->getTextColor(part.m_FontName));
    msg::PrintLabel(writer, part.m_FontName);
    writer->EndPrint();
}

}  // namespace

void pce_UpdateButtonTexts(ui::Layer& layer) {
    // Which look the texts of a layout were written in: 0 is the game's own.
    static std::unordered_map<const ui::Layer*, int> s_Written;
    GlyphStyle style;
    // In menus confirm and back may be on other buttons.
    const int confirm = pce::paper_cut::GetConsoleButton(0), back = pce::paper_cut::GetConsoleButton(1);
    const int look = (pce::paper_cut::GetPromptStyle(&style) && style != GlyphStyle::Switch ? static_cast<int>(style) + 1 : 0) +
                     (confirm != 0 || back != 1 ? 100 * (1 + confirm) + 10000 * (1 + back) : 0);
    if (look == 0 && s_Written.empty()) {
        return;
    }
    int& written = s_Written[&layer];
    if (written == look) {
        return;
    }
    written = look;
    const ui::UIModelData* const data = pce_FindUIModelData(layer.m_Name);
    for (s32 i = 0; data != nullptr && i < data->m_PartCount; i++) {
        const ui::UIModelData::Part& part = data->m_Parts[i];
        if (part.m_Locator == nullptr) {
            continue;
        }
        WriteAgain(layer.findUI(part.m_Locator), part);
        const ui::UIModelData* const partData = part.m_Model != nullptr ? pce_FindUIModelData(part.m_Model) : nullptr;
        for (s32 j = 0; partData != nullptr && j < partData->m_PartCount; j++) {
            if (partData->m_Parts[j].m_Locator != nullptr) {
                WriteAgain(layer.findUI(part.m_Locator, partData->m_Parts[j].m_Locator), partData->m_Parts[j]);
            }
        }
    }
}
