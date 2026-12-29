#include "comfort_prompts.h"
#include "text_tags.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <algorithm>
#include <iterator>
#include <vector>

#include "framework/package.h"
#include "msg/lms.h"
#include "msg/tag.h"
#include "msg/text_writer.h"
#include "nn/util/util_CharacterEncoding.h"
#include "port/button_markup.h"
#include "port/tr.h"
#include "types.h"

namespace pce {
namespace paper_cut {
namespace {

/** The GameCube game's names of its pictures, and what this one calls the same; the others have one name in both. */
const struct {
    const char* from;
    const char* to;
} ICONS[] = {
    {"PAD_X", "PAD_X_ON"}, {"PAD_Y", "PAD_Y_ON"}, {"PAD_ST_OFF", "ANM_PAD_START"}, {"PAD_ST_ON", "ANM_PAD_START"},
    {"PAD_A_ON", "PAD_A"}, {"PAD_B_ON", "PAD_B"},
};
/** The pictures that the game has for the tag (msg/message.cpp). For another name it writes nothing sensible. */
const char* const KNOWN_ICONS[] = {"PAD_A", "PAD_B", "STICK", "HM", "PAD_X_ON", "PAD_Y_ON", "BUTTON_L", "BUTTON_R",
                                   "ANM_PAD_A", "ANM_PAD_START", "ANM_STICK_RIGHT", "AC_ON", "black_key"};

void AddTag(std::u16string* out, u16 group, u16 type, const void* data = nullptr, size_t size = 0) {
    std::vector<char16_t> units(size / 2);
    if (size != 0) {
        memcpy(units.data(), data, size);
    }
    *out += {static_cast<char16_t>(LMS_CHAR_TAG), static_cast<char16_t>(group), static_cast<char16_t>(type), static_cast<char16_t>(size)};
    out->append(units.data(), units.size());
}

template <typename T>
void AddTagOf(std::u16string* out, u16 group, u16 type, T value) {
    AddTag(out, group, type, &value, sizeof(value));
}

/** False: the game has no such picture. */
bool AddIcon(std::u16string* out, std::string name) {
    // What Z does is on ZL here, but the game's "PAD_Z_OFF" is a picture of ZR. These three are letters of the font.
    static const struct {
        const char* name;
        char16_t letter;
        const char* token;
    } LETTERS[] = {{"PAD_Z_OFF", 0xe0e6, "{Z}"}, {"PAD_Z_ON", 0xe0e6, "{Z}"}, {"PAD_ZR", 0xe0e7, "{ZR}"}, {"PAD_MINUS", 0xe0f0, "{MINUS}"}};
    for (const auto& known : LETTERS) {
        if (name != known.name) {
            continue;
        }
        GlyphStyle style;
        if ((!paper_cut::GetPromptStyle(&style) || style == GlyphStyle::Switch) && portGameFontHas(known.letter)) {
            *out += known.letter;
        } else {
            *out += features::ToWide(std::string("[") + portButtonsWords(known.token, 1) + "]");
        }
        return true;
    }
    for (const auto& icon : ICONS) {
        if (name == icon.from) {
            name = icon.to;
            break;
        }
    }
    if (std::none_of(std::begin(KNOWN_ICONS), std::end(KNOWN_ICONS), [&](const char* known) { return name == known; })) {
        return false;
    }
    // a text among a tag's values: its size in bytes, then its letters
    const std::u16string wide = features::ToWide(name);
    const std::u16string data = static_cast<char16_t>(wide.size() * 2) + wide;
    AddTag(out, msg::TAG_GROUP_CONTROL, msg::TAG_BUTTON_ICON, data.data(), data.size() * 2);
    return true;
}

void AddColor(std::u16string* out, u32 rgba) {
    const u8 bytes[] = {static_cast<u8>(rgba >> 24), static_cast<u8>(rgba >> 16), static_cast<u8>(rgba >> 8), static_cast<u8>(rgba)};
    AddTag(out, msg::TAG_GROUP_SYSTEM, msg::TAG_COLOR, bytes, sizeof(bytes));
}

/** `mark` is what stands between '<' and '>'. False: none of the marks that this game can show; it is left out. */
bool AddMark(std::u16string* out, const std::string& mark) {
    const size_t space = mark.find(' ');
    const std::string name = mark.substr(0, space);
    const char* const value = space != std::string::npos ? mark.c_str() + space + 1 : "";
    if (name == "p") {
        // The page break ends the line too, and the game waits for the key there by itself ("<k>").
        while (!out->empty() && out->back() == u'\n') {
            out->pop_back();
        }
        AddTag(out, msg::TAG_GROUP_SYSTEM, msg::TAG_PAGE_BREAK);
    } else if (name == "col") {
        AddColor(out, static_cast<u32>(strtoul(value, nullptr, 16)));
    } else if (name == "/col") {
        AddColor(out, 0x000000ff);  // (the letters of the usual window)
    } else if (name == "scale") {
        AddTagOf<u16>(out, msg::TAG_GROUP_SYSTEM, msg::TAG_SIZE, static_cast<u16>(strtof(value, nullptr) * 100.0f + 0.5f));
    } else if (name == "/scale") {
        AddTagOf<u16>(out, msg::TAG_GROUP_SYSTEM, msg::TAG_SIZE, 100);
    } else if (name == "wait") {
        AddTagOf<s32>(out, msg::TAG_GROUP_CONTROL, msg::TAG_WAIT, atoi(value));
    } else if (name == "o") {
        AddTag(out, msg::TAG_GROUP_CONTROL, msg::TAG_STOP);
    } else if (name == "shake" || name == "/shake") {
        AddTagOf<u32>(out, msg::TAG_GROUP_VALUE, msg::TAG_SHAKE, name[0] != '/');
    } else if (name == "wave" || name == "/wave") {
        AddTagOf<u32>(out, msg::TAG_GROUP_VALUE, msg::TAG_WAVE, name[0] != '/');
    } else if (name == "icon") {
        return AddIcon(out, std::string(value, strcspn(value, " ")));
    } else {
        return false;
    }
    return true;
}

/** Goes through a text: `letters` for each stretch without marks, `mark` for each of them. */
template <typename Letters, typename Mark>
void Walk(const char* text, Letters letters, Mark mark) {
    const char* from = text;
    const char* at = text;
    while (*at != '\0') {
        // as Paper Cut's own code tells a mark from a '<' of the text
        const size_t length = *at == '<' && strchr(" \t\r\n<>", at[1]) == nullptr ? strcspn(at + 1, "<>\n") : 0;
        if (length == 0 || at[1 + length] != '>') {
            at++;
            continue;
        }
        letters(std::string(from, at));
        mark(std::string(at + 1, length));
        at = from = at + length + 2;
    }
    letters(std::string(from, at));
}

/** The languages' own names in the choices of a language: in English where the game's letters, those of its language, lack them. */
const char* GetWritableName(const char* text) {
    static const struct {
        const char* own;
        unsigned letter;  // one that tells whether the game can write it
        const char* english;
    } NAMES[] = {{"日本語", 0x8a9e, "Japanese"},           {"한국어", 0xd55c, "Korean"},     {"简体中文", 0x7b80, "Chinese (simplified)"},
                 {"中文 (TW)", 0x4e2d, "Chinese (traditional)"}, {"Русский", 0x0439, "Russian"}};
    for (const auto& name : NAMES) {
        if (strcmp(text, name.own) == 0) {
            return portGameFontHas(name.letter) ? text : name.english;
        }
    }
    return text;
}

}  // namespace

std::u16string ToGameText(const char* text) {
    std::u16string out;
    bool isAfterPage = false;
    if (text == nullptr) {
        return out;
    }
    const std::string shown = portButtonsGame(GetWritableName(text));
    Walk(
        shown.c_str(),
        [&](const std::string& letters) {
            std::u16string wide = features::ToWide(letters);
            // (the way to a page, "Mods > Browse": the menu's font has no ">" and would show an empty box)
            if (wide.find(u'>') != std::u16string::npos && !portGameFontHas(u'>') && portGameFontHas(u'→')) {
                std::replace(wide.begin(), wide.end(), u'>', u'→');
            }
            if (isAfterPage && !wide.empty()) {  // the GameCube game's texts break the line after a "<p>"
                wide.erase(0, wide[0] == u'\n' ? 1 : 0);
                isAfterPage = false;
            }
            out += wide;
        },
        [&](const std::string& mark) {
            AddMark(&out, mark);
            isAfterPage = mark == "p";
        });
    return out;
}

std::u16string ToLetters(const std::u16string& text) {
    static const struct {
        const char16_t* name;
        char16_t letter;
    } s_Pictures[] = {{u"PAD_A", 0xe0e0},         {u"PAD_B", 0xe0e1},           {u"STICK", 0xe101},   {u"HM", 0x2665},         {u"PAD_X_ON", 0xe0e2},
                      {u"PAD_Y_ON", 0xe0e3},      {u"PAD_Z_OFF", 0xe0e7},       {u"BUTTON_L", 0xe0e4}, {u"BUTTON_R", 0xe0e5}, {u"ANM_PAD_A", 0xe0e0},
                      {u"ANM_PAD_START", 0xe0f1}, {u"ANM_STICK_RIGHT", 0xe101}, {u"AC_ON", 0x2605},   {u"black_key", 0x2605}};
    std::u16string out;
    for (size_t i = 0; i < text.size();) {
        const bool isTag = text[i] == LMS_CHAR_TAG && i + 3 < text.size();
        const size_t step = isTag ? 4 + text[i + 3] / 2 : text[i] == LMS_CHAR_TAG_END ? 3 : 1;
        // (the tag's values: the size of the name in bytes, then the name)
        if (isTag && step > 5 && i + step <= text.size() && text[i + 1] == msg::TAG_GROUP_CONTROL && text[i + 2] == msg::TAG_BUTTON_ICON) {
            const std::u16string name = text.substr(i + 5, text[i + 4] / 2);
            for (const auto& picture : s_Pictures) {
                if (name == picture.name) {
                    out += picture.letter;
                    break;
                }
            }
        } else {
            out.append(text, i, step);
        }
        i += step;
    }
    return out;
}

std::u16string ToPlainText(const char* text) {
    std::string out;
    if (text == nullptr) {
        return {};
    }
    const std::string shown = portButtonsWords(text, 1);
    Walk(shown.c_str(), [&](const std::string& letters) { out += letters; }, [](const std::string&) {});
    return features::ToWide(out);
}

std::u16string GetButtonWords(const char16_t* tag, size_t size) {
    static const struct {
        const char16_t* name;
        const char* token;
    } NAMES[] = {{u"PAD_A", "{A}"},          {u"PAD_B", "{B}"},         {u"PAD_X_ON", "{X}"},  {u"PAD_Y_ON", "{Y}"},        {u"PAD_Z_OFF", "{ZR}"}, {u"BUTTON_L", "{L}"},
                 {u"BUTTON_R", "{R}"},       {u"STICK", "{STICK}"},     {u"ANM_PAD_A", "{A}"}, {u"ANM_PAD_START", "{START}"}, {u"ANM_STICK_RIGHT", "{STICK}"}};
    static const struct {
        char16_t letter;
        const char* token;
    } LETTERS[] = {{0xe0e0, "{A}"}, {0xe0e1, "{B}"}, {0xe0e2, "{X}"},     {0xe0e3, "{Y}"},     {0xe0e4, "{L}"},    {0xe0e5, "{R}"},
                   {0xe0e6, "{Z}"}, {0xe0e7, "{ZR}"}, {0xe0f0, "{MINUS}"}, {0xe0f1, "{START}"}, {0xe0ef, "{START}"}, {0xe101, "{STICK}"}};
    for (const auto& known : LETTERS) {
        if (size > 0 && tag[0] == known.letter) {
            return features::ToWide(portButtonsWords(known.token, 1));
        }
    }
    if (size < 6 || tag[0] != LMS_CHAR_TAG || tag[1] != msg::TAG_GROUP_CONTROL || tag[2] != msg::TAG_BUTTON_ICON ||
        size < 5 + static_cast<size_t>(tag[4] / 2)) {
        return u"";
    }
    // (its values: the size of the name in bytes, then the name)
    const std::u16string name(tag + 5, tag[4] / 2);
    for (const auto& known : NAMES) {
        if (name == known.name) {
            return features::ToWide(portButtonsWords(known.token, 1));
        }
    }
    return u"";
}

std::string ToSpoken(const char16_t* text, size_t size) {
    std::u16string named;
    for (size_t i = 0; i < size && text[i] != 0;) {
        // (a tag's values may have a 0 among them, which is no end)
        const size_t step = text[i] != LMS_CHAR_TAG ? (text[i] == LMS_CHAR_TAG_END ? 3 : 1) : i + 3 < size ? 4 + text[i + 3] / 2 : size - i;
        const std::u16string button = GetButtonWords(text + i, size - i);
        named += button.empty() && step == 1 ? std::u16string(1, text[i]) : button;
        i += step;
    }
    std::string said = FromGameText(named.c_str());
    for (char& letter : said) {
        letter = letter == '\n' || letter == '\f' ? ' ' : letter;
    }
    return said;
}

std::string FromGameText(const char16_t* text) {
    std::u16string letters;
    for (; text != nullptr && *text != 0; text++) {
        if (*text == LMS_CHAR_TAG) {
            text += 3 + text[3] / 2;
        } else if (*text == LMS_CHAR_TAG_END) {
            text += 2;
        } else {
            letters += *text;
        }
    }
    std::string out(letters.size() * 3 + 1, '\0');
    nn::util::ConvertStringUtf16NativeToUtf8(&out[0], static_cast<int>(out.size()), msg::AsU16(letters.c_str()));
    out.resize(strlen(out.c_str()));
    return out;
}

}  // namespace paper_cut
}  // namespace pce
