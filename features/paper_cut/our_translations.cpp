// The pages of this game's own features in the player's language where Paper Cut has the same words already: a text that has
// no translation in its feature's texts/ folder takes the one of Paper Cut's tables (port/tr.h) for its English line.
#include <stdio.h>
#include <stdlib.h>

#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

#include "framework/kit.h"
#include "framework/package.h"
#include "menu_language/our_words.h"
#include "port/tr.h"

namespace {

namespace stdfs = std::filesystem;
using namespace pce;

struct Line {
    std::string label, english;
};

/** The English lines of all features, as features/framework/package.cpp reads them. Those of the game's own windows are left out. */
std::vector<Line> ReadLines() {
    std::vector<Line> lines;
    const char* const folder = getenv("PCE_FEATURES");
    for (const features::Package& package : features::GetAllPackages()) {
        std::ifstream file(stdfs::u8path(folder != nullptr ? folder : "features") / stdfs::u8path(package.id) / "texts" / "en.txt");
        for (std::string text; std::getline(file, text);) {
            const size_t equals = text.find(" = ");
            if (text.empty() || text[0] == '#' || equals == std::string::npos) {
                continue;
            }
            std::string english = text.substr(equals + 3);
            english.erase(english.find_last_not_of(" \t\r") + 1);
            for (size_t at = 0; (at = english.find("\\n", at)) != std::string::npos; at++) {
                english.replace(at, 2, "\n");
            }
            if (!english.empty() && english[0] != '<') {
                lines.push_back({text.substr(0, equals), english});
            }
        }
    }
    return lines;
}

/** Whatever reads the texts again puts the English ones back: the first one that was translated tells. */
const std::u16string* s_First = nullptr;
std::string s_FirstLabel;
int s_Language = 0;

void Translate() {
    static const std::vector<Line> s_Lines = ReadLines();
    s_First = nullptr;
    s_FirstLabel.clear();
    int count = 0;
    for (const Line& line : s_Lines) {
        const std::u16string* const now = features::FindText(line.label.c_str());
        if (now == nullptr || *now != features::ToWide(line.english)) {
            continue;  // (translated by the feature itself, or changed since)
        }
        const std::string text = menu_language::Translate(line.english);
        if (text.empty()) {
            continue;
        }
        features::SetText(line.label, features::ToWide(text));
        count++;
        if (s_First == nullptr) {
            s_FirstLabel = line.label;
            s_First = features::FindText(line.label.c_str());
        }
    }
    fprintf(stderr, "[language] %d of the features' %d texts from Paper Cut's tables\n", count, static_cast<int>(s_Lines.size()));
}

features::EachFrame s_Frame([] {
    const int language = portTrLanguage();
    const bool isAgain = s_First != nullptr && features::FindText(s_FirstLabel.c_str()) != s_First;
    if (language == s_Language && !isAgain) {
        return;
    }
    // (the texts are there from the title on; until then there is nothing to translate)
    if (features::FindText("TITLE_MENU_PLAY") == nullptr) {
        return;
    }
    s_Language = language;
    if (language != 0) {
        Translate();
    }
});

}  // namespace
