// The texts call the pick by name: "Mario" becomes "Luigi", "Peach" or "Bowser" and the other way round, with the nicknames,
// titles and pronouns around it. The rules are Paper Cut's own (extern/paper_cut, play_as_text_pc.c), which know the
// GameCube game's six languages. The scripts that only this game has are swapped here, by the name alone.
//
// The swap is made as a text is looked up in its file, so its size, its width and its pages come out right by themselves.
#include <ctype.h>
#include <string.h>

#include <map>
#include <memory>
#include <mutex>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

#include "encore/play_as_text.h"
#include "own_texts.h"
#include "framework/package.h"
#include "framework/ready.h"
#include "port/luigi.h"
#include "port/play_as_text.h"
#include "port/tr.h"
#include "shared/shared.h"
#include "script/game.h"
#include "types.h"

namespace {

/** The names in the scripts that Paper Cut's rules don't know, in the order of PORT_PLAY_AS_*. */
const std::u16string_view kNames[][PORT_PLAY_AS_COUNT] = {
    {u"마리오", u"루이지", u"피치", u"쿠파"},
    {u"马力欧", u"路易吉", u"碧姬", u"酷霸"},
    {u"瑪利歐", u"路易吉", u"碧姬", u"庫巴"},
};
// The titles of books, plays and games, and the Koopa Bros., who have Bowser's name in these languages.
const std::u16string_view kNotAfter[] = {u"페이퍼 ", u"슈퍼 ", u"纸片", u"紙片"};
const std::u16string_view kNotBefore[] = {u"브라더", u"兄弟"};

// The marks of a tag (msg/lms.h): 0xe, group, type, the size of its data in bytes, the data; 0xf, group, type.
const char16_t TAG = 0xe, TAG_END = 0xf;
// Stands for a tag while the names are swapped: no letter, so a name beside a tag is still a name of its own.
const char16_t PLACE = 0x1;

/** Every text asked for as this pick: null where it stays as it is. The game holds on to a text, so none is thrown away. */
using Texts = std::unordered_map<std::u16string, std::unique_ptr<std::u16string>>;
std::map<std::pair<int, int>, Texts> s_Texts;  // by pick and language
std::mutex s_Mutex;

/** The characters that the tag, or the single character, at `text` takes; 0 at the end. */
size_t GetStep(const char16_t* text) {
    return *text == 0 ? 0 : *text == TAG ? 4 + (text[3] + 1) / 2 : *text == TAG_END ? 3 : 1;
}

bool StartsWith(std::u16string_view text, std::u16string_view start) { return text.substr(0, start.size()) == start; }
bool EndsWith(std::u16string_view text, std::u16string_view end) { return text.size() >= end.size() && text.substr(text.size() - end.size()) == end; }

/** Mario's name becomes the pick's, and the pick's Mario's. `row`: of kNames, since both Chinese scripts write some names alike. */
void SwapOtherScripts(std::u16string* text, int pick, int row) {
    const std::u16string_view mario = kNames[row][PORT_PLAY_AS_MARIO], own = kNames[row][pick];
    for (size_t at = 0; at < text->size();) {
        const std::u16string_view all = *text, rest = all.substr(at);
        const bool isMario = StartsWith(rest, mario);
        const std::u16string_view from = isMario ? mario : own, to = isMario ? own : mario;
        bool stays = pick == PORT_PLAY_AS_MARIO || (!isMario && !StartsWith(rest, own));
        for (const std::u16string_view word : kNotAfter) {
            stays = stays || (isMario && EndsWith(all.substr(0, at), word));
        }
        for (const std::u16string_view word : kNotBefore) {
            stays = stays || StartsWith(rest.substr(from.size()), word);
        }
        if (stays) {
            at++;
            continue;
        }
        // Who is at a loss for words says its beginning twice.
        size_t dots = at;
        while (dots > 0 && ((*text)[dots - 1] == u'…' || (*text)[dots - 1] == u' ')) {
            dots--;
        }
        if (dots < at && dots > 0 && (*text)[dots - 1] == from[0] && (*text)[dots] == u'…') {
            (*text)[dots - 1] = to[0];
        }
        text->replace(at, from.size(), to);
        at += to.size();
    }
}

/** The languages by their place in port/tr.h. */
enum { PLACE_ENGLISH = 0, PLACE_FRENCH = 2, PLACE_ITALIAN = 4 };

/** Words that the shared rules leave wrong in this game's texts: a space here is a space or the end of a line. */
struct Repair {
    int place;
    std::string_view from, to;
};
const Repair kRepairs[] = {
    // il that stands for nobody, and si before elle
    {PLACE_FRENCH, "s'elle vous ", "s'il vous "},
    {PLACE_FRENCH, "s'elle te ", "s'il te "},
    {PLACE_FRENCH, "s'elle ", "si elle "},
    {PLACE_FRENCH, "S'elle ", "Si elle "},
    {PLACE_FRENCH, "Elle ne faut ", "Il ne faut "},
    {PLACE_FRENCH, "elle ne faut ", "il ne faut "},
    {PLACE_FRENCH, "Elle faut ", "Il faut "},
    {PLACE_FRENCH, "elle faut ", "il faut "},
    {PLACE_FRENCH, "Elle y ", "Il y "},
    {PLACE_FRENCH, "elle y ", "il y "},
    {PLACE_FRENCH, "Elle semblerait que ", "Il semblerait que "},
    {PLACE_FRENCH, "elle semblerait que ", "il semblerait que "},
    // the plumber's article
    {PLACE_ITALIAN, "l'principessa", "la principessa"},
    {PLACE_ITALIAN, "L'principessa", "La principessa"},
    {PLACE_ITALIAN, "l'Koopa", "il Koopa"},
    {PLACE_ITALIAN, "L'Koopa", "Il Koopa"},
};

/** Where `words` stand in `text` from `at` on, a space being the end of a line as well. */
size_t FindWords(std::string_view text, std::string_view words, size_t at) {
    for (; at + words.size() <= text.size(); at++) {
        size_t i = 0;
        while (i < words.size() && (text[at + i] == words[i] || (words[i] == ' ' && text[at + i] == '\n'))) {
            i++;
        }
        if (i == words.size()) {
            return at;
        }
    }
    return std::string::npos;
}

/** Puts right what the swap from `source` to `text` left wrong; what `source` says itself stays. */
void RepairWords(std::string_view source, std::string* text, int place) {
    for (const Repair& repair : kRepairs) {
        if (repair.place != place || FindWords(source, repair.from, 0) != std::string::npos) {
            continue;
        }
        for (size_t at = 0; (at = FindWords(*text, repair.from, at)) != std::string::npos;) {
            // the space at the end stays the one that the text has
            const bool hasEnd = repair.from.back() == ' ';
            text->replace(at, repair.from.size() - hasEnd, repair.to.substr(0, repair.to.size() - hasEnd));
            at += repair.to.size() - hasEnd;
        }
    }
    // "hers" at the end of a line, with what is hers in the next
    constexpr std::string_view HERS = "hers\n";
    if (place == PLACE_ENGLISH && source.find(HERS) == std::string_view::npos) {
        for (size_t at = 0; (at = text->find(HERS, at)) != std::string::npos; at++) {
            const size_t next = at + HERS.size();
            const bool isWord = at == 0 || !isalpha(static_cast<unsigned char>((*text)[at - 1]));
            if (isWord && next < text->size() && isalpha(static_cast<unsigned char>((*text)[next]))) {
                text->erase(at + 3, 1);
            }
        }
    }
}

/** `text` with the names swapped, or null when it has none. */
std::unique_ptr<std::u16string> Swap(const std::u16string& text, int pick, const std::string& label, int language) {
    std::u16string plain;
    std::vector<std::u16string_view> tags;
    for (size_t i = 0; i < text.size();) {
        const size_t step = GetStep(text.c_str() + i);
        if (step == 0) {
            break;
        }
        const bool isTag = text[i] == TAG || text[i] == TAG_END;
        if (isTag) {
            tags.push_back(std::u16string_view(text).substr(i, step));
        }
        plain += isTag ? PLACE : text[i];
        i += step;
    }
    const std::string utf8 = pce::shared::ToUtf8(plain);
    std::u16string swapped = plain;
    if (portPlayAsHasName(utf8.c_str(), pick)) {
        std::vector<char> out(utf8.size() * 2 + 64);
        portPlayAsSwapTextTag(utf8.c_str(), out.data(), pick, PORT_TEXT_UTF8, language, label.empty() ? nullptr : label.c_str());
        std::string words = out.data();
        RepairWords(utf8, &words, language);
        swapped = pce::features::ToWide(words);
    }
    // (a pack's character is known to the rules above only)
    const int gameLanguage = sys::g_Language;
    const int row = gameLanguage == nn::settings::Language_Korean ? 0
                    : gameLanguage == nn::settings::Language_Taiwanese || gameLanguage == nn::settings::Language_TraditionalChinese ? 2
                    : gameLanguage == nn::settings::Language_Chinese || gameLanguage == nn::settings::Language_SimplifiedChinese ? 1 : -1;
    if (row >= 0 && pick < PORT_PLAY_AS_COUNT) {
        SwapOtherScripts(&swapped, pick, row);
    }
    if (swapped == plain) {
        return nullptr;
    }
    auto result = std::make_unique<std::u16string>();
    size_t tag = 0;
    for (const char16_t c : swapped) {
        if (c != PLACE) {
            *result += c;
        } else if (tag < tags.size()) {
            result->append(tags[tag++]);
        }
    }
    // Should a tag have gone lost, the text would no longer do what it has to: then it stays as it was.
    return tag == tags.size() ? std::move(result) : nullptr;
}

}  // namespace

