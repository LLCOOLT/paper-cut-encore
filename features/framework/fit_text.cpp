// The features' texts in the game's message windows. A text of the game has its lines and pages broken by hand, and a line
// that is too long is pressed together until nobody can read it; these texts come in many languages and with names and
// numbers in them, so they are broken here when their window opens. They also get the letters of the game's usual window.
#include <algorithm>
#include <mutex>
#include <map>
#include <set>
#include <string>
#include <vector>

#include "encore/large_window.h"
#include "encore/texts.h"
#include "font/manager.h"
#include "msg/lms.h"
#include "msg/message.h"
#include "msg/tag.h"
#include "nn/font/font_Font.h"
#include "text_size/text_size.h"

namespace {

const size_t LINES = 3;
/** The window's room for a line, in capital Ms of the message font: what the game's own longest lines need. */
const float ROOM = 23.5f;

std::mutex s_Mutex;
std::map<std::string, pce_WindowKind, std::less<>> s_Windows;
std::set<std::string, std::less<>> s_Spoken;  // (pce_IsSpokenText)

/** A piece of a text that stays in one: a letter, or a tag with all its values. */
struct Piece {
    size_t length;
    float width;
    bool isPageBreak;
};

Piece GetPiece(const char16_t* text, size_t left) {
    const nn::font::Font& font = font::g_Manager->m_Font;
    if (text[0] == LMS_CHAR_TAG && left >= 4) {
        const bool isIcon = text[1] == msg::TAG_GROUP_CONTROL && text[2] == msg::TAG_BUTTON_ICON;
        return {std::min<size_t>(4 + text[3] / 2, left), isIcon ? font.GetCharWidth('M') * 1.2f : 0.0f,
                text[1] == msg::TAG_GROUP_SYSTEM && text[2] == msg::TAG_PAGE_BREAK};
    }
    if (text[0] == LMS_CHAR_TAG_END) {
        return {std::min<size_t>(3, left), 0.0f, false};
    }
    return {1, text[0] == u'\n' ? 0.0f : static_cast<float>(font.GetCharWidth(text[0])), false};
}

/** Whether a line may end after this letter: a space, or a letter of Japanese, Chinese or Korean. */
bool EndsWord(char16_t c) { return c == u' ' || (c >= 0x2e80 && c < 0xd7a4) || c >= 0xff00; }

/** Whether the text places or sizes its letters itself, or turns its own pages: its lines have to stay as they are. */
bool IsSetByHand(const char16_t* text, size_t length) {
    for (size_t i = 0; i < length; i += GetPiece(text + i, length - i).length) {
        if (text[i] != LMS_CHAR_TAG || i + 3 >= length) {
            continue;
        }
        const char16_t group = text[i + 1], type = text[i + 2];
        const bool isPlace = group == msg::TAG_GROUP_CONTROL && (type == msg::TAG_SELECT || type == msg::TAG_CURSOR_POS || type == msg::TAG_WINDOW_POS ||
                                                                 type == msg::TAG_NO_KEY_WAIT || type == msg::TAG_CHOICE_CURSOR);
        const bool isLook = (group == msg::TAG_GROUP_SYSTEM && (type == msg::TAG_RUBY || type == msg::TAG_SIZE)) ||
                            (group == msg::TAG_GROUP_VALUE && type == msg::TAG_GROW);
        if (isPlace || isLook || group == msg::TAG_GROUP_ALIGN || group == msg::TAG_GROUP_LINE) {
            return true;
        }
    }
    return false;
}

/** A page whose lines were broken only because they were full, as one piece: a line that ends early was meant to. */
std::u16string JoinLines(const std::u16string& page, float room) {
    std::u16string joined;
    float width = 0.0f;
    for (size_t i = 0; i < page.size();) {
        const Piece piece = GetPiece(&page[i], page.size() - i);
        if (page[i] == u'\n' && width > room * 0.6f && !joined.empty()) {
            if (!EndsWord(joined.back())) {
                joined += u' ';  // (Japanese, Chinese and Korean go on without one)
            }
            width = 0.0f;
        } else {
            joined.append(page, i, piece.length);
            width = page[i] == u'\n' ? 0.0f : width + piece.width;
        }
        i += piece.length;
    }
    return joined;
}

/** One page's text in lines that fit. */
std::vector<std::u16string> BreakLines(const std::u16string& page, float room) {
    std::vector<std::u16string> lines(1);
    std::u16string word;
    float width = 0.0f, wordWidth = 0.0f;
    const auto endWord = [&](float trailing) {
        if (width > 0.0f && width + wordWidth - trailing > room) {
            while (!lines.back().empty() && lines.back().back() == u' ') {
                lines.back().pop_back();
            }
            lines.emplace_back();
            width = 0.0f;
        }
        lines.back() += word;
        width += wordWidth;
        word.clear();
        wordWidth = 0.0f;
    };
    for (size_t i = 0; i < page.size();) {
        const Piece piece = GetPiece(&page[i], page.size() - i);
        if (page[i] == u'\n') {
            endWord(0.0f);
            lines.emplace_back();
            width = 0.0f;
        } else {
            word.append(page, i, piece.length);
            wordWidth += piece.width;
            if (piece.length == 1 && EndsWord(page[i])) {
                endWord(page[i] == u' ' ? piece.width : 0.0f);
            }
        }
        i += piece.length;
    }
    endWord(0.0f);
    return lines;
}

}  // namespace

