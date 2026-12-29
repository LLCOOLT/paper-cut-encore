// What Paper Cut's practice tools ask of the game (extern/paper_cut/include/port/practice_tools.h, practice_lag.h). Items
// have numbers there and names here; the import of GameCube saves knows which is which.
#include <stdio.h>
#include <string.h>

#include <string>

#include "encore/features.h"
#include "encore/tools.h"
#include "online/online.h"
#include "field_numbers.h"
#include "new_items/items.h"
#include "port/practice_lag.h"
#include "port/practice_tools.h"
#include "port/settings.h"
#include "port/statesync.h"
#include "randomizer/places.h"
#include "shared/shared.h"
#include "tool_kit/tools.h"
#include "wld/fld/item/data.h"

namespace {

struct Pair {
    int number;
    const char* name;
};
struct StoryFlag {
    const char* event;
    const char* flag;
};
#include "import_saves/gamecube_tables.inc"

// Where each kind of item begins in the GameCube version's list, and where its key items end. Paper Cut's own items come
// after the badges, and behind them the few that only this game has.
const int FIRST_KEY_ITEM = 1, FIRST_ITEM = 0x79, FIRST_BADGE = 0xF0, END = OWN_ITEMS_END;

/** This game's name of the item, or null when it has none like it. */
const char* FindItem(int number) {
    return pce::field::GetItemName(number);
}

const int LAG_STEP = 50;  // milliseconds between the row's choices
const int LAG_STEPS = 6;

}  // namespace

extern "C" {

int portPracticeInGame(void) { return pce::shared::IsInGame() && pce_IsReplayOff() ? 1 : 0; }

const char* portPracticeEditRefusal(void) {
    return !pce_IsReplayOff() || pce::online::IsTogether() ? "Not online or in a replay." : nullptr;
}

int portPracticeItemFirst(int kind) { return kind == 0 ? FIRST_ITEM : kind == 1 ? FIRST_BADGE : FIRST_KEY_ITEM; }
int portPracticeItemEnd(int kind) { return kind >= 0 && kind <= 2 ? END : FIRST_ITEM; }

// (the linked games' while their game is there and their setting on; Paper Cut's own aren't in the editor)
int portPracticeItemListed(int id) {
    return pce::field::GetEditedItemName(id) != nullptr && (!pce::field::IsLinkedItem(id) || pce::field::IsLinkedItemOn(id)) ? 1 : 0;
}

// The badge maker's choices: a made badge is sold without a badge that new_items doesn't take.
int portBadgeMakerTakes(int id) {
    const char* const item = FindItem(id);
    return item != nullptr && pce::new_items::IsUsable(item) ? 1 : 0;
}

const char* portPracticeItemName(int id, char* out, int size) {
    const char* const item = pce::field::GetEditedItemName(id);
    const std::string name = item != nullptr ? pce::shared::ToUtf8(pce::randomizer::GetItemName(item)) : "?";
    // cut between two letters, never inside one
    size_t length = name.size() < static_cast<size_t>(size) ? name.size() : static_cast<size_t>(size) - 1;
    while (length < name.size() && length > 0 && (name[length] & 0xC0) == 0x80) {
        length--;
    }
    memcpy(out, name.data(), length);
    out[length] = '\0';
    return out;
}

// features/simulated_lag does the holding back. Paper Cut's row asks here first, before main, so that its setting is there.
int portPracticeLagMs(void) {
    static const int* const s_Setting = portSettingsDeclare("practice_lag", 0, 0, LAG_STEPS);
    return portStateSyncOn() != 0 ? 0 : *s_Setting * LAG_STEP;
}
int portPracticeLagActive(void) { return portPracticeLagMs() > 0 && pce::tools::IsInBattle() ? 1 : 0; }

}  // extern "C"
