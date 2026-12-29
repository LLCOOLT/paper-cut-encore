#pragma once
// Paper Cut's own foes that stand in a battle as one of the game's: what Goombella says of them, and their entries in the
// Tattle Log's page "Tattle Log: Paper Cut" (port/tattles_plus.h).

#include "wld/btl/unit/btlunit.h"

namespace pce {
namespace paper_cut {

struct OwnFoe {
    const char* key;      // of its entry in the log
    const char* english;  // its name there
    const char* words;    // English, with the marks of Paper Cut's texts; nullptr: the text on the card is changed elsewhere
    const char* lab;      // the entry is listed while this is on; nullptr: always
};

/** Whether `unit` is one of a feature's foes in this battle. The words are kept, so they have to stay where they are. */
using FindOwnFoe = const OwnFoe* (*)(const wld::btl::unit::BTLUNIT* unit);

/** As a static of its file: a feature with `count` foes. */
struct OwnFoes {
    OwnFoes(const OwnFoe* foes, int count, FindOwnFoe find);
};

}  // namespace paper_cut
}  // namespace pce
