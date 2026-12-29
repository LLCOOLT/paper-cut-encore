// Rows of Paper Cut's battles for what this game has by itself, and which it leaves out therefore. The other way round, without
// it, is a choice among the original's rules (original_rules.inc).
#include <string.h>

#include "framework/kit.h"
#include "port/labs.h"

namespace {

const struct {
    const char* tab;
    const char* label;  // as it was added
} ROWS[] = {
    // The ring's "Tattle Check" reads any tattle again, and the turn is still Mario's. Instead: original_tattle_turn.
    {"Enhancements", "Tattle without a turn"},
    // He waits in the Glitz Pit by himself after Jolene's trouble. Instead: original_prince_mush.
    {"Extras", "Prince Mush"},
};

int (*s_Before)(const char* tab, const char* label);

int IsRowNotHere(const char* tab, const char* label) {
    if (tab != nullptr && label != nullptr) {
        for (const auto& row : ROWS) {
            if (strcmp(label, row.label) == 0 && strcmp(tab, row.tab) == 0) {
                return 1;
            }
        }
    }
    return s_Before != nullptr ? s_Before(tab, label) : 0;
}

// The lists of this kind ask each other. runs_not_here.cpp takes its place in the second frame; this one comes after it.
pce::features::EachFrame s_Frame([] {
    static int s_Frames = 0;
    if (s_Frames < 3 && ++s_Frames == 3) {
        s_Before = gPortSettingNotHere;
        gPortSettingNotHere = IsRowNotHere;
    }
});

}  // namespace
