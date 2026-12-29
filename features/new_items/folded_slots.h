#pragma once
// The folded badges' places in the file: Paper Cut's numbers for them are the first one and a place, up to sixteen
// (port/badge_builder.h), and its loadouts and their codes keep a badge by its number.

#include <string>

namespace pce {
namespace new_items {

/** The place of a folded badge, given to it when it is first asked for; -1 for another badge, or when all are taken. */
int GetFoldedSlot(const std::string& id);
/** The badge of a place, null when there is none. */
const char* GetFoldedOfSlot(int slot);
/** The two badges of a place. */
bool GetFoldedParts(int slot, std::string* first, std::string* second);

}  // namespace new_items
}  // namespace pce
