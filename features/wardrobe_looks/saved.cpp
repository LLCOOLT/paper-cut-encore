// Whole looks that the player keeps, to wear again in one press: every colour of the Wardrobe, the costume, the
// skins, and whom the player plays as.
//
// They are in "wardrobe_looks.txt" in the save folder, so they belong to all files. A look is its name and the options that
// were not at their default:
//
//   look = NAME
//   skin.goombella = FOLDER
#include <stdlib.h>

#include <algorithm>
#include <cerrno>
#include <climits>
#include <functional>
#include <map>
#include <string>
#include <vector>

#include "../shared/desktop.h"
#include "framework/kit.h"
#include "framework/package.h"
#include "framework/settings.h"
#include "msg/manager.h"
#include "nn/swkbd/swkbd_Api.h"
#include "nn/util/util_CharacterEncoding.h"
#include "wardrobe/picker.h"
#include "wardrobe/skins.h"

using namespace pce::features;

namespace {

const char FILE_NAME[] = "wardrobe_looks.txt";
const char CODE_PREFIX[] = "PCELOOK1:";
const size_t LOOKS_MAX = 8;
const int NAME_LENGTH = 20;
const std::string SKIN = "skin.";

struct Look {
    std::string name;
    std::map<std::string, int> values;
    std::map<std::string, std::string> skins;  // their folders, by character
};

std::string ToNarrow(const std::u16string& text) {
    std::string narrow(text.size() * 3 + 1, '\0');
    nn::util::ConvertStringUtf16NativeToUtf8(&narrow[0], static_cast<int>(narrow.size()), msg::AsU16(text.c_str()));
    return narrow.c_str();
}

/** The options that belong to a look, with their defaults. */
std::map<std::string, int> GetOptions() {
    std::map<std::string, int> options;
    for (const Package& package : GetPackages()) {
        if (package.id.rfind("wardrobe", 0) != 0 && package.id != "play_as") {
            continue;
        }
        for (const Option& option : package.options) {
            // Of the options of playing as somebody else, only who it is. A message is no part of a look.
            if (option.kind != Option::KIND_BUTTON && (package.id != "play_as" || option.key == "play_as.who")) {
                options[option.key] = option.standard;
            }
        }
    }
    return options;
}

void OpenMessage(const char* label) {
    Page page;
    page.text = [label] { return GetText(label); };
    page.rows = [] { return std::vector<Page::Row>(); };
    OpenPage(page);
}

std::string SanitizeLookName(const std::string& raw) {
    std::string noDelim;
    for (const char c : raw) {
        if (c != ';' && c != '=') {
            noDelim += c;
        }
    }
    const std::string name = pce::wardrobe::ToName(noDelim);
    const size_t start = name.find_first_not_of(' ');
    if (start == std::string::npos) {
        return std::string();
    }
    const size_t end = name.find_last_not_of(' ');
    return name.substr(start, end - start + 1);
}

bool IsSafeSkinPart(const std::string& text) {
    if (text.empty() || text == "." || text.find('/') != std::string::npos || text.find('\\') != std::string::npos ||
        text.find("..") != std::string::npos) {
        return false;
    }
    for (const char c : text) {
        const unsigned char byte = static_cast<unsigned char>(c);
        if (byte < 0x20 || byte == 0x7f) {
            return false;
        }
    }
    return true;
}

bool ParseInt(const std::string& text, int* out) {
    if (text.empty() || !(text[0] == '-' || (text[0] >= '0' && text[0] <= '9'))) {
        return false;
    }
    char* end = nullptr;
    errno = 0;
    const long parsed = strtol(text.c_str(), &end, 10);
    if (errno != 0 || end == text.c_str() || *end != '\0' || parsed < INT_MIN || parsed > INT_MAX) {
        return false;
    }
    *out = static_cast<int>(parsed);
    return true;
}

std::string EncodeLook(const Look& look) {
    std::string code = CODE_PREFIX + SanitizeLookName(look.name);
    for (const auto& value : look.values) {
        code += ";" + value.first + "=" + std::to_string(value.second);
    }
    for (const auto& skin : look.skins) {
        code += ";" + SKIN + skin.first + "=" + skin.second;
    }
    return code;
}

bool DecodeLook(std::string text, Look* out) {
    const size_t first = text.find_first_not_of(" \t\r\n");
    if (first == std::string::npos) {
        return false;
    }
    const size_t last = text.find_last_not_of(" \t\r\n");
    text = text.substr(first, last - first + 1);
    const size_t prefixLen = sizeof(CODE_PREFIX) - 1;
    if (text.compare(0, prefixLen, CODE_PREFIX) != 0) {
        return false;
    }
    text.erase(0, prefixLen);
    if (text.empty()) {
        return false;
    }
    std::vector<std::string> parts;
    for (size_t start = 0; start <= text.size();) {
        const size_t end = std::min(text.find(';', start), text.size());
        parts.push_back(text.substr(start, end - start));
        start = end + 1;
    }
    if (parts[0].find('=') != std::string::npos) {
        return false;
    }
    Look look;
    look.name = SanitizeLookName(parts[0]);
    if (look.name.empty()) {
        look.name = "Look";
    }
    const std::map<std::string, int> options = GetOptions();
    for (size_t i = 1; i < parts.size(); i++) {
        const std::string& part = parts[i];
        if (part.empty()) {
            continue;
        }
        const size_t equals = part.find('=');
        if (equals == std::string::npos) {
            return false;
        }
        const std::string key = part.substr(0, equals), value = part.substr(equals + 1);
        if (key.compare(0, SKIN.size(), SKIN) == 0) {
            const std::string chr = key.substr(SKIN.size());
            if (!IsSafeSkinPart(chr) || !IsSafeSkinPart(value)) {
                return false;
            }
            look.skins[chr] = value;
        } else if (options.count(key) != 0) {
            int parsed = 0;
            if (!ParseInt(value, &parsed)) {
                return false;
            }
            look.values[key] = parsed;
        }
    }
    *out = look;
    return true;
}

std::string MakeUniqueName(const std::vector<Look>& looks, const std::string& base) {
    const auto exists = [&looks](const std::string& candidate) {
        return std::any_of(looks.begin(), looks.end(), [&candidate](const Look& look) { return look.name == candidate; });
    };
    if (!exists(base)) {
        return base;
    }
    for (int i = 2;; i++) {
        const std::string suffix = " " + std::to_string(i);
        std::string stem = base;
        if (stem.size() + suffix.size() > 32) {
            size_t cut = 32 - suffix.size();
            while (cut > 0 && (static_cast<unsigned char>(stem[cut]) & 0xc0) == 0x80) {
                cut--;
            }
            stem.erase(cut);
        }
        const std::string candidate = stem + suffix;
        if (!exists(candidate)) {
            return candidate;
        }
    }
}

std::vector<Look> ReadLooks() {
    std::vector<Look> looks;
    for (const std::string& line : ReadLines(FILE_NAME)) {
        const size_t equals = line.find(" = ");
        if (equals == std::string::npos) {
            continue;
        }
        const std::string key = line.substr(0, equals), value = line.substr(equals + 3);
        if (key == "look") {
            looks.push_back({pce::wardrobe::ToName(value), {}, {}});
        } else if (!looks.empty() && key.compare(0, SKIN.size(), SKIN) == 0) {
            looks.back().skins[key.substr(SKIN.size())] = value;
        } else if (!looks.empty()) {
            looks.back().values[key] = atoi(value.c_str());
        }
    }
    return looks;
}

/** Tells the player if the file can't be written. */
void WriteLooks(const std::vector<Look>& looks) {
    std::vector<std::string> lines;
    for (const Look& look : looks) {
        lines.push_back("look = " + look.name);
        for (const auto& value : look.values) {
            lines.push_back(value.first + " = " + std::to_string(value.second));
        }
        for (const auto& skin : look.skins) {
            lines.push_back(SKIN + skin.first + " = " + skin.second);
        }
    }
    if (!WriteLines(FILE_NAME, lines)) {
        Page page;
        page.text = [] { return GetText("WARDROBE_LOOKS_NOT_WRITTEN"); };
        page.rows = [] { return std::vector<Page::Row>(); };
        OpenPage(page);
    }
}

/** What the player wears now, as a look of that name. */
Look GetWorn(const std::string& name) {
    Look look = {name, {}, pce::wardrobe::GetSkinChoices()};
    for (const auto& option : GetOptions()) {
        const int value = GetSetting(option.first.c_str());
        if (value != option.second) {
            look.values[option.first] = value;
        }
    }
    return look;
}

/** Options that a look doesn't name get their default. One that this version hasn't got is left out. */
void Wear(const Look& look) {
    for (const auto& option : GetOptions()) {
        const auto value = look.values.find(option.first);
        const int wanted = value != look.values.end() ? value->second : option.second;
        if (GetSetting(option.first.c_str()) != wanted) {
            SetSetting(option.first, wanted);
        }
    }
    pce::wardrobe::SetSkinChoices(look.skins);
}

/** The console's keyboard. False when the player leaves it without a text. */
bool Type(const std::u16string& title, std::string* typedText) {
    nn::swkbd::ShowKeyboardArg arg;
    nn::swkbd::InitializeKeyboardConfig(&arg.keyboardConfig);
    nn::swkbd::MakePreset(&arg.keyboardConfig, nn::swkbd::Preset_Default);
    arg.keyboardConfig.textMinLength = 1;
    arg.keyboardConfig.textMaxLength = NAME_LENGTH;
    arg.keyboardConfig.isUseUtf8 = true;
    nn::swkbd::SetHeaderText(&arg.keyboardConfig, title.c_str());
    std::vector<char> work(nn::swkbd::GetRequiredWorkBufferSize(false));
    arg.workBuf = work.data();
    arg.workBufSize = work.size();
    std::vector<char> typed(nn::swkbd::GetRequiredStringBufferSize());
    nn::swkbd::String text = {typed.data(), typed.size()};
    if (!nn::swkbd::ShowKeyboard(&text, arg).IsSuccess() || typed[0] == '\0') {
        return false;
    }
    const std::string name = pce::wardrobe::ToName(typed.data());
    if (name.empty()) {
        return false;
    }
    *typedText = name;
    return true;
}

/** Asks before something is lost. */
void Ask(const char* question, const std::string& name, const std::function<void()>& run) {
    Page page;
    page.text = [question, name] { return GetText(question, {ToWide(name)}); };
    page.rows = [run] {
        return std::vector<Page::Row>{{GetText("WARDROBE_LOOKS_YES"), [run] {
                                           ClosePage();
                                           run();
                                       }}};
    };
    OpenPage(page);
}

/** Changes the look `number` and writes the list. Nothing, if the file has been changed by hand and hasn't got it any more. */
void ChangeLooks(size_t number, const std::function<bool(std::vector<Look>* looks)>& change) {
    std::vector<Look> looks = ReadLooks();
    if (number < looks.size() && change(&looks)) {
        WriteLooks(looks);
    }
}

/** The page of one look. Nothing in the game changes the list while it is open, so its number stays right. */
void OpenLook(size_t number) {
    Page page;
    page.text = [number] {
        const std::vector<Look> looks = ReadLooks();
        return number < looks.size() ? ToWide(looks[number].name) : std::u16string();
    };
    page.rows = [number] {
        const std::vector<Look> looks = ReadLooks();
        if (number >= looks.size()) {
            return std::vector<Page::Row>();
        }
        const std::string name = looks[number].name;
        return std::vector<Page::Row>{
            {GetText("WARDROBE_LOOKS_WEAR"), [number] {
                 const std::vector<Look> now = ReadLooks();
                 if (number < now.size()) {
                     Wear(now[number]);
                 }
             }},
            {GetText("WARDROBE_LOOKS_SAVE_OVER"),
             [number, name] {
                 Ask("WARDROBE_LOOKS_ASK_SAVE_OVER", name, [number] {
                     ChangeLooks(number, [number](std::vector<Look>* changed) {
                         (*changed)[number] = GetWorn((*changed)[number].name);
                         return true;
                     });
                 });
             }},
            {GetText("WARDROBE_LOOKS_RENAME"),
             [number] {
                 ChangeLooks(number, [number](std::vector<Look>* changed) {
                     return Type(GetText("WARDROBE_LOOKS_RENAME"), &(*changed)[number].name);
                 });
             }},
            {GetText("WARDROBE_LOOKS_COPY"),
             [number] {
                 const std::vector<Look> now = ReadLooks();
                 if (number < now.size()) {
                     const bool ok = pce::shared::SetClipboard(EncodeLook(now[number]));
                     OpenMessage(ok ? "WARDROBE_LOOKS_COPIED" : "WARDROBE_LOOKS_COPY_FAILED");
                 }
             }},
            {GetText("WARDROBE_LOOKS_DELETE"),
             [number, name] {
                 Ask("WARDROBE_LOOKS_ASK_DELETE", name, [number] {
                     ClosePage();
                     ChangeLooks(number, [number](std::vector<Look>* changed) {
                         changed->erase(changed->begin() + static_cast<ptrdiff_t>(number));
                         return true;
                     });
                 });
             }},
        };
    };
    OpenPage(page);
}

/** Keeps what is worn as a new look, under the first name "Look 1", "Look 2" and so on that is free. */
void SaveNew() {
    std::vector<Look> looks = ReadLooks();
    std::string name;
    for (int i = 1; name.empty(); i++) {
        name = ToNarrow(GetText("WARDROBE_LOOKS_NAME", {ToWide(std::to_string(i))}));
        if (std::any_of(looks.begin(), looks.end(), [&name](const Look& look) { return look.name == name; })) {
            name.clear();
        }
    }
    looks.push_back(GetWorn(name));
    WriteLooks(looks);
}

OnButton s_Saved("wardrobe_looks.saved", [] {
    Page page;
    page.text = [] { return GetText(ReadLooks().empty() ? "WARDROBE_LOOKS_NONE" : "WARDROBE_LOOKS_LIST"); };
    page.rows = [] {
        std::vector<Page::Row> rows;
        const std::vector<Look> looks = ReadLooks();
        for (size_t i = 0; i < looks.size(); i++) {
            rows.push_back({ToWide(looks[i].name), [i] { OpenLook(i); }});
        }
        rows.push_back({GetText("WARDROBE_LOOKS_PICKER"), [] { pce::wardrobe::OpenColourPicker(); }});
        if (looks.size() < LOOKS_MAX) {
            rows.push_back({GetText("WARDROBE_LOOKS_SAVE"), SaveNew});
            rows.push_back({GetText("WARDROBE_LOOKS_PASTE"), [] {
                                std::vector<Look> now = ReadLooks();
                                if (now.size() >= LOOKS_MAX) {
                                    return;
                                }
                                Look pasted;
                                if (!DecodeLook(pce::shared::GetClipboard(), &pasted)) {
                                    OpenMessage("WARDROBE_LOOKS_PASTED_BAD");
                                    return;
                                }
                                pasted.name = MakeUniqueName(now, pasted.name);
                                now.push_back(pasted);
                                WriteLooks(now);
                            }});
        }
        return rows;
    };
    OpenPage(page);
});

}  // namespace
