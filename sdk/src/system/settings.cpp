#include "nn/settings/settings_Language.h"

#include <stdint.h>
#include <string.h>

// Declared only by the game's main_loop.cpp.
namespace nn {
namespace settings {

int32_t GetAvailableLanguageCodes(LanguageCode* outCodes, int32_t count);

}  // namespace settings
}  // namespace nn

namespace {

// In the order of nn::settings::Language; the game turns an index back into the enum.
const char* const CODES[] = {"ja", "en-US", "fr",    "de",    "it",    "es",     "zh-CN",   "ko",      "nl",
                             "pt", "ru",    "zh-TW", "en-GB", "fr-CA", "es-419", "zh-Hans", "zh-Hant", "pt-BR"};
const int32_t CODE_COUNT = sizeof(CODES) / sizeof(CODES[0]);
static_assert(CODE_COUNT == nn::settings::Language_BrazilianPortuguese + 1, "a code for every language");

}  // namespace

nn::settings::LanguageCode nn::settings::LanguageCode::Make(Language language) {
    int32_t index = static_cast<int32_t>(language);
    if (index < 0 || index >= CODE_COUNT) {
        index = Language_AmericanEnglish;
    }
    LanguageCode code = {};
    strncpy(code.string, CODES[index], sizeof(code.string) - 1);
    return code;
}

int32_t nn::settings::GetAvailableLanguageCodes(LanguageCode* outCodes, int32_t count) {
    int32_t written = count < CODE_COUNT ? count : CODE_COUNT;
    for (int32_t i = 0; i < written; i++) {
        outCodes[i] = LanguageCode::Make(static_cast<Language>(i));
    }
    return written;
}
