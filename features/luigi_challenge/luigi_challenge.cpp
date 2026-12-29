// Luigi's challenge: every badge costs 1 BP, Mario starts with more BP and gets no star points (run_rules.cpp leaves
// those out).
#include <algorithm>
#include <vector>

#include "adventure_core/core.h"
#include "paper_cut/fights_rules.h"
#include "port/luigi_challenge.h"
#include "port/tr.h"
#include "pouch/pouch.h"
#include "wld/fld/data/item_data.h"

namespace {

using namespace pce::adventure;
using wld::fld::item::ItemData;

// The file's record.
const char ON[] = "LUIGI_ON";
const char ADDED[] = "LUIGI_ADDED";  // the BP it gave
const char SPENT[] = "LUIGI_SPENT";  // BP given earlier that couldn't be taken back: next time it gives that much less

/** A badge whose cost is held at 1, and its own cost. */
struct Cost {
    ItemData* item;
    s32 bp;
};
std::vector<Cost> s_Costs;
const ItemData* s_Table = nullptr;

/**
 * The item table lies in memory the game loaded for itself, so its costs can be written; every menu and shop then shows
 * them.
 */
void HoldCosts() {
    const ItemData* table = wld::fld::data::GetItemTable();
    if (table != s_Table) {
        s_Costs.clear();  // loaded again: the old one is gone
        s_Table = table;
    }
    for (ItemData* item = const_cast<ItemData*>(table); item != nullptr && item->id != nullptr; item++) {
        if (item->needBp > 1) {
            s_Costs.push_back({item, item->needBp});
            item->needBp = 1;
        }
    }
}

void LiftCosts() {
    if (wld::fld::data::GetItemTable() == s_Table) {
        for (const Cost& cost : s_Costs) {
            cost.item->needBp = cost.bp;
        }
    }
    s_Costs.clear();
    s_Table = nullptr;
}

void Revise() {
    pouch::g_PouchData->reviseMarioParam();
    pouch::g_PouchData->revisePartyParam();
}

void Begin() {
    pouch::PouchData* pouch = pouch::g_PouchData;
    const s32 start = portLuigiChallengeStep(pce::fights::GetChallenge("challenge_luigi_bp")) - GetRecord(SPENT);
    const s32 added = std::max(0, start - pouch->maxBp);
    pouch->maxBp += added;
    SetRecord(ADDED, added);
    SetRecord(ON, 1);
    Revise();
    pce::fights::Notice(portTr("Luigi's challenge"), portTrf("Mario has %d BP, and every badge costs 1. No more level-ups.", pouch->maxBp));
}

/** Badges beyond Mario's BP come off, the last in the list first. */
bool TakeBadgesOff() {
    pouch::PouchData* pouch = pouch::g_PouchData;
    s32 left = pouch->maxBp;
    bool isAnyOff = false;
    for (s32 i = 0; i < pouch::BADGE_COUNT; i++) {
        const ItemData* item = pouch->equipBadges[i] != pouch::ITEM_NULL ? wld::fld::data::GetItemData(pouch->equipBadges[i].c_str()) : nullptr;
        if (item != nullptr && item->needBp > left) {
            isAnyOff = pouch->unequipBadgeIndex(i) || isAnyOff;
        } else if (item != nullptr) {
            left -= std::max<s32>(0, item->needBp);
        }
    }
    return isAnyOff;
}

void End() {
    pouch::PouchData* pouch = pouch::g_PouchData;
    const s32 taken = std::min<s32>(GetRecord(ADDED), pouch->maxBp);
    pouch->maxBp -= taken;
    SetRecord(SPENT, GetRecord(SPENT) + GetRecord(ADDED) - taken);
    SetRecord(ADDED, 0);
    SetRecord(ON, 0);
    const bool isAnyOff = TakeBadgesOff();
    Revise();
    pce::fights::Notice(portTr("Luigi's challenge"),
                        portTr(isAnyOff ? "It's off: Mario's BP and the badges' costs are back. Badges that no "
                                          "longer fit were taken off."
                                        : "It's off: Mario's BP and the badges' costs are back."));
}

void Update() {
    if (!IsOwnFile()) {
        LiftCosts();
        return;
    }
    const bool isOn = pce::fights::IsRunRule("challenge_luigi");
    const bool isHeld = s_Table != nullptr;
    if (isHeld && isOn) {
        HoldCosts();  // the table may have been loaded again
    }
    // Nothing changes under an open menu or a battle.
    if (!IsFieldFree()) {
        return;
    }
    if (isOn && !isHeld) {
        HoldCosts();
        Revise();
    } else if (!isOn && isHeld) {
        LiftCosts();
        Revise();
    }
    if (isOn && GetRecord(ON) == 0) {
        Begin();
    } else if (!isOn && GetRecord(ON) != 0) {
        End();
    }
}
FrameFunction s_Update(Update);

}  // namespace

extern "C" void portLuigiChallengeForget(void) {
    SetRecord(ON, 0);
    SetRecord(ADDED, 0);
    SetRecord(SPENT, 0);
}
