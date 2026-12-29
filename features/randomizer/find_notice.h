#pragma once
// A coloured line at the edge of the picture that says what a find is worth (find_notice.cpp).

#include <string>

#include "types.h"

namespace pce {
namespace randomizer {

/** Archipelago's four kinds of items, with its colours. */
enum Importance { IMPORTANCE_FILLER, IMPORTANCE_USEFUL, IMPORTANCE_NEEDED, IMPORTANCE_TRAP, IMPORTANCE_COUNT };

/** What the item is worth in a seed of the built-in randomizer. */
Importance GetImportance(const std::string& item);

/** Shows "Useful: NAME" in the kind's colour. Several come one after the other. */
void ShowFind(Importance importance, const std::u16string& name);
/** Shows any line in the kind's colour. */
void ShowLine(Importance importance, const std::u16string& text);

}  // namespace randomizer
}  // namespace pce
