// How many items Mario can carry: Paper Cut's row "Bag size". Never more than PouchData has places for, so that every file
// stays one of the game's. Without a choice it is the game's own size (features/paper_cut/itself_rules.cpp).
#include "encore/features.h"
#include "port/settings.h"
#include "pouch/pouch.h"

s32 pce_GetItemBagSlots(const pouch::PouchData* pouch) {
    enum { SIZE_GAMECUBE, SIZE_LARGE, SIZE_GAME };  // the row's choices: 10, 20 at once, 15; the Strange Sack makes it 20
    static const int* const s_Size = portSettingsDeclare("bigger_bag", SIZE_GAME, SIZE_GAMECUBE, SIZE_GAME);
    auto* mut = const_cast<pouch::PouchData*>(pouch);
    if (*s_Size == SIZE_LARGE || (mut != nullptr && mut->checkItem("ITEM_KEY_POUCH") != 0)) {
        return pouch::HAVE_ITEM_COUNT;
    }
    return *s_Size == SIZE_GAMECUBE ? 10 : pouch::HAVE_ITEM_COUNT_SMALL;
}