pce_WindowKind pce_GetWindowKind(const char* label) {
    std::lock_guard<std::mutex> lock(s_Mutex);
    const auto found = label != nullptr ? s_Windows.find(label) : s_Windows.end();
    return found != s_Windows.end() ? found->second : pce_WINDOW_NONE;
}

void pce_IsSpokenText(const char* label) {
    std::lock_guard<std::mutex> lock(s_Mutex);
    s_Spoken.insert(label);
}

void pce_OpensWindow(const char* label, bool isSpoken) {
    if (pce_GetFeatureText(pce_GetShownLabel(label)) != nullptr) {
        std::lock_guard<std::mutex> lock(s_Mutex);
        s_Windows[label] = isSpoken || s_Spoken.count(label) != 0 ? pce_WINDOW_SPOKEN : pce_WINDOW_NOBODY;
    }
}

size_t pce_FitWindowText(const char* label, char16_t* text, size_t length, size_t size) {
    if (pce_GetWindowKind(label) == pce_WINDOW_NONE || font::g_Manager == nullptr || !font::g_Manager->m_IsReady) {
        return length;
    }
    const float room = ROOM * static_cast<float>(font::g_Manager->m_Font.GetCharWidth('M'));
    const char16_t BREAK[] = {LMS_CHAR_TAG, msg::TAG_GROUP_SYSTEM, msg::TAG_PAGE_BREAK, 0};
    std::u16string out;
    size_t from = 0;
    for (size_t i = 0; i <= length;) {
        const Piece piece = i < length ? GetPiece(text + i, length - i) : Piece{1, 0.0f, true};
        if (piece.isPageBreak) {
            const std::vector<std::u16string> lines = BreakLines(std::u16string(text + from, text + i), room);
            for (size_t line = 0; line < lines.size(); line++) {
                if (line != 0) {
                    // (a page that is over breaks the line too)
                    line % LINES == 0 ? out.append(BREAK, 4) : out.append(1, u'\n');
                }
                out += lines[line];
            }
            if (i < length) {
                out.append(text + i, piece.length);
            }
            from = i + piece.length;
        }
        i += piece.length;
    }
    if (out.size() + 1 > size) {
        return length;
    }
    out.copy(text, out.size());
    text[out.size()] = 0;
    return out.size();
}

size_t pce_EnlargeWindowText(const msg::Message& message, char16_t* text, size_t length, size_t size) {
    const float letters = pce::text_scale::GetLetterScale();
    if (letters < 1.03f || message.isSmallTalk() || message.m_Style == nullptr || message.m_Style->printAtOnce || font::g_Manager == nullptr ||
        !font::g_Manager->m_IsReady || IsSetByHand(text, length)) {
        return length;
    }
    // Larger letters take more of the window's height too: two lines where there were three.
    const size_t lines = static_cast<size_t>(std::max(static_cast<float>(LINES) / letters + 0.2f, 1.0f));
    const float full = ROOM * static_cast<float>(font::g_Manager->m_Font.GetCharWidth('M'));
    const char16_t LARGER[] = {LMS_CHAR_TAG, msg::TAG_GROUP_SYSTEM, msg::TAG_SIZE, 2, static_cast<char16_t>(letters * 100.0f + 0.5f)};
    const char16_t BREAK[] = {LMS_CHAR_TAG, msg::TAG_GROUP_SYSTEM, msg::TAG_PAGE_BREAK, 0};
    std::u16string out;
    size_t from = 0;
    for (size_t i = 0; i <= length;) {
        const Piece piece = i < length ? GetPiece(text + i, length - i) : Piece{1, 0.0f, true};
        if (piece.isPageBreak) {
            std::vector<std::u16string> page = BreakLines(JoinLines(std::u16string(text + from, text + i), full), full / letters);
            while (page.size() > 1 && page.back().empty()) {
                page.pop_back();  // (it would make an empty page)
            }
            for (size_t line = 0; line < page.size(); line++) {
                if (line != 0) {
                    line % lines == 0 ? out.append(BREAK, 4) : out.append(1, u'\n');
                }
                if (line % lines == 0) {
                    out.append(LARGER, 5);  // (a page is drawn from its own beginning)
                }
                out += page[line];
            }
            if (i < length) {
                out.append(text + i, piece.length);
            }
            from = i + piece.length;
        }
        i += piece.length;
    }
    if (out.size() + 1 > size) {
        return length;
    }
    out.copy(text, out.size());
    text[out.size()] = 0;
    return out.size();
}
