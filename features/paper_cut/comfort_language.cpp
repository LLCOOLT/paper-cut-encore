// The language of the game's own text: Paper Cut's row "Text language" (port/settings/features/text_language.cpp is the one of
// the GameCube game, which takes the text from a European disc). A Switch gives a game the language of its owner; here it is
// the computer's, or the one that is chosen on the page or in the launcher. The game asks for it once, when it starts; a choice
// made while it runs is taken up as soon as no message is open: the message files, the letters and the features' texts are those
// of the other language from then on. Pictures with words in them follow when their room or page is loaded the next time.
#include <SDL3/SDL_locale.h>
#include <stdio.h>
#include <string.h>

#include <filesystem>
#include <string>
#include <utility>
#include <vector>

#include "font/font_file.h"
#include "font/manager.h"
#include "framework/kit.h"
#include "framework/package.h"
#include "fs/manager.h"
#include "fs/memory.h"
#include "mods/mods.h"
#include "msg/manager.h"
#include "msg/message_file.h"
#include "pce/system.h"
#include "port/settings.h"
#include "script/game.h"

using nn::settings::Language;

namespace {

/**
 * The languages that the game has texts in, each in its own words, and the folder of the texts (msg/message_file.cpp).
 * ToGameText (text_tags.cpp) has English names for those that the game's letters can't write.
 */
const struct {
    const char* name;
    const char* locale;  // the language, and the countries' that differ; the first that fits counts
    Language language;
    const char* folder;
} LANGUAGES[] = {
    {"English (US)", "en-US", nn::settings::Language_AmericanEnglish, "US_English_Final"},
    {"English (UK)", "en-GB", nn::settings::Language_BritishEnglish, "EU_English"},
    {"Deutsch", "de", nn::settings::Language_German, "EU_German"},
    {"Français", "fr", nn::settings::Language_French, "EU_French"},
    {"Français (Canada)", "fr-CA", nn::settings::Language_CanadianFrench, "US_French"},
    {"Español", "es-ES", nn::settings::Language_Spanish, "EU_Spanish"},
    {"Español (Latinoamérica)", "es", nn::settings::Language_LatinAmericanSpanish, "US_Spanish"},
    {"Italiano", "it", nn::settings::Language_Italian, "EU_Italian"},
    {"Nederlands", "nl", nn::settings::Language_Dutch, "EU_Dutch"},
    {"日本語", "ja", nn::settings::Language_Japanese, "JPja"},
    {"한국어", "ko", nn::settings::Language_Korean, "KRko"},
    {"简体中文", "zh", nn::settings::Language_Chinese, "CNzh"},
    {"中文 (TW)", "zh-TW", nn::settings::Language_Taiwanese, "TWzh"},
};
const int LANGUAGE_COUNT = static_cast<int>(sizeof(LANGUAGES) / sizeof(LANGUAGES[0]));

const char* const* GetChoices() {
    static const char* s_Choices[LANGUAGE_COUNT + 1] = {"Auto"};
    for (int i = 0; i < LANGUAGE_COUNT; i++) {
        s_Choices[i + 1] = LANGUAGES[i].name;
    }
    return s_Choices;
}

const int* const s_Choice = [] {
    const int* const choice = portSettingsDeclare("text_language", 0, 0, LANGUAGE_COUNT);
    portSettingsAddChoice("Language", "Text language", "The language of the game's own text.", 0,
                          "text_language", GetChoices(), LANGUAGE_COUNT + 1,
                          "language english german deutsch french francais spanish espanol italian italiano dutch japanese korean "
                          "chinese text");
    return choice;
}();

int Find(const std::string& locale) {
    for (int i = 0; i < LANGUAGE_COUNT; i++) {
        if (locale == LANGUAGES[i].locale) {
            return i;
        }
    }
    return -1;
}

/** The first of the computer's languages that the game has; American English when it has none of them. */
int GetOfComputer() {
    int found = -1, count = 0;
    if (SDL_Locale** const locales = SDL_GetPreferredLocales(&count)) {
        for (int i = 0; i < count && locales[i] != nullptr && found < 0; i++) {
            const std::string language = locales[i]->language != nullptr ? locales[i]->language : "";
            std::string country = locales[i]->country != nullptr ? locales[i]->country : "";
            if (language == "zh" && (country == "HK" || country == "MO")) {
                country = "TW";  // the other places that write the traditional letters
            } else if (language == "en" && country != "US" && country != "CA" && !country.empty()) {
                country = "GB";
            } else if (language == "es" && country.empty()) {
                country = "ES";
            }
            found = Find(language + "-" + country);
            found = found >= 0 ? found : Find(language);
            found = found < 0 && language == "en" ? 0 : found;
        }
        SDL_free(locales);
    }
    return found >= 0 ? found : 0;
}

std::filesystem::path& s_Texts = *new std::filesystem::path;  // the folder "msg" of the game's files

/** The chosen language, or the first that this copy has texts in. */
int Choose() {
    const int choice = s_Choice != nullptr ? *s_Choice : 0;
    const int index = choice > 0 && choice <= LANGUAGE_COUNT ? choice - 1 : GetOfComputer();
    std::error_code error;
    if (!std::filesystem::exists(s_Texts / LANGUAGES[index].folder, error)) {
        fprintf(stderr, "[language] this copy has no %s: English\n", LANGUAGES[index].folder);
        return 0;
    }
    return index;
}

/** The files that the game had, kept for a while: a page that is open may still show one of their texts. */
struct Old {
    std::vector<fs::File*> files;
    int framesLeft = 0;
};
std::vector<Old>& s_Old = *new std::vector<Old>;

/** The letters of another language's writing; those of the languages of Europe and America are the same. */
void ChangeLetters(nn::settings::Language before) {
    const font::LanguageFonts &fonts = font::GetLanguageFonts(sys::g_Language), &old = font::GetLanguageFonts(before);
    if (fonts.files == old.files) {
        return;
    }
    for (int i = 0; i < font::FONT_FILE_COUNT; i++) {
        const char* const name = fonts.files[i].name;
        if (name == nullptr) {
            continue;
        }
        // Read at once, so that the game finds them ready when it opens them itself.
        const std::string path = std::string("contents:/font/") + name;
        if (path.size() > 6 && path.compare(path.size() - 6, 6, ".bffnt") == 0) {
            fs::g_Manager->openNow<font::BitmapFontFile>(path.c_str(), &fs::g_Memory);
        } else {
            fs::g_Manager->openNow<font::ScalableFontFile>(path.c_str(), &fs::g_Memory);
        }
    }
    font::g_Manager->load();
    font::g_Manager->main();
}

void Change(const int index) {
    const nn::settings::Language before = sys::g_Language;
    msg::Manager& manager = *msg::g_Manager;
    sys::g_Language = LANGUAGES[index].language;
    sys::g_LanguageCode = nn::settings::LanguageCode::Make(sys::g_Language);
    ChangeLetters(before);

    const std::string folder = std::string("contents:/msg/") + LANGUAGES[index].folder + "/";
    Old old;
    old.framesLeft = 600;
    old.files.push_back(manager.m_Project);
    manager.m_Project = fs::g_Manager->openNow<msg::ProjectFile>((folder + "msg.msbp").c_str(), &fs::g_Memory);
    std::vector<msg::Manager::FileEntry> files;
    files.swap(manager.m_Files);
    for (const msg::Manager::FileEntry& entry : files) {
        const std::string path = folder + entry.first->m_Name + ".msbt";
        if (fs::g_Manager->exists(path.c_str())) {
            manager.m_Files.emplace_back(fs::g_Manager->openNow<msg::MessageFile>(path.c_str(), &fs::g_Memory), entry.second);
        }
        old.files.push_back(entry.first);
    }
    s_Old.push_back(old);
    // The letters a frame prints, as the manager chooses them when it is made.
    const bool saysMore = sys::g_Language == Language::Language_Japanese || sys::g_Language == Language::Language_Chinese ||
                          sys::g_Language == Language::Language_Korean;
    manager.m_DefaultStep = saysMore ? 1.5f : 2.0f;
    pce::features::LoadTexts();
    pce::mods::ReadTextsAgain();
    fprintf(stderr, "[language] the game's text from now on: %s\n", LANGUAGES[index].folder);
}

pce::features::EachFrame s_Frame([] {
    for (size_t i = 0; i < s_Old.size();) {
        if (--s_Old[i].framesLeft > 0) {
            i++;
            continue;
        }
        for (fs::File* const file : s_Old[i].files) {
            file->m_Manager->release(file);
        }
        s_Old.erase(s_Old.begin() + static_cast<ptrdiff_t>(i));
    }
    static int s_Last = -1;
    const int choice = s_Choice != nullptr ? *s_Choice : 0;
    if (s_Last < 0) {
        s_Last = choice;
    }
    if (choice == s_Last || s_Texts.empty() || msg::g_Manager == nullptr || font::g_Manager == nullptr || !font::g_Manager->m_IsReady ||
        msg::g_Manager->getMessageNum() > 0) {
        return;
    }
    s_Last = choice;
    const int index = Choose();
    if (LANGUAGES[index].language != sys::g_Language) {
        Change(index);
    }
});

}  // namespace

/** Before the game starts (host/src/main.cpp), when the save folder is known. `game` is the folder of its files. */
void pce_ChooseLanguage(const std::string& game) {
    portSettingsFileFound();  // reads the settings, if the launcher hasn't
    s_Texts = std::filesystem::u8path(game) / "msg";
    const int index = Choose();
    pce::SetLanguage(LANGUAGES[index].language);
    fprintf(stderr, "[language] the game's text: %s%s\n", LANGUAGES[index].folder, s_Choice == nullptr || *s_Choice == 0 ? " (the computer's language)" : "");
}

/** The code of the language that is chosen, for the menus before the game starts; null: the computer's. */
const char* pce_GetChosenLanguage() {
    static const char* const CODES[LANGUAGE_COUNT] = {"en", "en", "de", "fr", "fr", "es", "es", "it", "nl", "ja", "ko", "zh-hans", "zh-hant"};
    return s_Choice != nullptr && *s_Choice > 0 && *s_Choice <= LANGUAGE_COUNT ? CODES[*s_Choice - 1] : nullptr;
}
