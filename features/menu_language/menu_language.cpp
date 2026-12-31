// The texts of this game's features in the language of Paper Cut's "Menu language" (port/tr.h). The framework reads them in
// English and then in the game's language; this is put over that, again each time they were read. The texts of a language
// are, one over the other:
//   Paper Cut's own translations         for a text that it has in the same English words
//   menu_language/languages/CODE.txt     of all features (tools/menu_languages.py)
//   FEATURE/texts/CODE.txt               of one feature
//   texts/CODE/*.txt of the mods         a translator's pack
#include <stdio.h>

#include <filesystem>
#include <string>
#include <vector>

#include "../framework/kit.h"
#include "../framework/package.h"
#include "../mods/mods.h"
#include "../shared/shared.h"
#include "our_words.h"
#include "port/tr.h"

namespace pce {
namespace menu_language {
namespace {

namespace stdfs = std::filesystem;

// A label that only en.txt gives this text: when it has it, the framework has read all texts anew.
const char MARK[] = "MENU_LANGUAGE_MARK";

/** The code of the language that Paper Cut's texts are in, by the numbers of portTrLanguage. */
std::string GetCode() {
    static const char* const CODES[] = {"en", "de", "fr", "es", "it", "ja", "pt", "ru", "pl", "nl", "zh-Hans", "ko", "zh-Hant"};
    const int language = portTrLanguage();
    return language >= 0 && language < static_cast<int>(sizeof(CODES) / sizeof(CODES[0])) ? CODES[language] : "en";
}

/**
 * Puts the texts of a file of features in the place of those there are. With `isEnglish`, those of en.txt are put into the
 * language by Paper Cut's own translations, which are known by the English text.
 */
int ReadFile(const stdfs::path& file, bool isEnglish = false) {
    int count = 0;
    for (const std::string& line : shared::ReadLines(file)) {
        const size_t equals = line.find('=');
        if (line.empty() || line[0] == '#' || equals == std::string::npos) {
            continue;
        }
        const std::string label = line.substr(0, line.find_last_not_of(" \t", equals - 1) + 1);
        const size_t start = line.find_first_not_of(" \t", equals + 1);
        // A label that isn't there belongs to a feature that isn't, either.
        if (start == std::string::npos || features::FindText(label.c_str()) == nullptr) {
            continue;
        }
        std::string text = line.substr(start);
        for (size_t at = 0; (at = text.find("\\n", at)) != std::string::npos; at++) {
            text.replace(at, 2, "\n");
        }
        const std::string translated = isEnglish ? Translate(text) : std::string();
        if (translated.empty()) {
            features::SetFileText(label, features::ToWide(text));
        } else {
            features::SetText(label, features::ToWide(translated));  // (Paper Cut's translations have the picked one's name already)
        }
        count++;
    }
    return count;
}

void Apply() {
    const std::string code = GetCode();
    int count = 0;
    // English under it: what the language has no text for isn't to stay in the game's.
    for (const features::Package& package : features::GetPackages()) {
        ReadFile(shared::GetFeatureFile(package.id + "/texts/en.txt"), code != "en");
    }
    // "zh-Hans" takes zh, then zh-Hans; "zh-Hant" the same way.
    std::vector<std::string> codes = {code.substr(0, code.find('-'))};
    if (code != codes[0]) {
        codes.push_back(code);
    }
    for (const std::string& part : codes) {
        count += ReadFile(shared::GetFeatureFile("menu_language/languages/" + part + ".txt"));
        for (const features::Package& package : features::GetPackages()) {
            if (part != "en") {
                count += ReadFile(shared::GetFeatureFile(package.id + "/texts/" + part + ".txt"));
            }
        }
    }
    if (mods::AreModsUsed()) {
        mods::ReadMenuTexts(code);
    }
    fprintf(stderr, "[menu language] %s: %d texts\n", code.c_str(), count);
}

features::EachFrame s_EachFrame([] {
    static int s_ReadCount = -1, s_Language = -1;
    const std::u16string* mark = features::FindText(MARK);
    if (mark == nullptr || (*mark == u"applied" && s_ReadCount == mods::GetReadCount() && s_Language == portTrLanguage())) {
        return;  // no texts yet, or nothing has changed
    }
    s_ReadCount = mods::GetReadCount();
    s_Language = portTrLanguage();
    Apply();
    features::SetText(MARK, u"applied");
});

}  // namespace
}  // namespace menu_language
}  // namespace pce
