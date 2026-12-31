// The language of the game's own text: Paper Cut's row "Text language" (port/settings/features/text_language.cpp is the one of
// the GameCube game, which takes the text from a European disc). A Switch gives a game the language of its owner; here it is
// the computer's, or the one that is chosen on the page or in the launcher. The game asks for it once, when it starts; a choice
// made while it runs is taken up as soon as no message is open: the message files, the letters and the features' texts are those
// of the other language from then on. Pictures with words in them follow when their room or page is loaded the next time.
// Behind the game's languages stand the players' translations (features/mods/mods.h): one of them is the language in whose
// place it is, with its mod's texts, files and letters over it, and the menus are in its own language.
#include <SDL3/SDL_locale.h>
#include <stdio.h>
#include <string.h>

#include <algorithm>
#include <chrono>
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
#include "pce/files.h"
#include "pce/system.h"
#include "port/settings.h"
#include "script/game.h"

using nn::settings::Language;

namespace {

/**
 * The languages that the game has texts in, each in its own words, and the folder of the texts (msg/message_file.cpp).
 * ToGameText (text_tags.cpp) has English names for those that the game's letters can't write.
 */
// (The Chinese ones by their newer names: the pictures with words in them are in files that end in "zh-Hans" and "zh-Hant".)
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
    {"简体中文", "zh", nn::settings::Language_SimplifiedChinese, "CNzh"},
    {"中文 (TW)", "zh-TW", nn::settings::Language_TraditionalChinese, "TWzh"},
};
const int LANGUAGE_COUNT = static_cast<int>(sizeof(LANGUAGES) / sizeof(LANGUAGES[0]));

const int TRANSLATION_MAX = 32;

const char* s_Choices[1 + LANGUAGE_COUNT + TRANSLATION_MAX] = {"Auto"};
const char* const* GetChoices() {
    for (int i = 0; i < LANGUAGE_COUNT; i++) {
        s_Choices[i + 1] = LANGUAGES[i].name;
    }
    return s_Choices;
}

int* const s_Choice = [] {
    int* const choice = portSettingsDeclare("text_language", 0, 0, LANGUAGE_COUNT + TRANSLATION_MAX);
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

struct Translated {
    std::string mod;
    pce::mods::Translation translation;
};
std::vector<Translated>& s_Translations = *new std::vector<Translated>;  // the choices behind the game's languages
std::string& s_Code = *new std::string;                                  // the menus' language with the one that counts
// The chosen translation by its mod's name: its number is another one when a mod is added.
int* const s_Key = portSettingsDeclare("text_translation", 0, 0, 0x7fffffff);

int GetKey(const std::string& mod) {  // FNV-1a, 31 bits, never 0
    uint32_t hash = 2166136261u;
    for (const unsigned char c : mod) {
        hash = (hash ^ c) * 16777619u;
    }
    return static_cast<int>(hash & 0x7fffffff) | 1;
}

/** Keeps which translation was chosen. */
void FollowChoice() {
    static int s_Last = -1;
    const int at = *s_Choice - 1 - LANGUAGE_COUNT;
    if (at >= 0 && at < static_cast<int>(s_Translations.size())) {
        *s_Key = GetKey(s_Translations[at].mod);
    } else if (s_Last >= 0 && *s_Choice != s_Last && *s_Choice <= LANGUAGE_COUNT) {
        *s_Key = 0;  // (chosen by hand: a mod that is only gone for now leaves it)
    }
    s_Last = *s_Choice;
}

/** Reads which translations there are, and finds the chosen one among them. */
void FindTranslations() {
    static auto& s_Names = *new std::vector<std::string*>;  // (never freed: a page may still show one)
    if (!s_Translations.empty()) {
        FollowChoice();
    }
    s_Translations.clear();
    for (const auto& [mod, translation] : pce::mods::FindTranslations()) {
        if (s_Translations.size() < static_cast<size_t>(TRANSLATION_MAX)) {
            s_Translations.push_back({mod, translation});
        }
    }
    int chosen = -1;
    for (size_t i = 0; i < s_Translations.size(); i++) {
        s_Names.push_back(new std::string(s_Translations[i].translation.name));
        s_Choices[1 + LANGUAGE_COUNT + i] = s_Names.back()->c_str();
        chosen = *s_Key != 0 && GetKey(s_Translations[i].mod) == *s_Key ? static_cast<int>(i) : chosen;
    }
    if (chosen >= 0) {
        *s_Choice = 1 + LANGUAGE_COUNT + chosen;
    } else if (*s_Choice > LANGUAGE_COUNT) {
        *s_Choice = 0;
    }
    portSettingsSetChoices("text_language", s_Choices, 1 + LANGUAGE_COUNT + static_cast<int>(s_Translations.size()));
    FollowChoice();
}

/** The translation into one of the computer's languages that the game itself lacks; -1: none. */
int GetTranslationFor(const std::string& language, const std::string& country) {
    const auto toSmall = [](std::string text) {
        for (char& c : text) {
            c = c >= 'A' && c <= 'Z' ? static_cast<char>(c - 'A' + 'a') : c;
        }
        return text;
    };
    const std::string whole = toSmall(language + "-" + country);
    int found = -1;
    for (size_t i = 0; i < s_Translations.size(); i++) {
        const std::string& code = s_Translations[i].translation.code;
        if (!code.empty() && code == whole) {
            return static_cast<int>(i);
        }
        if (!code.empty() && found < 0 && code.substr(0, code.find('-')) == toSmall(language)) {
            found = static_cast<int>(i);
        }
    }
    return found;
}

/** The first of the computer's languages that the game or a translation has; American English when there is none. */
int GetOfComputer(int* translation) {
    int found = -1, count = 0;
    if (SDL_Locale** const locales = SDL_GetPreferredLocales(&count)) {
        for (int i = 0; i < count && locales[i] != nullptr && found < 0; i++) {
            std::string language = locales[i]->language != nullptr ? locales[i]->language : "";
            std::string country = locales[i]->country != nullptr ? locales[i]->country : "";
            if (language.compare(0, 3, "zh-") == 0) {  // (Apple's devices say which letters: "zh-Hant", "zh-Hans")
                country = language.compare(0, 7, "zh-Hant") == 0 ? "TW" : "CN";
                language = "zh";
            }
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
            if (found < 0 && (*translation = GetTranslationFor(language, country)) >= 0) {
                found = std::max(0, Find(s_Translations[*translation].translation.over));
            }
        }
        SDL_free(locales);
    }
    return found >= 0 ? found : 0;
}

bool s_IsGameKnown = false;  // where its files are

/** The chosen language, or the first that this copy has texts in; `isOther`: another translation than before counts from now on. */
int Choose(bool* isOther) {
    const int choice = *s_Choice;
    int translation = choice - 1 - LANGUAGE_COUNT, index;
    if (translation >= 0 && translation < static_cast<int>(s_Translations.size())) {
        index = std::max(0, Find(s_Translations[translation].translation.over));
    } else {
        translation = -1;
        index = choice > 0 && choice <= LANGUAGE_COUNT ? choice - 1 : GetOfComputer(&translation);
    }
    if (!pce::files::HasRomFolder(std::string("msg/") + LANGUAGES[index].folder)) {
        fprintf(stderr, "[language] this copy has no %s: English\n", LANGUAGES[index].folder);
        index = 0;
        translation = -1;
    }
    s_Code = translation >= 0 ? s_Translations[translation].translation.code : "";
    *isOther = pce::mods::ChooseTranslation(translation >= 0 ? s_Translations[translation].mod : "");
    if (translation >= 0) {
        fprintf(stderr, "[language] the translation of %s, in the place of %s\n", s_Translations[translation].mod.c_str(), LANGUAGES[index].folder);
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
    const bool saysMore = sys::g_Language == Language::Language_Japanese || sys::g_Language == Language::Language_SimplifiedChinese ||
                          sys::g_Language == Language::Language_TraditionalChinese ||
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
    static int s_LastKey = 0, s_Last = -1, s_List = 0;
    if (s_List != pce::mods::GetListNumber()) {
        FindTranslations();  // (a mod was added, taken away or switched)
        s_List = pce::mods::GetListNumber();
    }
    FollowChoice();
    const int choice = std::min(*s_Choice, 1 + LANGUAGE_COUNT);  // (a translation's number may change; its key doesn't)
    if (s_Last < 0) {
        s_Last = choice;
        s_LastKey = *s_Key;
    }
    if ((choice == s_Last && *s_Key == s_LastKey) || !s_IsGameKnown || msg::g_Manager == nullptr || font::g_Manager == nullptr || !font::g_Manager->m_IsReady ||
        msg::g_Manager->getMessageNum() > 0) {
        return;
    }
    s_Last = choice;
    s_LastKey = *s_Key;
    bool isOther = false;
    const int index = Choose(&isOther);
    if (isOther) {
        pce::mods::Refresh();  // its files and texts, or no longer them
        s_List = pce::mods::GetListNumber();
    }
    if (LANGUAGES[index].language != sys::g_Language) {
        Change(index);
    }
});

}  // namespace

