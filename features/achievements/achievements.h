#pragma once
// The counters of Paper Cut's achievements for the features here, and what a file has collected. Main thread only.

#include <string>

#include "types.h"

namespace pce {
namespace achievements {

/** Adds to one of Paper Cut's counters (port/achievements.h). Nothing while achievements are off. */
void Count(const std::string& counter, s32 number = 1);

/** How much of something the file being played has, and how much there is. */
struct Total {
    s32 count = 0;
    s32 all = 0;
};
struct Totals {
    Total troubles, badges, recipes, tattles, starPieces, shines;
};
/** Works with achievements off, too, and while this folder sleeps. */
Totals GetTotals();

}  // namespace achievements
}  // namespace pce
