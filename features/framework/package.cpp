#include "../play_as/own_texts.h"
#include "package.h"
#include "ready.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <list>
#include <map>
#include <mutex>
#include <set>
#include <sstream>

#include "encore/texts.h"
#include "msg/text_writer.h"
#include "nn/settings/settings_Language.h"
#include "nn/util/util_CharacterEncoding.h"
#include "paper_cut/text_tags.h"
#include "pce/files.h"
#include "script/game.h"

namespace pce {
namespace features {
namespace {

namespace stdfs = std::filesystem;
typedef std::vector<std::pair<std::string, std::string>> Values;

/** PCE_FEATURES, or the folder "features" where the program was started. */
stdfs::path GetFolder() {
    const char* folder = getenv("PCE_FEATURES");
    return stdfs::u8path(folder != nullptr ? folder : "features");
}

std::string Trim(const std::string& text) {
    const size_t begin = text.find_first_not_of(" \t\r");
    return begin == std::string::npos ? "" : text.substr(begin, text.find_last_not_of(" \t\r") - begin + 1);
}

std::vector<std::string> Split(const std::string& text, char separator) {
    std::vector<std::string> parts;
    std::stringstream stream(text);
    for (std::string part; std::getline(stream, part, separator);) {
        if (!(part = Trim(part)).empty()) {
            parts.push_back(part);
        }
    }
    return parts;
}

/** The lines "NAME = VALUE" of a file; lines that begin with '#' are comments. "\n" in a value is a new line. */
Values ReadValues(const stdfs::path& path) {
    Values values;
    std::ifstream file(path);
    for (std::string line; std::getline(file, line);) {
        const size_t equals = line.find('=');
        if (line.empty() || line[0] == '#' || equals == std::string::npos) {
            continue;
        }
        std::string value = Trim(line.substr(equals + 1));
        for (size_t at = 0; (at = value.find("\\n", at)) != std::string::npos; at++) {
            value.replace(at, 2, "\n");
        }
        values.emplace_back(Trim(line.substr(0, equals)), value);
    }
    return values;
}

/** Reads "KIND, DEFAULT, LABEL" with KIND "switch", "choice NAME NAME.." or "number MINIMUM MAXIMUM STEP"; or "button, LABEL". */
bool ReadOption(const std::string& text, Option* option) {
    const std::vector<std::string> parts = Split(text, ',');
    if (parts.size() == 2 && parts[0] == "button") {
        option->label = parts[1];
        option->kind = Option::KIND_BUTTON;
        option->minimum = option->maximum = option->standard = 0;
        option->step = 1;
        return true;
    }
    if (parts.size() != 3) {
        return false;
    }
    const std::vector<std::string> words = Split(parts[0], ' ');
    option->label = parts[2];
    option->minimum = 0;
    option->step = 1;
    if (words[0] == "switch" && words.size() == 1) {
        option->kind = Option::KIND_SWITCH;
        option->choices = {"off", "on"};
    } else if (words[0] == "choice" && words.size() > 2) {
        option->kind = Option::KIND_CHOICE;
        option->choices.assign(words.begin() + 1, words.end());
    } else if (words[0] == "number" && words.size() == 4) {
        option->kind = Option::KIND_NUMBER;
        option->minimum = atoi(words[1].c_str());
        option->maximum = atoi(words[2].c_str());
        option->step = atoi(words[3].c_str());
        option->standard = atoi(parts[1].c_str());
        return option->step > 0 && option->minimum <= option->standard && option->standard <= option->maximum;
    } else {
        return false;
    }
    option->maximum = static_cast<int>(option->choices.size()) - 1;
    option->standard = static_cast<int>(std::find(option->choices.begin(), option->choices.end(), parts[1]) - option->choices.begin());
    return option->standard <= option->maximum;
}

void Complain(const Package& package, const char* file, const std::string& what) {
    fprintf(stderr, "[feature] %s/%s: %s\n", package.id.c_str(), file, what.c_str());
}

Package ReadPackage(const stdfs::path& folder) {
    Package package;
    package.id = folder.filename().u8string();
    for (const auto& value : ReadValues(folder / "mode.txt")) {
        if (value.first == "listed") {
            package.isListed = value.second != "no";
            continue;
        }
        (value.first == "title" ? package.modeTitle : value.first == "about" ? package.modeAbout : package.modeScript) = value.second;
    }
    std::error_code error;
    if (stdfs::exists(folder / "mode.txt", error) && (package.modeTitle.empty() || package.modeAbout.empty() || package.modeScript.empty())) {
        Complain(package, "mode.txt", "needs the lines title, about and script");
        package.modeScript.clear();
    }
    for (const auto& value : ReadValues(folder / "options.txt")) {
        if (value.first == "title") {
            package.optionsTitle = value.second;
        } else if (value.first == "script") {
            package.optionsScript = value.second;
        } else if (value.first == "group") {
            package.group = value.second;
        } else {
            Option option;
            option.key = package.id + "." + value.first;
            if (ReadOption(value.second, &option)) {
                package.options.push_back(option);
            } else {
                Complain(package, "options.txt", "can't read the option " + value.first);
            }
        }
    }
    if (!package.options.empty() && (package.optionsTitle.empty() || std::find(std::begin(GROUPS), std::end(GROUPS), package.group) == std::end(GROUPS))) {
        Complain(package, "options.txt", "needs a title and one of the menu's groups");
        package.options.clear();
    }
    return package;
}

/** Says which texts are missing. */
void CheckTexts(const Package& package) {
    std::vector<std::string> labels = {package.modeTitle, package.modeAbout, package.optionsTitle};
    for (const Option& option : package.options) {
        labels.push_back(option.label);
        labels.push_back(option.label + "_ABOUT");
        for (size_t i = 0; option.kind == Option::KIND_CHOICE && i < option.choices.size(); i++) {
            labels.push_back(option.label + "_" + ToCapitals(option.choices[i]));
        }
    }
    // (the key pages get the names of thousands of choices later, from the program: one line for all of them)
    size_t missing = 0;
    std::string first;
    for (const std::string& label : labels) {
        if (!label.empty() && FindText(label.c_str()) == nullptr && missing++ == 0) {
            first = label;
        }
    }
    if (missing > 0) {
        Complain(package, "texts/en.txt", "there is no text " + first + (missing > 1 ? ", nor " + std::to_string(missing - 1) + " more" : ""));
    }
}

std::vector<Package> FindPackages() {
    std::vector<Package> packages;
    const stdfs::path folder = GetFolder();
    std::error_code error;
    if (!files::MountFolder("features", folder.u8string())) {
        return packages;
    }
    for (const stdfs::directory_entry& entry : stdfs::directory_iterator(folder, error)) {
        if (stdfs::is_directory(entry.path(), error)) {
            packages.push_back(ReadPackage(entry.path()));
        }
    }
    std::sort(packages.begin(), packages.end(), [](const Package& a, const Package& b) { return a.id < b.id; });
    return packages;
}

std::mutex s_TextMutex;
std::map<std::string, const std::u16string*, std::less<>> s_Texts;
// Every text given out: a window may still show the old text of a label that got a new one.
std::list<std::u16string> s_Strings;
std::set<std::string, std::less<>> s_FromFiles;  // the labels whose text is the one of a text file

}  // namespace

const std::vector<Package>& GetPackages() {
    static const std::vector<Package> s_Packages = [] {
        std::vector<Package> packages;
        for (const Package& package : GetAllPackages()) {
            if (IsReady(package.id)) {
                packages.push_back(package);
            }
        }
        return packages;
    }();
    return s_Packages;
}

const std::vector<Package>& GetAllPackages() {
    static const std::vector<Package> s_Packages = FindPackages();
    return s_Packages;
}

const Package* FindPackage(const std::string& id) {
    for (const Package& package : GetPackages()) {
        if (package.id == id) {
            return &package;
        }
    }
    return nullptr;
}

/** Begins a text that is shown in one of the game's own windows. */
const char WINDOW_MARK[] = "<window>";

std::u16string ToWindowText(std::string text) {
    const std::string button = "{A}", red = "<col d33431ff>{A}</col>";  // as in the game's own help lines
    for (size_t at = 0; (at = text.find(button, at)) != std::string::npos; at += red.size()) {
        text.replace(at, button.size(), red);
    }
    return paper_cut::ToGameText(text.c_str());
}

void LoadTexts() {
    // "en-US" takes en.txt, then en-US.txt.
    const std::string tag = nn::settings::LanguageCode::Make(sys::g_Language).string;
    for (const Package& package : GetAllPackages()) {
        // A label has to begin with the folder's name, so that no feature hides a text of the game or of another.
        const std::string start = ToCapitals(package.id) + "_";
        for (const std::string& language : {std::string("en"), tag.substr(0, tag.find('-')), tag}) {
            for (const auto& text : ReadValues(GetFolder() / stdfs::u8path(package.id) / "texts" / (language + ".txt"))) {
                if (text.first.compare(0, start.size(), start) == 0) {
                    // (a help line of the battle, say: its {A} is the game's own picture there)
                    const bool isGameWindow = text.second.compare(0, strlen(WINDOW_MARK), WINDOW_MARK) == 0;
                    SetFileText(text.first, isGameWindow ? ToWindowText(text.second.substr(strlen(WINDOW_MARK))) : ToWide(text.second));
                } else {
                    Complain(package, "texts", text.first + " has to begin with " + start);
                }
            }
        }
        CheckTexts(package);
    }
}

std::string ToCapitals(std::string text) {
    std::transform(text.begin(), text.end(), text.begin(), [](unsigned char c) { return static_cast<char>(toupper(c)); });
    return text;
}

std::u16string ToWide(const std::string& text) {
    std::u16string wide(text.size() + 1, u'\0');
    nn::util::ConvertStringUtf8ToUtf16Native(msg::AsU16(&wide[0]), static_cast<int>(wide.size()), text.c_str());
    return wide.c_str();
}

void SetText(const std::string& label, const std::u16string& text) {
    std::lock_guard<std::mutex> lock(s_TextMutex);
    s_FromFiles.erase(label);
    const std::u16string*& current = s_Texts[label];
    if (current == nullptr || *current != text) {
        s_Strings.push_back(text);
        current = &s_Strings.back();
    }
}

void SetFileText(const std::string& label, const std::u16string& text) {
    SetText(label, text);
    std::lock_guard<std::mutex> lock(s_TextMutex);
    s_FromFiles.insert(label);
}

void ClearText(const std::string& label) {
    std::lock_guard<std::mutex> lock(s_TextMutex);
    s_Texts.erase(label);
}

const std::u16string* FindText(const char* label) {
    const std::u16string* text = nullptr;
    {
        std::lock_guard<std::mutex> lock(s_TextMutex);
        const auto found = label != nullptr ? s_Texts.find(label) : s_Texts.end();
        if (found == s_Texts.end()) {
            return nullptr;
        }
        text = found->second;
        if (s_FromFiles.count(label) == 0) {
            return text;  // (what is made as it is needed has the right names already)
        }
    }
    return play_as::SwapOwnText(label, text);
}

}  // namespace features
}  // namespace pce

const u16* pce_GetDiscText(const char* label, s32* size);  // features/paper_cut/disc_text.cpp

const u16* pce_GetFeatureText(const char* label, s32* size) {
    const std::u16string* text = pce::features::FindText(label);
    if (text == nullptr) {
        return pce_GetDiscText(label, size);
    }
    if (size != nullptr) {
        *size = static_cast<s32>((text->size() + 1) * sizeof(char16_t));
    }
    return msg::AsU16(text->c_str());
}
