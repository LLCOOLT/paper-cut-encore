// Texts of mods, and so fan translations: lines "LABEL = text", UTF-8, with "\n" for a new line and "\p" for a new page.
// The labels are those of the game's message files. The game's tags (colours, waiting, choices ...) are written as
// {GROUP.TYPE} or {GROUP.TYPE:BYTES}, with the bytes in hexadecimal as they are in a message file, and {/GROUP.TYPE} ends
// a stretch. A line without tags is a plain text.
#include <stdio.h>
#include <stdlib.h>

#include <algorithm>
#include <map>

#include "../framework/kit.h"
#include "../framework/package.h"
#include "../shared/shared.h"
#include "mods.h"
#include "msg/lms.h"
#include "msg/manager.h"
#include "msg/message_file.h"
#include "msg/tag.h"
#include "nn/settings/settings_Language.h"
#include "nn/util/util_CharacterEncoding.h"
#include "script/game.h"

namespace pce {
namespace mods {
namespace {

namespace stdfs = std::filesystem;

/** Writes the tag between the braces. False: it isn't one, and the braces stay as they are. */
bool WriteTag(const std::string& tag, std::u16string* text) {
    const bool isEnd = !tag.empty() && tag[0] == '/';
    const char* at = tag.c_str() + (isEnd ? 1 : 0);
    char* end;
    const unsigned long group = strtoul(at, &end, 10);
    if (end == at || *end != '.') {
        return false;
    }
    at = end + 1;
    const unsigned long type = strtoul(at, &end, 10);
    if (end == at || group > 0xffff || type > 0xffff) {
        return false;
    }
    std::string bytes;
    if (*end == ':' && !isEnd) {
        for (at = end + 1; isxdigit(static_cast<unsigned char>(at[0])) && isxdigit(static_cast<unsigned char>(at[1])); at += 2) {
            const char digits[] = {at[0], at[1], '\0'};
            bytes.push_back(static_cast<char>(strtoul(digits, nullptr, 16)));
        }
        end = const_cast<char*>(at);
    }
    // The size of a tag is even in the game's files: the text after it is made of 16-bit letters.
    if (*end != '\0' || bytes.size() % 2 != 0) {
        return false;
    }
    text->push_back(static_cast<char16_t>(isEnd ? LMS_CHAR_TAG_END : LMS_CHAR_TAG));
    text->push_back(static_cast<char16_t>(group));
    text->push_back(static_cast<char16_t>(type));
    if (!isEnd) {
        text->push_back(static_cast<char16_t>(bytes.size()));
        for (size_t i = 0; i < bytes.size(); i += 2) {
            text->push_back(static_cast<char16_t>(static_cast<unsigned char>(bytes[i]) | static_cast<unsigned char>(bytes[i + 1]) << 8));
        }
    }
    return true;
}

std::u16string MakeText(const std::string& line) {
    std::u16string text;
    std::string plain;
    const auto flush = [&] {
        text += features::ToWide(plain);
        plain.clear();
    };
    for (size_t i = 0; i < line.size(); i++) {
        if (line[i] == '\\' && i + 1 < line.size() && (line[i + 1] == 'n' || line[i + 1] == 'p' || line[i + 1] == '\\')) {
            i++;
            if (line[i] == 'p') {
                flush();
                WriteTag(std::to_string(msg::TAG_GROUP_SYSTEM) + "." + std::to_string(msg::TAG_PAGE_BREAK), &text);
            } else {
                plain.push_back(line[i] == 'n' ? '\n' : '\\');
            }
            continue;
        }
        const size_t end = line[i] == '{' ? line.find('}', i) : std::string::npos;
        if (end != std::string::npos) {
            flush();
            if (WriteTag(line.substr(i + 1, end - i - 1), &text)) {
                i = end;
                continue;
            }
        }
        plain.push_back(line[i]);
    }
    flush();
    return text;
}

std::string Trim(const std::string& text) {
    const size_t begin = text.find_first_not_of(" \t");
    return begin == std::string::npos ? "" : text.substr(begin, text.find_last_not_of(" \t") - begin + 1);
}

int s_ReadCount = 0;

// What a question is answered with hangs on tags, and a line of a mod is often without them. A list of answers begins with the tag
// that says where the cursor starts and which answer B gives, and each of its lines is one answer; the question before it ends in a
// tag that keeps the window open for them; a text can also open its answers by itself. Without these there would be nothing to
// choose, or a script would read a choice that nobody made. The game's own files are read when a room needs them, so such lines
// wait here until the file with the game's text is there.
std::map<std::string, std::u16string> s_Unchecked;

/** What the mods' texts stand in place of, by their labels. */
struct Replaced {
    std::u16string text;    // the mod's
    std::u16string before;  // a feature's own; nothing of the kind for a text of the game
    bool hadText;
};
std::map<std::string, Replaced> s_Replaced;

void Replace(const std::string& label, const std::u16string& text) {
    const std::u16string* const before = features::FindText(label.c_str());
    const auto place = s_Replaced.emplace(label, Replaced{text, before != nullptr ? *before : u"", before != nullptr});
    place.first->second.text = text;
    features::SetText(label, text);
}

/** Takes the mods' texts back. One that somebody else has changed since is no longer theirs. */
void TakeBack() {
    for (const auto& [label, replaced] : s_Replaced) {
        const std::u16string* const now = features::FindText(label.c_str());
        if (now == nullptr || *now != replaced.text) {
            continue;
        }
        if (replaced.hadText) {
            features::SetText(label, replaced.before);
        } else {
            features::ClearText(label);
        }
    }
    s_Replaced.clear();
    s_Unchecked.clear();
}

/** What of a text its question and its answers need. */
struct Answers {
    std::u16string select;              // the tag that opens a selection, whole
    std::u16string cursor;              // the tag of a list of answers
    std::vector<std::u16string> stops;  // those that keep the window open for the script
    std::vector<std::u16string> lines;  // the text's, tags and all
};

Answers FindAnswers(const char16_t* text, size_t count) {
    Answers answers;
    answers.lines.emplace_back();
    for (size_t i = 0; i < count && text[i] != 0; i++) {
        size_t size = 1;
        if (text[i] == LMS_CHAR_TAG_END) {
            size = 3;
        } else if (text[i] == LMS_CHAR_TAG && i + 3 < count) {
            size = 4 + text[i + 3] / sizeof(char16_t);
        }
        const std::u16string part(text + i, std::min(size, count - i));
        if (text[i] == LMS_CHAR_TAG && part.size() == size && text[i + 1] == msg::TAG_GROUP_CONTROL) {
            switch (text[i + 2]) {
            case msg::TAG_SELECT: answers.select = answers.select.empty() ? part : answers.select; break;
            case msg::TAG_CHOICE_CURSOR: answers.cursor = answers.cursor.empty() ? part : answers.cursor; break;
            case msg::TAG_STOP: answers.stops.push_back(part); break;
            default: break;
            }
        }
        if (part == u"\n") {
            answers.lines.emplace_back();
        } else if (part != answers.cursor) {
            answers.lines.back() += part;
        }
        i += size - 1;
    }
    return answers;
}

/** The text of a mod with what the game's own is answered with and it lacks. */
std::u16string Complete(const std::u16string& text, const Answers& own) {
    const Answers mine = FindAnswers(text.data(), text.size());
    std::u16string all = text;
    if (!own.cursor.empty()) {
        all = mine.cursor.empty() ? own.cursor + all : all;
        for (size_t i = mine.lines.size(); i < own.lines.size(); i++) {
            all += u"\n" + own.lines[i];
        }
    }
    all += mine.select.empty() ? own.select : u"";
    for (size_t i = mine.stops.size(); i < own.stops.size(); i++) {
        all += own.stops[i];
    }
    return all;
}

/** The game's own text, whatever a mod says; null while no loaded file has it. */
const char16_t* FindGameText(const char* label, size_t* count) {
    for (const auto& entry : msg::g_Manager->m_Files) {
        const s32 index = entry.first->isFlag(fs::File::FLAG_READY) ? LMS_GetTextIndexByLabel(entry.first->m_Binary, label) : -1;
        if (index >= 0) {
            *count = LMS_GetTextSize(entry.first->m_Binary, index) / sizeof(char16_t);
            return static_cast<const char16_t*>(LMS_GetTextByLabel(entry.first->m_Binary, label));
        }
    }
    return nullptr;
}

/** Gives the lines of mods back what the game's text for the same label has to be answered with. */
void KeepChoices() {
    static std::vector<const void*> s_Seen;  // the files that were looked through
    std::vector<const void*> files;
    for (const auto& entry : msg::g_Manager->m_Files) {
        if (entry.first->isFlag(fs::File::FLAG_READY)) {
            files.push_back(entry.first->m_Binary);
        }
    }
    static int s_SeenCount = 0;
    if (files == s_Seen && s_SeenCount == s_ReadCount) {
        return;
    }
    s_Seen = files;
    s_SeenCount = s_ReadCount;
    for (auto it = s_Unchecked.begin(); it != s_Unchecked.end();) {
        size_t count = 0;
        const char16_t* own = FindGameText(it->first.c_str(), &count);
        if (own == nullptr) {
            ++it;
            continue;
        }
        if (const std::u16string text = Complete(it->second, FindAnswers(own, count)); text != it->second) {
            Replace(it->first, text);
            fprintf(stderr, "[mods] %s lacks what it is answered with: the game's stays\n", it->first.c_str());
        }
        it = s_Unchecked.erase(it);
    }
}

features::EachFrame s_KeepChoicesFrame([] {
    if (!s_Unchecked.empty() && msg::g_Manager != nullptr) {
        KeepChoices();
    }
});

/** A feature's labels begin with its folder's name in capitals. */
bool IsFeatureLabel(const std::string& label) {
    for (const features::Package& package : features::GetPackages()) {
        const std::string start = features::ToCapitals(package.id) + "_";
        if (label.compare(0, start.size(), start) == 0) {
            return true;
        }
    }
    return false;
}

}  // namespace

std::vector<stdfs::path> FindTextFiles(const Mod& mod, const std::string& language) {
    std::vector<stdfs::path> files;
    // "fr-CA" takes texts/*.txt, then texts/fr/*.txt, then texts/fr-CA/*.txt.
    for (const std::string& folder : {std::string(), language.substr(0, language.find('-')), language}) {
        std::vector<stdfs::path> found;
        std::error_code error;
        for (stdfs::directory_iterator it(mod.folder / "texts" / folder, error); !error && it != stdfs::directory_iterator(); it.increment(error)) {
            if (it->path().extension() == ".txt") {
                found.push_back(it->path());
            }
        }
        std::sort(found.begin(), found.end());
        files.insert(files.end(), found.begin(), found.end());
    }
    return files;
}

void ApplyTexts() {
    // At the start for the title screen, and once more in the game: the features' own texts, which a mod may translate
    // too, are read when the first file is loaded, just before this.
    static bool s_IsStarted = false, s_IsInGame = false;
    if (!s_IsStarted || (!s_IsInGame && shared::IsInGame())) {
        s_IsStarted = true;
        s_IsInGame = shared::IsInGame();
        ReadTextsAgain();
    }
}

/** Reads the texts of the mods for the language; `isMenu`: only those of the features. Returns their number. */
int ReadTexts(const std::string& language, bool isMenu) {
    int all = 0;
    // The lowest mod first: a later text takes the place of an earlier one.
    const std::vector<Mod>& mods = GetMods();
    for (auto mod = mods.rbegin(); mod != mods.rend(); ++mod) {
        if (!mod->isOn || !AreModsUsed()) {
            continue;
        }
        int count = 0;
        // (a translation has the folder of its own code, too, besides that of the language in whose place it is)
        std::vector<stdfs::path> files = FindTextFiles(*mod, language);
        if (!mod->translation.code.empty() && !isMenu) {
            for (const stdfs::path& file : FindTextFiles(*mod, mod->translation.code)) {
                if (std::find(files.begin(), files.end(), file) == files.end()) {
                    files.push_back(file);
                }
            }
        }
        for (const stdfs::path& file : files) {
            for (const std::string& line : ReadModFile(file)) {
                const size_t equals = line.find('=');
                std::string label = Trim(line.substr(0, equals));
                if (label == "pc_doopliss_name") {
                    label = "Keyboard_Answer_Rampell";  // what a pack of the GameCube version calls the answer to his riddle
                }
                if (equals == std::string::npos || label.empty()) {
                    fprintf(stderr, "[mods] %s: no \"LABEL = text\": %s\n", file.filename().u8string().c_str(), line.c_str());
                    continue;
                }
                if (isMenu && !IsFeatureLabel(label)) {
                    continue;
                }
                // Only the one space behind the '=' is not of the text: the game has texts that begin with some.
                const std::u16string text = MakeText(line.substr(equals + (line.compare(equals + 1, 1, " ") == 0 ? 2 : 1)));
                Replace(label, text);
                s_Unchecked.erase(label);
                if (!isMenu && !IsFeatureLabel(label)) {
                    s_Unchecked[label] = text;
                }
                count++;
            }
        }
        all += count;
        if (count > 0) {
            fprintf(stderr, "[mods] %s: %d texts for %s\n", mod->name.c_str(), count, language.c_str());
        }
    }
    return all;
}

int ReadTextsAgain() {
    s_ReadCount++;
    TakeBack();
    return ReadTexts(nn::settings::LanguageCode::Make(sys::g_Language).string, false);
}

void ReadMenuTexts(const std::string& language) { ReadTexts(language, true); }
int GetReadCount() { return s_ReadCount; }

std::string WriteText(const u16* text, size_t count) {
    std::string line;
    std::u16string letters;
    const auto flush = [&] {
        line += stdfs::path(letters).u8string();
        letters.clear();
    };
    for (size_t i = 0; i < count && text[i] != 0; i++) {
        const u16 c = text[i];
        const bool isEnd = c == LMS_CHAR_TAG_END;
        if ((c == LMS_CHAR_TAG && i + 3 < count) || (isEnd && i + 2 < count)) {
            flush();
            const size_t size = isEnd ? 0 : text[i + 3] / sizeof(u16);
            if (!isEnd && size == 0 && text[i + 1] == msg::TAG_GROUP_SYSTEM && text[i + 2] == msg::TAG_PAGE_BREAK) {
                line += "\\p";
            } else {
                line += (isEnd ? "{/" : "{") + std::to_string(text[i + 1]) + "." + std::to_string(text[i + 2]) + (size > 0 ? ":" : "");
                for (size_t part = 0; part < size && i + 4 + part < count; part++) {
                    char bytes[8];
                    snprintf(bytes, sizeof(bytes), "%02x%02x", text[i + 4 + part] & 0xff, text[i + 4 + part] >> 8);
                    line += bytes;
                }
                line += "}";
            }
            i += isEnd ? 2 : 3 + size;
        } else if (c == '\n') {
            letters += u"\\n";
        } else if (c == '\\') {
            letters += u"\\\\";
        } else if (c != '\r') {
            letters.push_back(static_cast<char16_t>(c));
        }
    }
    flush();
    return line;
}

}  // namespace mods
}  // namespace pce
