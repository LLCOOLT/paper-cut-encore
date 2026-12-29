// The moves a mode lends, as in Paper Cut (port/src/common/lent_moves_pc.c): the game's own checks on the field ask
// pce_HasMove in place of the pouch. In battle the jump and the hammer stay the file's.
#include "lent_moves.h"

#include <stdio.h>
#include <string.h>

#include "encore/lent_moves.h"
#include "encore/story.h"
#include "pouch/pouch.h"

namespace pce {
namespace lent_moves {
namespace {

struct Name {
    const char* item;
    Move move;
};
const Name NAMES[] = {
    {"ITEM_KEY_PLANE", MOVE_PLANE}, {"ITEM_KEY_SLIT", MOVE_PAPER},     {"ITEM_KEY_ROLL", MOVE_TUBE},
    {"ITEM_KEY_SHIP", MOVE_BOAT},   {"ITEM_KEY_BELLOWS", MOVE_SPRING},
};

unsigned s_Lent[LENDER_COUNT];

}  // namespace

void Lend(Lender lender, unsigned moves) {
    if (s_Lent[lender] != moves) {
        s_Lent[lender] = moves;
        fprintf(stderr, "[moves] lent by %s: %u\n", lender == LENDER_TOWER ? "the Paper Tower" : "the level", moves);
    }
}

unsigned GetMovesOfStory(const std::string& event) {
    const s32 now = pouch::pce_FindStoryEvent(event.c_str());
    const auto isPast = [now](const char* name) { return now >= pouch::pce_FindStoryEvent(name); };
    // (where each chapter begins: the curse of the chapter before it is his by then)
    return isPast("STG6_00")   ? MOVE_ALL
           : isPast("STG5_00") ? MOVE_PLANE | MOVE_PAPER | MOVE_TUBE
           : isPast("STG2_00") ? MOVE_PLANE | MOVE_PAPER
           : isPast("STG1_00") ? MOVE_PLANE
                               : 0;
}

}  // namespace lent_moves
}  // namespace pce

bool pce_LendsMove(const char* item) {
    using namespace pce::lent_moves;
    unsigned lent = 0;
    for (const unsigned moves : s_Lent) {
        lent |= moves;
    }
    if (lent == 0) {
        return false;
    }
    for (const Name& name : NAMES) {
        if (strcmp(item, name.item) == 0) {
            return (lent & name.move) != 0;
        }
    }
    return false;
}

bool pce_HasMove(const char* item) { return pouch::g_PouchData->checkItem(item) > 0 || pce_LendsMove(item); }
