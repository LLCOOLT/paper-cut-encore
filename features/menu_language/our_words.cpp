#include "our_words.h"

#include <ctype.h>
#include <string.h>

#include <algorithm>
#include <iterator>
#include <vector>

#include "port/tr.h"

namespace pce {
namespace menu_language {
namespace {

const char* const KINDS[] = {"%s", "%d", "%+d"};  // how Paper Cut's texts write a place

/** Where a place for a number or a name is: "{0}", "{name}", "%1", "%s". */
struct Place {
    size_t at, length;
};

size_t GetPlaceLength(const std::string& text, size_t at) {
    if (text[at] == '{') {
        const size_t end = text.find('}', at);
        const bool isPlace = end != std::string::npos && end > at + 1 && end - at < 12 &&
                             std::all_of(text.begin() + static_cast<long>(at) + 1, text.begin() + static_cast<long>(end), [](unsigned char c) { return islower(c) || isdigit(c); });
        return isPlace ? end - at + 1 : 0;
    }
    if (text[at] != '%' || at + 1 >= text.size()) {
        return 0;
    }
    if (text.compare(at, 3, "%+d") == 0) {
        return 3;
    }
    return text[at + 1] == 's' || text[at + 1] == 'd' || (text[at + 1] >= '1' && text[at + 1] <= '9') ? 2 : 0;
}

std::vector<Place> FindPlaces(const std::string& text) {
    std::vector<Place> places;
    for (size_t at = 0; at < text.size();) {
        const size_t length = GetPlaceLength(text, at);
        if (length > 0) {
            places.push_back({at, length});
        }
        at += std::max<size_t>(length, 1);
    }
    return places;
}

/** `text` with its places filled in the order that they have. */
std::string Fill(const std::string& text, const std::vector<Place>& places, const std::vector<std::string>& with) {
    std::string filled;
    size_t from = 0;
    for (size_t i = 0; i < places.size(); i++) {
        filled += text.substr(from, places[i].at - from) + with[i];
        from = places[i].at + places[i].length;
    }
    return filled + text.substr(from);
}

size_t CountLetters(const std::string& text) {
    return static_cast<size_t>(std::count_if(text.begin(), text.end(), [](unsigned char c) { return (c & 0xc0) != 0x80; }));
}

/** Lines about as long as ours, broken at the spaces. Languages without spaces are left to the window. */
std::string BreakLines(const std::string& text, size_t longest) {
    std::string lines, line;
    for (size_t at = 0; at < text.size();) {
        const size_t end = std::min(text.find(' ', at), text.size());
        const std::string word = text.substr(at, end - at);
        if (!line.empty() && CountLetters(line) + 1 + CountLetters(word) > longest) {
            lines += line + "\n";
            line.clear();
        }
        line += (line.empty() ? "" : " ") + word;
        at = end + 1;
    }
    return lines + line;
}

void RemoveAll(std::string* text, const std::string& mark, const char* with) {
    for (size_t at = 0; (at = text->find(mark, at)) != std::string::npos;) {
        text->replace(at, mark.size(), with);
        at += strlen(with);
    }
}

std::string TranslateWhole(const std::string& english) {
    if (const char* const text = portTrGame(english.c_str()); text != nullptr && english != text) {
        return text;
    }
    std::string flat = english;
    std::replace(flat.begin(), flat.end(), '\n', ' ');
    const std::vector<Place> places = FindPlaces(flat);
    if (flat.size() < 2 || places.size() > 3) {
        return "";
    }
    // The words, with a large or small first letter, and with other last marks. (A short label keeps its own mark.)
    std::vector<std::string> words = {flat};
    const auto add = [&words](std::string text) {
        if (!text.empty() && std::find(words.begin(), words.end(), text) == words.end()) {
            words.push_back(text);
        }
    };
    if (isalpha(static_cast<unsigned char>(flat[0]))) {
        std::string other = flat;
        other[0] = static_cast<char>(isupper(static_cast<unsigned char>(flat[0])) ? tolower(static_cast<unsigned char>(flat[0])) : toupper(static_cast<unsigned char>(flat[0])));
        add(other);
    }
    for (size_t i = 0, count = words.size(); i < count; i++) {
        const std::string text = words[i];
        const size_t end = text.find_last_not_of(".!");
        if (end == std::string::npos) {
            continue;
        }
        const std::string bare = text.substr(0, end + 1);
        for (const char* mark : {"", ".", "!"}) {
            add(bare + mark);
        }
        if (text.size() > 15) {
            add(text + "<k>");
            add(text + "<o>");
        }
    }
    for (const std::string& text : words) {
        const std::vector<Place> own = FindPlaces(text);
        size_t ways = 1;
        for (size_t i = 0; i < own.size(); i++) {
            ways *= std::size(KINDS);
        }
        for (size_t way = 0; way < ways; way++) {
            std::vector<std::string> kinds, ours;
            for (size_t i = 0, left = way; i < own.size(); i++, left /= std::size(KINDS)) {
                kinds.push_back(KINDS[left % std::size(KINDS)]);
                ours.push_back(text.substr(own[i].at, own[i].length));
            }
            std::string asked = Fill(text, own, kinds);
            const bool hasPercent = !own.empty() && text.find("}%") != std::string::npos;
            if (hasPercent) {  // (Paper Cut's are formats, in which it is written twice)
                for (const char* kind : KINDS) {
                    RemoveAll(&asked, std::string(kind) + "%", (std::string(kind) + "\x01").c_str());
                }
                RemoveAll(&asked, "\x01", "%%");
            }
            const char* const found = portTrGame(asked.c_str());
            if (found == nullptr || asked == found) {
                continue;
            }
            std::string translated = found;
            for (const char* mark : {"<k>", "<o>"}) {
                RemoveAll(&translated, mark, "");
            }
            RemoveAll(&translated, "<p>", " ");
            if (hasPercent) {
                RemoveAll(&translated, "%%", "\x01");
            }
            const std::vector<Place> theirs = FindPlaces(translated);
            if (theirs.size() != ours.size()) {
                continue;
            }
            translated = Fill(translated, theirs, ours);
            RemoveAll(&translated, "\x01", "%");
            if (english.find('\n') == std::string::npos) {
                return translated;
            }
            size_t longest = 0;
            for (size_t at = 0, end = 0; end != std::string::npos; at = end + 1) {
                end = english.find('\n', at);
                longest = std::max(longest, CountLetters(english.substr(at, end == std::string::npos ? end : end - at)));
            }
            return BreakLines(translated, std::max<size_t>(longest, 24) + 4);
        }
    }
    return "";
}

}  // namespace

std::string Translate(const std::string& english) {
    const std::string whole = TranslateWhole(english);
    if (!whole.empty() || english.find('\n') == std::string::npos) {
        return whole;
    }
    // Several of Paper Cut's sentences, a line each: all of them or none.
    std::string lines;
    for (size_t at = 0, end = 0; end != std::string::npos; at = end + 1) {
        end = english.find('\n', at);
        const std::string line = english.substr(at, end == std::string::npos ? end : end - at);
        const std::string translated = TranslateWhole(line);
        if (translated.empty()) {
            return "";
        }
        lines += (at > 0 ? "\n" : "") + translated;
    }
    return lines;
}

}  // namespace menu_language
}  // namespace pce