/** Before the game starts (host/src/main.cpp), when the save folder is known. `game`: where its files are (pce/files.h). */
void pce_ChooseLanguage(const std::string& game) {
    portSettingsFileFound();  // reads the settings, if the launcher hasn't
    s_IsGameKnown = !game.empty();
    FindTranslations();
    bool isOther = false;
    const int index = Choose(&isOther);
    if (isOther && pce::mods::IsListRead()) {
        pce::mods::Refresh();
    }
    pce::SetLanguage(LANGUAGES[index].language);
    fprintf(stderr, "[language] the game's text: %s%s\n", LANGUAGES[index].folder, *s_Choice == 0 ? " (the computer's language)" : "");
}

/** The code of the language that is chosen, for the menus before the game starts; null: the computer's. */
const char* pce_GetChosenLanguage() {
    static const char* const CODES[LANGUAGE_COUNT] = {"en", "en", "de", "fr", "fr", "es", "es", "it", "nl", "ja", "ko", "zh-hans", "zh-hant"};
    const int at = *s_Choice - 1 - LANGUAGE_COUNT;
    if (at >= 0 && at < static_cast<int>(s_Translations.size()) && !s_Translations[at].translation.code.empty()) {
        return s_Translations[at].translation.code.c_str();
    }
    return *s_Choice > 0 && *s_Choice <= LANGUAGE_COUNT ? CODES[*s_Choice - 1] : nullptr;
}

/** The menus' language for the translation that the game is in; null: it is in a language of its own. */
const char* pce_GetTranslationLanguage() { return s_Code.empty() ? nullptr : s_Code.c_str(); }

/** For the launcher, in each of its pictures: the choices, read anew every two seconds (its Mods page adds some). */
void pce_LookForTranslations() {
    static auto s_Next = std::chrono::steady_clock::time_point();
    FollowChoice();
    if (const auto now = std::chrono::steady_clock::now(); now >= s_Next) {
        s_Next = now + std::chrono::seconds(2);
        FindTranslations();
    }
}