const void* pce_SwapNames(const void* text, std::string (*getLabel)(const void* file, int index), const void* file, int index) {
    if (text == nullptr || !pce::features::IsReady("play_as")) {
        return text;
    }
    const int pick = portPlayAsText();
    if (pick <= PORT_PLAY_AS_MARIO) {
        return text;
    }
    const char16_t* source = static_cast<const char16_t*>(text);
    size_t length = 0;
    for (size_t step; (step = GetStep(source + length)) != 0;) {
        length += step;
    }
    std::lock_guard<std::mutex> lock(s_Mutex);
    const auto made = s_Texts[{pick, static_cast<int>(sys::g_Language)}].try_emplace(std::u16string(source, length));
    if (made.second) {
        made.first->second = Swap(made.first->first, pick, getLabel(file, index), portPlayAsGameTextLang());
    }
    return made.first->second != nullptr ? made.first->second->c_str() : text;
}

namespace {

/** Texts that keep the names whoever is picked: they are names themselves, or tell the picks apart (portPlayAsKeepsMario). */
bool KeepsNames(const std::string& label) {
    for (const char* start : {"BROTHERS_", "CHARACTER_PACKS_", "EXPORT_CHARACTERS_", "LAUNCHER_", "LUIGI", "PLAY_AS_", "SPM_GUESTS_SPM_SPRITES", "VERSUS_",
                              "WARDROBE_", "WHO_SPEAKS_NAME_", "BATTLE_INFO_DANGER_", "BATTLE_INFO_CROWD_"}) {
        if (label.compare(0, strlen(start), start) == 0) {
            return true;
        }
    }
    for (const char* end : {"_LUIGI", "_ONLY_MARIO"}) {
        if (label.size() >= strlen(end) && label.compare(label.size() - strlen(end), std::string::npos, end) == 0) {
            return true;
        }
    }
    return false;
}

}  // namespace

const std::u16string* pce::play_as::SwapOwnText(const std::string& label, const std::u16string* text) {
    if (text == nullptr || !features::IsReady("play_as")) {
        return text;
    }
    const int pick = portPlayAsText();
    if (pick <= PORT_PLAY_AS_MARIO || KeepsNames(label)) {
        return text;
    }
    std::lock_guard<std::mutex> lock(s_Mutex);
    const auto made = s_Texts[{pick, static_cast<int>(sys::g_Language)}].try_emplace(*text);
    if (made.second) {
        made.first->second = Swap(made.first->first, pick, "", portTrLanguage());
    }
    return made.first->second != nullptr ? made.first->second.get() : text;
}
