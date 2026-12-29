#pragma once
// The two sides of a versus fight as the set-up has them (port/versus.h), made into what the game asks of a player: a pouch.
// Paper Cut's numbers and lists (port/src/aurora/versus_aurora.c), with this game's names for the badges and items.

#include <string>

#include "pouch/pouch.h"

struct PortVersusSide;  // (port/versus.h, whose own names are in the way of the battle's)

namespace pce {
namespace versus {

/** What of the pouch belongs to a side, for one side: the rest of the pouch is both sides'. */
struct Belongings {
    s16 hp = 0, maxHp = 0, fp = 0, maxFp = 0, ap = 0, maxAp = 0, level = 1, maxHpBase = 0, maxFpBase = 0, freeBp = 0, maxBp = 0;
    char bootsLv = 1, hammerLv = 1;
    u16 starStones = 0;
    std::string keyItems[pouch::KEY_ITEM_COUNT], haveItems[pouch::HAVE_ITEM_COUNT];
    std::string haveBadges[pouch::BADGE_COUNT], equipBadges[pouch::BADGE_COUNT];
    pouch::PouchParty party[pouch::PARTY_COUNT];
};

/** What the pouch has. */
Belongings Copy(const pouch::PouchData& pouch);
/** Changes places with it. */
void Swap(Belongings* belongings, pouch::PouchData* pouch);

/** The bout's rules that change what a side begins with. */
struct Extras {
    int card = -1;            // PORT_VERSUS_CARD_..
    bool isUnderdog = false;  // it lost the last bout
};

/** Makes the pouch that of `side`. What else the pouch has, such as the key items of the story, stays. */
void MakePouch(const PortVersusSide& side, const Extras& extras, pouch::PouchData* pouch);

/** The other side on this rung of the ladder. */
void MakeLadderSide(int rung, PortVersusSide* side);

/** "UNITKIND_PARTY_.." of the first of the side's partners, "UNITKIND_NULL" without any. */
const char* GetFirstPartner(const PortVersusSide& side);

/** The game's battle whose stage, audience and music a fight at `stage` (0 to PORT_VERSUS_STAGES - 1) has. */
const char* GetStageBattle(int stage);

}  // namespace versus
}  // namespace pce
