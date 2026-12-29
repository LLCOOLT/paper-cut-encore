// "Text from the original" and "Vivian's lines as in the remake": the texts of the player's own GameCube disc in this game.
//
// Most texts have the same label in both games. The disc's is taken as it is asked for and made this game's: its marks for a wait,
// the key, a new page, colours and loud letters become this game's tags, and its lines are joined, since this game's windows are
// wider (framework/fit_text.cpp breaks them again). What the scripts need of a text comes from this game's own: its choices, where
// it stops for the script, and the values it is given. A text whose values or choices can't be matched stays this game's.
#include "disc_text.h"

#include <string.h>

#include <algorithm>
#include <deque>
#include <mutex>
#include <unordered_map>
#include <vector>

#include "disc_files.h"
#include "framework/kit.h"
#include "framework/package.h"
#include "msg/lms.h"
#include "msg/manager.h"
#include "msg/tag.h"
#include "port/settings.h"

namespace linked {
namespace {

using namespace msg;
typedef std::u16string Text;

const u16 VALUE_TAGS[] = {TAG_VALUE, TAG_VALUE2};

/** The texts that this game rewrote about Vivian (port/remake_vivian.h). */
const char* const VIVIAN[] = {
    "stg2_win_e07_02_02", "stg2_win_e07_02_03", "stg2_win_e07_02_04", "stg2_win_e07_02_05_kur", "stg2_win_e07_02_05_nok",
    "stg2_win_e07_02_06", "stg2_win_e07_02_07", "stg2_win_e07_02_08", "stg2_win_e07_02_09", "stg2_win_e07_02_10",
    "btl_hlp_vivian", "menu_enemy_112", "msg_menu_party_vivi", "stg4_usu_121", "ep_41",
};
bool IsVivians(const std::string& label) {
    return std::any_of(std::begin(VIVIAN), std::end(VIVIAN), [&](const char* known) { return label == known; });
}

int* const s_All = portSettingsDeclare("disc_text", 0, 0, 1);
int* const s_Vivian = portSettingsDeclare("remake_vivian_lines", 1, 0, 1);

std::recursive_mutex& s_Lock = *new std::recursive_mutex;
struct Made {
    const Text* text = nullptr;  // null: this game's stays
    const void* own = nullptr;   // the file whose text it was made with
};
struct Store {
    std::unordered_map<std::string, std::string> disc;  // as on the disc
    std::unordered_map<std::string, Made> made;
    std::deque<Text> texts;  // never thrown away: a window may still read one
    unsigned generation = 0;
    s32 language = -1;
    bool isJapanese = false;  // its letters take two bytes
};
Store& s_Store = *new Store;

// ---- The disc's texts ----

/** Under the lock. */
void ReadTexts() {
    const unsigned generation = GetDiscGeneration();
    const s32 language = static_cast<s32>(sys::g_Language);
    if (generation == s_Store.generation && language == s_Store.language) {
        return;
    }
    s_Store.generation = generation;
    s_Store.language = language;
    s_Store.disc.clear();
    s_Store.made.clear();
    bool isJapanese = false;
    const std::string folder = HasDisc() ? GetDiscTextFolder(&isJapanese) : "";
    s_Store.isJapanese = isJapanese;
    if (folder.empty() || (isJapanese && language != static_cast<s32>(nn::settings::Language_Japanese))) {
        return;  // (a Japanese disc has its own language only)
    }
    for (const std::string& path : ListDiscFiles(folder)) {
        const std::vector<uint8_t> file = ReadDiscFile(path);
        const char *at = reinterpret_cast<const char*>(file.data()), *const end = at + file.size();
        while (at < end) {
            const size_t label = strnlen(at, end - at);
            if (label == 0 || at + label + 1 >= end) {
                break;
            }
            const char* const text = at + label + 1;
            const size_t size = strnlen(text, end - text);
            // (some were never translated: their letters are bytes that no European text has)
            const bool isForeign = std::any_of(text, text + size, [](char c) { return static_cast<uint8_t>(c) >= 0x80 && static_cast<uint8_t>(c) < 0xa0; });
            if ((!isForeign || isJapanese) && size > 0) {
                s_Store.disc.emplace(std::string(at, label), std::string(text, size));
            }
            at = text + size + 1;
        }
    }
    fprintf(stderr, "[gc text] %d texts from %s\n", static_cast<int>(s_Store.disc.size()), folder.c_str());
}

// ---- This game's text for the label ----

/** What is taken over of this game's text. */
struct Own {
    std::vector<Text> values, lines;
    Text cursor, select, head;                      // (head: centred, and the like, before the first letter)
    std::vector<std::pair<size_t, Text>> stops;     // the page, and what stops there
    std::vector<char16_t> buttons;
    Text ink, strong;                               // the letters' own colour, and the first other
    size_t pages = 1, breaks = 0;
    bool isSpoken = false, hasKey = false, hasWait = false, endsWithKey = false, isCentered = false;
    bool stopsAtEnd = false;
};

size_t GetSize(const char16_t* text, size_t left) {
    return text[0] == LMS_CHAR_TAG && left >= 4 ? std::min<size_t>(4 + text[3] / 2, left) : text[0] == LMS_CHAR_TAG_END ? std::min<size_t>(3, left) : 1;
}

bool IsInk(const Text& colour) {
    // Black and white and what is between are the window's letters.
    if (colour.size() < 6) {
        return true;
    }
    const int red = colour[4] & 0xff, green = colour[4] >> 8, blue = colour[5] & 0xff;
    return red == green && green == blue;
}

Own ReadOwn(const char16_t* text, size_t count) {
    Own own;
    own.lines.emplace_back();
    bool hasLetters = false;
    for (size_t i = 0; i < count && text[i] != 0;) {
        const size_t size = GetSize(text + i, count - i);
        const Text part(text + i, size);
        if (part[0] == LMS_CHAR_TAG && size >= 4) {
            const u16 group = part[1], type = part[2];
            if (group == TAG_GROUP_SYSTEM && type == TAG_PAGE_BREAK) {
                own.pages++;
                own.isSpoken = true;
            } else if (group == TAG_GROUP_SYSTEM && type == TAG_COLOR) {
                (IsInk(part) ? own.ink : own.strong) = (IsInk(part) || own.strong.empty()) ? part : own.strong;
            } else if (group == TAG_GROUP_CONTROL) {
                own.endsWithKey = type == TAG_KEY || (own.endsWithKey && type != TAG_WAIT);
                switch (type) {
                case TAG_KEY: own.hasKey = own.isSpoken = true; break;
                case TAG_WAIT: own.hasWait = true; break;
                case TAG_STOP:
                    own.stops.emplace_back(own.pages - 1, part);
                    own.stopsAtEnd = true;
                    own.isSpoken = true;
                    break;
                case TAG_SELECT: own.select = part; break;
                case TAG_CHOICE_CURSOR: own.cursor = part; break;
                case TAG_KEY_X: own.head += part; break;
                default: break;
                }
            } else if (group == TAG_GROUP_ALIGN && !hasLetters) {
                own.isCentered = own.isCentered || type == TAG_ALIGN_CENTER;
                own.head += type == TAG_ALIGN_MIDDLE ? part : Text();
            } else if (group == TAG_GROUP_GRAMMAR || group == TAG_GROUP_NUMBER ||
                       (group == TAG_GROUP_VALUE && (std::find(std::begin(VALUE_TAGS), std::end(VALUE_TAGS), type) != std::end(VALUE_TAGS) ||
                                                     (type >= TAG_YOSHI_NAME && type <= TAG_LOTTERY_NUMBER && type != TAG_GAME_VALUE)))) {
                own.values.push_back(part);
            }
        } else if (size == 1) {
            if (part[0] == u'\n') {
                own.lines.emplace_back();
                own.breaks++;
                i += size;
                continue;
            }
            if (part[0] >= 0xe0a0 && part[0] < 0xe200) {
                own.buttons.push_back(part[0]);
            }
            hasLetters = hasLetters || part[0] != u' ';
            own.endsWithKey = false;
            own.stopsAtEnd = false;
        }
        own.lines.back() += part;
        i += size;
    }
    return own;
}

// ---- The disc's text made this game's ----

Text MakeTag(u16 group, u16 type, const void* bytes = nullptr, size_t size = 0) {
    Text tag = {LMS_CHAR_TAG, group, type, static_cast<char16_t>(size)};
    for (size_t i = 0; i + 1 < size; i += 2) {
        char16_t part;
        memcpy(&part, static_cast<const uint8_t*>(bytes) + i, 2);
        tag.push_back(part);
    }
    return tag;
}
Text MakeWait(u32 milliseconds) { return MakeTag(TAG_GROUP_CONTROL, TAG_WAIT, &milliseconds, 4); }
Text MakeFlag(u16 type, u32 isOn) { return MakeTag(TAG_GROUP_VALUE, type, &isOn, 4); }
Text MakeGrow(f32 factor) { return MakeTag(TAG_GROUP_VALUE, TAG_GROW, &factor, 4); }
Text MakeSize(f32 percent) {
    const u16 size = static_cast<u16>(percent + 0.5f);
    return MakeTag(TAG_GROUP_SYSTEM, TAG_SIZE, &size, 2);
}
Text MakeColour(u32 rgba) {
    const u8 bytes[] = {static_cast<u8>(rgba >> 24), static_cast<u8>(rgba >> 16), static_cast<u8>(rgba >> 8), static_cast<u8>(rgba)};
    return MakeTag(TAG_GROUP_SYSTEM, TAG_COLOR, bytes, 4);
}

/** The disc's bytes are the letters of Western Europe, with signs of its own in three places. */
char16_t GetLetter(uint8_t c) {
    switch (c) {
    case 0xa4: return 0xe202;
    case 0xde: return 0xe203;
    default: return c;
    }
}

/** The Japanese disc's letter that begins at `text`, whose second byte is taken with it. */
char16_t GetJapaneseLetter(const std::string& text, size_t* at) {
    static const struct {
        u16 number;
        char16_t letter;
    } LETTERS[] = {
#include "disc_letters.inc"
    };
    const uint8_t first = static_cast<uint8_t>(text[*at]);
    const bool isTwo = (first >= 0x81 && first < 0xa0) || first >= 0xe0;
    if (!isTwo || *at + 1 >= text.size()) {
        return first >= 0xa1 && first < 0xe0 ? static_cast<char16_t>(0xff61 + first - 0xa1) : first;  // (the narrow letters, or Latin)
    }
    const u16 number = static_cast<u16>(first << 8 | static_cast<uint8_t>(text[++*at]));
    const auto found = std::lower_bound(std::begin(LETTERS), std::end(LETTERS), number, [](const auto& row, u16 wanted) { return row.number < wanted; });
    return found != std::end(LETTERS) && found->number == number ? found->letter : u'?';
}

/** This game's texts take their values one after the other, by the number in the tag. */
class Values {
public:
    explicit Values(const Own& own) : m_Own(own) {}
    /** The next value of the message; false: this game's text has none left. */
    bool TakeNext(Text* out) {
        for (; m_Next < m_Own.values.size(); m_Next++) {
            const Text& value = m_Own.values[m_Next];
            if (value[1] == TAG_GROUP_VALUE || (value[1] == TAG_GROUP_NUMBER && value[2] == TAG_NUMBER)) {
                *out += value;
                m_Next++;
                return true;
            }
        }
        return false;
    }
    const Text* Find(u16 group, std::initializer_list<u16> types) const {
        for (const u16 type : types) {
            for (const Text& value : m_Own.values) {
                if (value[1] == group && value[2] == type) {
                    return &value;
                }
            }
        }
        return nullptr;
    }

private:
    const Own& m_Own;
    size_t m_Next = 0;
};

bool Convert(const std::string& disc, const Own& own, Text* made) {
    Text out;
    Values values(own);
    const Text ink = !own.ink.empty() ? own.ink : MakeColour(0x000000b2), strong = !own.strong.empty() ? own.strong : MakeColour(0xe61b00cc);
    const bool isTimed = own.hasKey || own.hasWait || !own.stops.empty();
    const Text pageBreak = MakeTag(TAG_GROUP_SYSTEM, TAG_PAGE_BREAK), key = MakeTag(TAG_GROUP_CONTROL, TAG_KEY);
    size_t button = 0;
    bool isPageNew = true, hasArticle = false;
    std::vector<size_t> pageStarts = {0};
    for (size_t i = 0; i < disc.size(); i++) {
        const char c = disc[i];
        if (c == '%' && i + 1 < disc.size()) {
            size_t end = i + 1;
            while (end < disc.size() && strchr("0123456789-+ .", disc[end]) != nullptr) {
                end++;
            }
            if (end < disc.size() && disc[end] == '%') {
                out.push_back(u'%');
            } else if (end >= disc.size() || strchr("dsux", disc[end]) == nullptr || !values.TakeNext(&out)) {
                return false;
            }
            i = end;
            isPageNew = false;
            continue;
        }
        if (c == '<') {
            const size_t end = disc.find('>', i);
            if (end == std::string::npos) {
                return false;
            }
            const std::string tag = disc.substr(i + 1, end - i - 1), name = tag.substr(0, tag.find(' '));
            const char* const rest = tag.size() > name.size() ? tag.c_str() + name.size() + 1 : "";
            i = end;
            if (name == "k") {
                out += isTimed && own.hasKey ? key : Text();
            } else if (name == "p") {
                if (!isPageNew) {
                    while (!out.empty() && out.back() == u' ') {
                        out.pop_back();
                    }
                    out += pageBreak;
                    pageStarts.push_back(out.size());
                    isPageNew = true;
                }
            } else if (name == "wait") {
                out += isTimed ? MakeWait(static_cast<u32>(strtoul(rest, nullptr, 10))) : Text();
            } else if (name == "dynamic") {
                out += MakeGrow(3.0f);
            } else if (name == "/dynamic") {
                out += MakeGrow(1.0f);
            } else if (name == "scale") {
                out += MakeSize(std::clamp(strtof(rest, nullptr), 0.3f, 2.5f) * 100.0f);
            } else if (name == "/scale") {
                out += MakeSize(100.0f);
            } else if (name == "shake" || name == "/shake") {
                out += MakeFlag(TAG_SHAKE, name[0] != '/');
            } else if (name == "wave" || name == "/wave") {
                out += MakeFlag(TAG_WAVE, name[0] != '/');
            } else if (name == "col") {
                const u32 colour = static_cast<u32>(strtoul(rest, nullptr, 16));
                out += colour == 0xc00000ff || colour == 0xff0000ff ? strong : MakeColour(colour);
            } else if (name == "/col") {
                out += ink;
            } else if (name == "NUM") {
                const Text* const number = values.Find(TAG_GROUP_NUMBER, {TAG_NUMBER});
                if (number != nullptr) {
                    out += *number;
                } else if (!values.TakeNext(&out)) {
                    return false;
                }
                isPageNew = false;
            } else if (name == "S") {
                const Text* const ending = values.Find(TAG_GROUP_NUMBER, {TAG_PLURAL_S, TAG_PLURAL_X});
                if (ending == nullptr) {
                    return false;
                }
                out += *ending;
            } else if (name == "AN" || name == "ITEM" || (name.size() > 5 && name.compare(name.size() - 5, 5, "_ITEM") == 0)) {
                hasArticle = hasArticle || name != "ITEM";
                if (name != "AN") {
                    // With an article this game's text has both in one tag, without one the name alone.
                    const Text* item = nullptr;
                    for (const Text& value : own.values) {
                        const bool isName = value[1] == TAG_GROUP_GRAMMAR && (value[2] == TAG_NAME || value[2] == TAG_NAME_OF);
                        if (value[1] == TAG_GROUP_GRAMMAR && isName != hasArticle) {
                            item = &value;
                            break;
                        }
                    }
                    if (item == nullptr) {
                        return false;
                    }
                    out += *item;
                }
                isPageNew = false;
            } else if (name == "icon") {
                if (strncmp(rest, "PAD_", 4) == 0 || strncmp(rest, "STICK", 5) == 0 || !own.buttons.empty()) {
                    if (button >= own.buttons.size()) {
                        return false;
                    }
                    out.push_back(own.buttons[button++]);
                    isPageNew = false;
                }
            }
            // Its windows, its sounds and the places of its letters are left out: this game chooses its own. A new line behind a
            // mark is the mark's.
            if (i + 1 < disc.size() && disc[i + 1] == '\n') {
                i++;
                if (!isPageNew && name != "p" && !out.empty() && out.back() != u' ' && own.cursor.empty()) {
                    out.push_back(u' ');
                }
            }
            continue;
        }
        if (c == '\n') {
            const bool isJoined = !s_Store.isJapanese && own.cursor.empty() && (own.isSpoken || own.breaks == 0) && !own.isCentered;
            if (!isJoined) {
                out.push_back(u'\n');
            } else if (!out.empty() && out.back() != u' ' && !isPageNew) {
                out.push_back(u' ');
            }
            continue;
        }
        if (c == ' ' && !out.empty() && out.back() == u' ') {
            continue;
        }
        out.push_back(s_Store.isJapanese ? GetJapaneseLetter(disc, &i) : GetLetter(static_cast<uint8_t>(c)));
        isPageNew = false;
    }
    if (button != own.buttons.size()) {
        return false;
    }
    while (!out.empty() && (out.back() == u' ' || out.back() == u'\n')) {
        out.pop_back();
    }
    if (!own.cursor.empty()) {
        // A list of answers: the script knows them by their number.
        if (static_cast<size_t>(std::count(out.begin(), out.end(), u'\n')) + 1 != own.lines.size()) {
            return false;
        }
        out = own.cursor + out;
    }
    // Where the script goes on with the text it has to stop, on the same page if there is one.
    const auto endsWith = [&](const Text& tail) { return out.size() >= tail.size() && out.compare(out.size() - tail.size(), tail.size(), tail) == 0; };
    if (!own.stopsAtEnd && own.endsWithKey && !endsWith(key)) {
        out += key;
    } else if (!own.endsWithKey && endsWith(key)) {
        out.resize(out.size() - key.size());
    }
    for (size_t i = own.stops.size(); i-- > 0;) {
        const bool isLast = i + 1 == own.stops.size() && own.stopsAtEnd;
        const size_t page = std::min(own.stops[i].first, pageStarts.size() - 1);
        out.insert(isLast ? out.size() : pageStarts[page], own.stops[i].second);
    }
    if (own.isCentered) {
        out = MakeTag(TAG_GROUP_ALIGN, TAG_ALIGN_CENTER) + out + Text{LMS_CHAR_TAG_END, TAG_GROUP_ALIGN, TAG_ALIGN_CENTER};
    }
    *made = own.head + out + own.select;
    return true;
}

bool IsWanted(const std::string& label) {
    if (IsVivians(label)) {
        return s_Vivian != nullptr && *s_Vivian == 0;
    }
    return s_All != nullptr && *s_All != 0;
}

const Text* Find(const char* label) {
    if (label == nullptr || s_All == nullptr || s_Vivian == nullptr || (*s_All == 0 && *s_Vivian != 0) || msg::g_Manager == nullptr) {
        return nullptr;
    }
    const std::lock_guard<std::recursive_mutex> lock(s_Lock);
    ReadTexts();
    if (s_Store.disc.empty()) {
        return nullptr;
    }
    const std::string name(label, strcspn(label, "#"));
    const auto disc = s_Store.disc.find(name);
    if (disc == s_Store.disc.end() || !IsWanted(name)) {
        return nullptr;
    }
    for (const auto& entry : msg::g_Manager->m_Files) {
        if (!entry.first->isFlag(fs::File::FLAG_READY)) {
            continue;
        }
        const LMS_MessageBinary* const binary = entry.first->m_Binary;
        Made& made = s_Store.made[name];
        if (made.own == binary) {
            return made.text;
        }
        const s32 index = LMS_GetTextIndexByLabel(binary, name.c_str());
        if (index < 0) {
            continue;
        }
        const Own own = ReadOwn(static_cast<const char16_t*>(LMS_GetTextByLabel(binary, name.c_str())), LMS_GetTextSize(binary, index) / sizeof(char16_t));
        Text text;
        made.own = binary;
        made.text = nullptr;
        if (Convert(disc->second, own, &text)) {
            // (the same text may be made again after its file was loaded anew)
            const auto same = std::find(s_Store.texts.rbegin(), s_Store.texts.rend(), text);
            made.text = same != s_Store.texts.rend() ? &*same : &s_Store.texts.emplace_back(text);
        } else {
            fprintf(stderr, "[gc text] %s: other values or answers, this game's stays\n", name.c_str());
        }
        return made.text;
    }
    return nullptr;
}

const bool s_IsAdded = [] {
    portSettingsAddToggle("Language", "Text from the original",
                          "The words of the GameCube game, from your linked disc of it, wherever both games have the same text. A European disc has "
                          "five languages; the one that the game's text is in now is taken.",
                          0, "disc_text", "gamecube original text script translation words 2004 link disc");
    portSettingsSetShown("disc_text", [] { return HasDisc() ? 1 : 0; });
    return true;
}();

}  // namespace

bool IsDiscText(const char* label) { return Find(label) != nullptr; }

std::u16string GetDiscText(const std::string& label) {
    const std::lock_guard<std::recursive_mutex> lock(s_Lock);
    ReadTexts();
    const auto found = s_Store.disc.find(label);
    Text text;
    for (const char c : found != s_Store.disc.end() ? found->second : std::string()) {
        text.push_back(GetLetter(static_cast<uint8_t>(c)));
    }
    return text;
}

}  // namespace linked

/** The features have no text of this label: the disc's, if the player wants it (framework/package.cpp). */
const u16* pce_GetDiscText(const char* label, s32* size) {
    const std::u16string* const text = linked::Find(label);
    if (text != nullptr && size != nullptr) {
        *size = static_cast<s32>((text->size() + 1) * sizeof(char16_t));
    }
    return text != nullptr ? msg::AsU16(text->c_str()) : nullptr;
}

/** Whether a text is the disc's and no feature's: it counts as read, as the game's own does (msg/message.cpp). */
bool pce_IsDiscText(const char* label) { return pce::features::FindText(label) == nullptr && linked::IsDiscText(label); }

// ---- Vivian's lines (port/remake_vivian.h) ----

extern "C" {
int portRemakeVivianLinked(void) { return linked::HasDisc() ? 1 : 0; }
int portRemakeVivianSource(void) { return 0; }
}
