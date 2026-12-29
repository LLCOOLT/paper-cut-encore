// What Paper Cut's texts say differently in this game (port/tr.h: gPortTextWords): it comes from a cartridge and not from a
// disc, its saves are in folders, its controller has ZL, ZR and minus, and what Paper Cut calls the remake is the game itself.
// words.inc has the texts, English to English. The other languages of the new ones are in languages/CODE.txt beside it, which
// the build puts among Paper Cut's own (cmake/paper_cut.cmake).
#include <stdio.h>
#include <stdlib.h>

#include <string_view>
#include <unordered_map>

#include "framework/kit.h"
#include "port/settings.h"
#include "port/tr.h"

namespace {

const struct {
    const char* paperCut;
    const char* own;
} WORDS[] = {
#include "words.inc"
};

const char* GetWords(const char* english) {
    static const std::unordered_map<std::string_view, const char*> s_Words = [] {
        std::unordered_map<std::string_view, const char*> words;
        for (const auto& text : WORDS) {
            words.emplace(text.paperCut, text.own);
        }
        return words;
    }();
    const auto found = s_Words.find(english);
    return found != s_Words.end() ? found->second : nullptr;
}

/** Before every other global object: some ask for texts. */
__attribute__((constructor(200))) void Announce() { gPortTextWords = GetWords; }

/** PCE_LIST_ROWS=FILE: every row of the settings that is shown now, with its help and choices, for a check of the words. */
void ListRows(const char* path) {
    FILE* const file = fopen(path, "wb");
    if (file == nullptr) {
        return;
    }
    static PortSettingsPageRow s_Rows[1024];
    const char* tabs[64];
    const int count = portSettingsTabOrder(tabs, 64);
    for (int t = 0; t < count && t < 64; t++) {
        const int rows = portSettingsPageRows(tabs[t], s_Rows, 1024);
        for (int i = 0; i < rows && i < 1024; i++) {
            const PortSettingsControl& row = s_Rows[i].c;
            fprintf(file, "%s\t%s\t%d\t%s\t%s\t", tabs[t], s_Rows[i].group != nullptr ? s_Rows[i].group : "", row.kind, portTr(row.label),
                    row.note != nullptr ? portTr(row.note) : "");
            for (int c = 0; row.kind == 1 && row.choices != nullptr && c < row.count; c++) {
                fprintf(file, "%s%s", c > 0 ? " | " : "", portTr(row.choices[c]));
            }
            fprintf(file, "\n");
        }
    }
    fclose(file);
}

pce::features::EachFrame s_Frame([] {
    static const char* const s_Path = getenv("PCE_LIST_ROWS");
    static int s_Frames = 0;
    if (s_Path != nullptr && ++s_Frames == 300) {
        ListRows(s_Path);
    }
});

}  // namespace
