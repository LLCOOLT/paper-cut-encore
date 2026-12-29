// Two badges of the game folded into one that does both. The id of the new badge names the two, so that the save needs
// nothing else: "PCE_FOLD_12_34" with their numbers in the item table, which are the same in every copy of the game.
#include <stdio.h>

#include <algorithm>

#include "encore/features.h"
#include "folded_slots.h"
#include "framework/package.h"
#include "items.h"
#include "new_items/badge_pictures.h"
#include "pages/pages.h"
#include "port/badge_builder.h"
#include "port/run_rules.h"
#include "port/statesync.h"
#include "port/tr.h"
#include "pouch/pouch.h"
#include "pouch/switch.h"
#include "wld/fld/data/item_data.h"
#include "wld/fld/item/data.h"

namespace pce {
namespace new_items {
namespace {

using pages::Format;
using pages::GetText;
using pages::Number;
using pages::Page;
using pages::Row;

const char START[] = "PCE_FOLD_";
const s32 MAX_FOLDED = 16;
const s32 MAX_WORN = 3;
// A second one of these adds nothing, so wearing it twice would only waste BP.
const char* const ONCE_ONLY[] = {
    "ITEM_BADGE_TOGE_WO_GUARD", "ITEM_BADGE_ICENO_CHIKARA", "ITEM_BADGE_BIRIBIRI", "ITEM_BADGE_ITUMO_GENKI",
    "ITEM_BADGE_ITUMO_GENKI_P", "ITEM_BADGE_DAMAGE_GAESHI", "ITEM_BADGE_QUICK_CHANGE", "ITEM_BADGE_HP_MIERU",
    "ITEM_BADGE_TIMING_OSHIEERU", "ITEM_BADGE_SENSEI_SARENAI", "ITEM_BADGE_YATTUKE_ATTACK", "ITEM_BADGE_YATTUKE_TOUCH",
    "ITEM_BADGE_NORONORO_ARUUKU", "ITEM_BADGE_NANIKA_LUCKY", "ITEM_BADGE_ITEM_DERU", "ITEM_BADGE_PIKKYORO_R",
    "ITEM_BADGE_PIKKYORO_B", "ITEM_BADGE_PIKKYORO_G", "ITEM_BADGE_PIKKYORO_Y", "ITEM_BADGE_PIKKYORO_P",
};
const char* const OPPOSITES[][2] = {
    {"ITEM_BADGE_AC_EASY", "ITEM_BADGE_AC_DIFFICULT"},
    {"ITEM_BADGE_MOROHA_NO_YAIBA", "ITEM_BADGE_NAMAKURA_YAIBA"},
    {"ITEM_BADGE_MOROHA_NO_YAIBA_P", "ITEM_BADGE_NAMAKURA_YAIBA_P"},
};

/** The two badges in a folded one; false for any other item. */
bool ReadParts(const std::string& id, std::vector<std::string>* parts) {
    int first, second, length = 0;
    if (sscanf(id.c_str(), "PCE_FOLD_%d_%d%n", &first, &second, &length) != 2 || static_cast<size_t>(length) != id.size()) {
        return false;
    }
    *parts = {GetGameId(first), GetGameId(second)};
    return IsUsable((*parts)[0]) && IsUsable((*parts)[1]);
}

s32 GetFoldedBp(const std::string& a, const std::string& b) {
    const s32 bpA = GetRow(a)->needBp, bpB = GetRow(b)->needBp;
    // A quarter off, but never less than the dearer of the two.
    return std::max({bpA + bpB - (bpA + bpB) / 4, bpA, bpB});
}

s32 GetCoins(s32 bp) { return std::max(10 * bp, 10); }
s32 GetPieces(s32 bp) { return std::max((bp + 1) / 2, 1); }

/**
 * Whether Mario can give so many Star Pieces away. Dazzle's badges cost every Star Piece that there is, so only those are
 * spare that he doesn't need for what is left of Dazzle's stock.
 */
bool HasSparePieces(s32 count) {
    const pouch::PouchData* pouch = pouch::g_PouchData;
    const auto& items = wld::fld::data::g_ItemFind;
    const u8* const stock = pouch->badgeShopWork.badgeTableStarmaniac;  // two bits an item, in the order of the game's items
    s32 needed = 0;
    for (u32 i = 0; items.m_SearchData != nullptr && i < items.m_Count && i / 4 < sizeof(pouch->badgeShopWork.badgeTableStarmaniac); i++) {
        const s32 left = stock[i / 4] >> (i % 4 * 2) & 3;
        if (left > 0) {
            needed += left * items.m_SearchData[i].m_Data->starPiecePrice;
        }
    }
    return pouch->starPiece - count >= needed;
}

std::string PutFolded(const std::vector<std::string>& parts) {
    const std::string name = std::to_string(GetGameIndex(parts[0])) + "_" + std::to_string(GetGameIndex(parts[1]));
    const std::string label = "NEW_ITEMS_FOLD_" + name;
    const s32 bp = GetFoldedBp(parts[0], parts[1]);
    if (GetRow(START + name) == nullptr) {
        if (!PutBadge({START + name, parts[0], label, parts, bp, GetPrice(bp)})) {
            return "";
        }
        ShowFolded(START + name, parts[0], parts[1]);
        Refresh();
    }
    return START + name;
}

/** The word of the file that keeps which badge a place has: its two numbers in one, 0 for none. */
const s32 SLOT_BASE = 10000;
std::string GetSlotWord(int slot) { return "PCE_FOLD_SLOT_" + std::to_string(slot); }
std::string GetSlotBadge(s32 value) {
    return value < SLOT_BASE ? std::string() : START + std::to_string(value / SLOT_BASE - 1) + "_" + std::to_string(value % SLOT_BASE);
}

s32 CountFolded(const std::string* badges) {
    return static_cast<s32>(std::count_if(badges, badges + pouch::BADGE_COUNT, IsFolded));
}

bool CanFold(const std::string& a, const std::string& b) {
    if (a == b || !IsUsable(a) || !IsUsable(b)) {
        return false;
    }
    for (const auto& pair : OPPOSITES) {
        if ((a == pair[0] && b == pair[1]) || (a == pair[1] && b == pair[0])) {
            return false;
        }
    }
    return true;
}

/** Works out again what follows from the badges after some were taken away. */
void Revise() {
    pouch::g_PouchData->reviseMarioParam();
    pouch::g_PouchData->revisePartyParam();
}

/** Puts the two badges in the place of the folded one in slot `index`. */
bool Split(s32 index) {
    const std::string id = pouch::g_PouchData->haveBadges[index];
    std::vector<std::string> parts;
    // The place of the folded badge is free once it is gone, so one more is needed.
    if (!ReadParts(id, &parts) || !pouch::HasItemRoom(parts[0].c_str())) {
        return false;
    }
    pouch::g_PouchData->unequipBadgeIndex(index);
    pouch::g_PouchData->removeItemIndex(id.c_str(), index);
    for (const std::string& part : parts) {
        pouch::AddItem(part.c_str());
    }
    Revise();
    return true;
}

/** The badges Mario has that can be folded, each once; with `with`, those that go with it. */
std::vector<std::string> GetFoldable(const std::string& with) {
    std::vector<std::string> ids;
    for (const std::string& id : pouch::g_PouchData->haveBadges) {
        if ((with.empty() ? IsUsable(id) : CanFold(with, id)) && std::find(ids.begin(), ids.end(), id) == ids.end()) {
            ids.push_back(id);
        }
    }
    return ids;
}

void Fold(const std::string& a, const std::string& b, bool isForCoins) {
    pouch::PouchData* pouch = pouch::g_PouchData;
    const s32 bp = GetFoldedBp(a, b);
    if (isForCoins ? pouch->coin < GetCoins(bp) : pouch->starPiece < GetPieces(bp)) {
        pages::OpenText(GetText("NEW_ITEMS_FOLD_POOR"));
        return;
    }
    const std::string id = CountFolded(pouch->haveBadges) < MAX_FOLDED ? PutFolded({a, b}) : "";
    if (id.empty()) {
        pages::OpenText(GetText("NEW_ITEMS_FOLD_FULL"));
        return;
    }
    if (isForCoins) {
        pouch->coin -= static_cast<s16>(GetCoins(bp));
    } else {
        pouch->starPiece -= static_cast<s16>(GetPieces(bp));
    }
    pouch->removeItemNoEq(a.c_str());
    pouch->removeItemNoEq(b.c_str());
    pouch::AddItem(id.c_str());
    Revise();
    if (gPortBadgeComboMade != nullptr) {
        gPortBadgeComboMade();  // (the Playbill counts it)
    }
    // Back to the first page.
    for (s32 i = 0; i < 3; i++) {
        pages::Close();
    }
    pages::OpenText(Format("NEW_ITEMS_FOLD_DONE", {GetName(id)}));
}

void OpenPay(const std::string& a, const std::string& b) {
    Page page;
    page.text = [a, b] { return Format("NEW_ITEMS_FOLD_PAY", {GetName(a), GetName(b), Number(GetFoldedBp(a, b))}); };
    page.rows = [a, b] {
        const s32 bp = GetFoldedBp(a, b);
        std::vector<Row> rows = {{Format("NEW_ITEMS_FOLD_COINS", {Number(GetCoins(bp))}), [a, b] { Fold(a, b, true); }}};
        if (HasSparePieces(GetPieces(bp))) {
            rows.push_back({Format("NEW_ITEMS_FOLD_PIECES", {Number(GetPieces(bp))}), [a, b] { Fold(a, b, false); }});
        }
        return rows;
    };
    pages::Open(page);
}

/** The list for the first badge, and with `first` the one for the second. */
void OpenParts(const std::string& first) {
    Page page;
    page.text = [first] { return first.empty() ? GetText("NEW_ITEMS_FOLD_FIRST") : Format("NEW_ITEMS_FOLD_SECOND", {GetName(first)}); };
    page.rows = [first] {
        std::vector<Row> rows;
        for (const std::string& id : GetFoldable(first)) {
            rows.push_back({GetName(id), [first, id] { first.empty() ? OpenParts(id) : OpenPay(first, id); }});
        }
        return rows;
    };
    pages::Open(page);
}

void OpenSplit() {
    Page page;
    page.text = [] { return GetText("NEW_ITEMS_FOLD_WHICH"); };
    page.rows = [] {
        std::vector<Row> rows;
        for (s32 i = 0; i < pouch::BADGE_COUNT; i++) {
            if (IsFolded(pouch::g_PouchData->haveBadges[i])) {
                rows.push_back({GetName(pouch::g_PouchData->haveBadges[i]), [i] {
                    if (!Split(i)) {
                        pages::OpenText(GetText("NEW_ITEMS_FOLD_NO_ROOM"));
                    }
                }});
            }
        }
        return rows;
    };
    pages::Open(page);
}

/** With the option off, the folded badges are two again. */
void Update() {
    if (pce_GetOption("new_items.folding") != 0 || !pages::IsFieldFree()) {
        return;
    }
    for (s32 i = 0; i < pouch::BADGE_COUNT; i++) {
        if (IsFolded(pouch::g_PouchData->haveBadges[i])) {
            Split(i);
            return;  // one a frame: the slots have moved
        }
    }
}
pages::RegisterFrame s_Update(Update);

}  // namespace

bool IsFolded(const std::string& id) { return id.compare(0, sizeof(START) - 1, START) == 0; }

/** At most three folded badges are worn, and none whose effect would be there twice for nothing. */
std::string GetWearRefusal(const std::string& id) {
    if (portRunRulesNoBadges() != 0) {
        return portTrGame("The No badges rule is on: no badge can be worn.");
    }
    pouch::PouchData* pouch = pouch::g_PouchData;
    std::vector<std::string> parts = {id};
    const bool isFolded = ReadParts(id, &parts);
    if (isFolded && CountFolded(pouch->equipBadges) >= MAX_WORN) {
        char text[256];
        snprintf(text, sizeof(text), portTrGame("At most %d combined badges can be worn at once."), MAX_WORN);
        return text;
    }
    for (const std::string& part : parts) {
        for (const char* once : ONCE_ONLY) {
            // Two plain badges of a kind stay the player's own choice, as in the game.
            if (part != once) {
                continue;
            }
            for (const std::string& worn : pouch->equipBadges) {
                std::vector<std::string> others = {worn};
                const bool isOtherFolded = ReadParts(worn, &others);
                if ((isFolded || isOtherFolded) && std::find(others.begin(), others.end(), part) != others.end()) {
                    return portTrGame("A combined badge worn already has this effect, and it works only once.");
                }
            }
        }
    }
    return std::string();
}

bool CanWearFolded(const std::string& id) { return GetWearRefusal(id).empty(); }

void RestoreFolded() {
    pouch::PouchData* pouch = pouch::g_PouchData;
    for (s32 i = 0; i < pouch::BADGE_COUNT; i++) {
        const std::string id = pouch->haveBadges[i];
        std::vector<std::string> parts;
        if (id.compare(0, sizeof(PREFIX) - 1, PREFIX) != 0 || GetRow(id) != nullptr || (ReadParts(id, &parts) && !PutFolded(parts).empty())) {
            continue;
        }
        // The game stops at an item it has no row for.
        fprintf(stderr, "[new_items] the badge %s is not known and is taken away\n", id.c_str());
        for (s32 k = i; k < pouch::BADGE_COUNT; k++) {
            const bool isLast = k + 1 == pouch::BADGE_COUNT;
            pouch->haveBadges[k] = isLast ? pouch::ITEM_NULL : pouch->haveBadges[k + 1];
            pouch->equipBadges[k] = isLast ? pouch::ITEM_NULL : pouch->equipBadges[k + 1];
        }
        i--;
    }
}

/** The texts of a folded badge are made of the names of its two. */
void WriteFoldedTexts() {
    for (const std::string& id : pouch::g_PouchData->haveBadges) {
        std::vector<std::string> parts;
        if (!ReadParts(id, &parts)) {
            continue;
        }
        const std::string label = GetRow(id)->labelName;
        if (features::FindText(label.c_str()) == nullptr) {
            features::SetText(label, GetNames(parts, u" + "));
            features::SetText(label + "_ABOUT", Format("NEW_ITEMS_FOLD_DOES", {GetName(parts[0]), GetName(parts[1])}));
        }
    }
}

int GetFoldedSlot(const std::string& id) {
    int first, second;
    if (!IsFolded(id) || pouch::g_Switch == nullptr || pouch::g_PouchData == nullptr ||
        sscanf(id.c_str(), "PCE_FOLD_%d_%d", &first, &second) != 2 || first >= SLOT_BASE || second >= SLOT_BASE) {
        return -1;
    }
    const s32 value = (first + 1) * SLOT_BASE + second;
    int empty = -1, old = -1;
    for (int i = 0; i < PORT_BADGE_COMBO_COUNT; i++) {
        const s32 kept = pouch::g_Switch->getGsw(GetSlotWord(i).c_str());
        if (kept == value) {
            return i;
        }
        const std::string badge = GetSlotBadge(kept);
        const std::string* const bag = pouch::g_PouchData->haveBadges;
        if (kept == 0) {
            empty = empty < 0 ? i : empty;
        } else if (old < 0 && std::find(bag, bag + pouch::BADGE_COUNT, badge) == bag + pouch::BADGE_COUNT) {
            old = i;  // split since then
        }
    }
    const int slot = empty >= 0 ? empty : old;
    if (slot >= 0) {
        pouch::g_Switch->setGsw(GetSlotWord(slot).c_str(), value);
    }
    return slot;
}

const char* GetFoldedOfSlot(int slot) {
    if (slot < 0 || slot >= PORT_BADGE_COMBO_COUNT || pouch::g_Switch == nullptr) {
        return nullptr;
    }
    const std::string id = GetSlotBadge(pouch::g_Switch->getGsw(GetSlotWord(slot).c_str()));
    const wld::fld::data::ItemData* const row = id.empty() ? nullptr : GetRow(id);
    return row != nullptr ? row->id : nullptr;
}

bool GetFoldedParts(int slot, std::string* first, std::string* second) {
    const char* const id = GetFoldedOfSlot(slot);
    std::vector<std::string> parts;
    if (id == nullptr || !ReadParts(id, &parts)) {
        return false;
    }
    *first = parts[0];
    *second = parts[1];
    return true;
}

void OpenFolding() {
    Page page;
    if (portStateSyncOn() != 0) {
        // The badges are shared in a room, and another game has no row for one that is made here.
        page.text = [] { return features::ToWide(portTr("Not during online play: a combined badge is each game's own.")); };
        page.rows = [] { return std::vector<Row>(); };
        pages::Open(page);
        return;
    }
    page.text = [] {
        const pouch::PouchData* pouch = pouch::g_PouchData;
        return Format("NEW_ITEMS_FOLD_TEXT", {Number(pouch->coin), Number(pouch->starPiece)});
    };
    page.rows = [] {
        std::vector<Row> rows;
        if (GetFoldable("").size() >= 2) {
            rows.push_back({GetText("NEW_ITEMS_FOLD_TWO"), [] { OpenParts(""); }});
        }
        const auto& badges = pouch::g_PouchData->haveBadges;
        if (std::any_of(std::begin(badges), std::end(badges), [](const auto& badge) { return IsFolded(badge); })) {
            rows.push_back({GetText("NEW_ITEMS_FOLD_SPLIT"), OpenSplit});
        }
        return rows;
    };
    pages::Open(page);
}

}  // namespace new_items
}  // namespace pce
