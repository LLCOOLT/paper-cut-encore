// The original's shops, prices, prizes, and what the audience throws. The numbers are the GameCube game's.
#include <math.h>
#include <stdio.h>
#include <string.h>

#include <algorithm>
#include <iterator>
#include <string>
#include <vector>

#include "../add_on/scriptarray/scriptarray.h"
#include "as/string.h"
#include "encore/original_rules.h"
#include "framework/kit.h"
#include "math/random.h"
#include "original_calls.h"
#include "original_check.h"
#include "pouch/pouch.h"
#include "script/tou_main.h"
#include "script/field.h"
#include "wld/btl/audience.h"
#include "wld/btl/constants.h"
#include "wld/btl/data/unit_data.h"
#include "wld/fld/data/item_data.h"
#include "wld/fld/data/ui_data.h"
#include "wld/fld/item/item.h"
#include "wld/fld/item/manager.h"
#include "wld/fld/manager.h"
#include "wld/fld/player/player.h"
#include "wld/fld/state.h"
#include "wld/manager.h"
#include "wld/res/res.h"

namespace {

using namespace wld;
using pce::original::Call;
using pce::original::OnCall;

/** Something in the game's own tables that a rule changes, and gives back when it goes. */
template <class T>
class Swap {
public:
    void set(T* place, bool isOriginal, T original) {
        if (place != m_Place) {  // the table was loaded anew
            m_Place = place;
            m_IsOriginal = false;
        }
        if (place != nullptr && isOriginal != m_IsOriginal) {
            m_IsOriginal = isOriginal;
            if (isOriginal) {
                m_Own = *place;
            }
            *place = isOriginal ? original : m_Own;
        }
    }

private:
    T* m_Place = nullptr;
    T m_Own = {};
    bool m_IsOriginal = false;
};

/** Whether the tables are to be gone through: they are others than the last time, or the rule is. */
bool IsNews(const void* table, bool isOriginal, const void*& lastTable, bool& wasOriginal) {
    const bool isNews = table != lastTable || isOriginal != wasOriginal;
    lastTable = table;
    wasOriginal = isOriginal;
    return isNews && table != nullptr;
}

// --- What badges cost ---

struct Price {
    const char* badge;
    u16 price, bargain, sale;
};
const Price PRICES[] = {
#include "original_prices.inc"
};

void SetPrices() {
    static const void* s_Table;
    static bool s_WasOriginal;
    static Swap<u16> s_Swaps[std::size(PRICES)][3];
    const bool isOriginal = pce_IsOriginal(PCE_ORIGINAL_BADGE_PRICES);
    if (!IsNews(fld::data::GetItemTable(), isOriginal, s_Table, s_WasOriginal)) {
        return;
    }
    for (size_t i = 0; i < std::size(PRICES); i++) {
        const Price& price = PRICES[i];
        auto* const item = const_cast<fld::item::ItemData*>(fld::data::GetItemData((std::string("ITEM_BADGE_") + price.badge).c_str()));
        s_Swaps[i][0].set(item != nullptr ? &item->price : nullptr, isOriginal, price.price);
        s_Swaps[i][1].set(item != nullptr ? &item->bargainPrice : nullptr, isOriginal, price.bargain);
        s_Swaps[i][2].set(item != nullptr ? &item->tradePrice : nullptr, isOriginal, price.sale);
    }
}

// --- What Charlieton has in the Pit ---

/** In the order of this game's list, which has the best mushroom and syrup, and prices of their own for the last two. */
const char* const PIT_GOODS[] = {"ITEM_USE_KINOKO",      "ITEM_USE_SUPER_KINOKO", "ITEM_USE_HONEY_SYRUP",
                                 "ITEM_USE_MAPLE_SYRUP", "ITEM_USE_FIRE_FLOWER",  "ITEM_USE_KAMINARI_DOKKAN"};

/** The rows of a shop, in the table of all; null while there is none. */
fld::data::UIShopData* FindShop(const char* name) {
    res::ResElf* const elf = g_Wld != nullptr && g_Wld->m_UiData.get() != nullptr ? g_Wld->m_UiData.getAs<res::ResElf>() : nullptr;
    auto* row = elf != nullptr && elf->m_File != nullptr ? static_cast<fld::data::UIShopData*>(elf->getSymbol("wld::fld::data::s_UIShopData"))
                                                         : nullptr;
    while (row != nullptr && (row->shop == nullptr || strcmp(row->shop, name) != 0)) {
        row = row->shop != nullptr && strcmp(row->shop, "END") == 0 ? nullptr : row + 1;
    }
    return row;
}

/** An item there costs a tenth of its price for each floor and for eleven more, and there is no most. */
void SetPitPrices() {
    static Swap<f32> s_Floors, s_Most;
    const auto* const elf = g_Wld != nullptr && g_Wld->m_FieldData.get() != nullptr ? g_Wld->m_FieldData.getAs<res::ResElf>() : nullptr;
    if (elf == nullptr || elf->m_File == nullptr) {
        return;
    }
    const bool isOriginal = pce_IsOriginal(PCE_ORIGINAL_PIT_SHOP);
    auto* const floors = const_cast<FieldData*>(GetParameter("JON_SHOP_PRICE_PARAM", 0));
    auto* const most = const_cast<FieldData*>(GetParameter("JON_SHOP_PRICE_MAX", 0));
    s_Floors.set(floors != nullptr ? &floors->m_Float : nullptr, isOriginal, 11.0f);
    s_Most.set(most != nullptr ? &most->m_Float : nullptr, isOriginal, 9999.0f);
}

void SetPitShop() {
    static const void* s_Table;
    static bool s_WasOriginal;
    static Swap<const char*> s_Items[std::size(PIT_GOODS)];
    static Swap<s32> s_Prices[std::size(PIT_GOODS)];
    const char SHOP[] = "badge_bottakuru100_table";
    const bool isOriginal = pce_IsOriginal(PCE_ORIGINAL_PIT_SHOP);
    if (g_Wld == nullptr || !IsNews(g_Wld->m_UiData.get(), isOriginal, s_Table, s_WasOriginal)) {
        return;
    }
    fld::data::UIShopData* const rows = FindShop(SHOP);
    if (rows == nullptr) {
        s_Table = nullptr;  // (not loaded to the end)
        return;
    }
    if (fld::data::GetShopItemCount(SHOP) != static_cast<s32>(std::size(PIT_GOODS))) {
        return;
    }
    for (size_t i = 0; i < std::size(PIT_GOODS); i++) {
        s_Items[i].set(&rows[i].item, isOriginal, PIT_GOODS[i]);
        s_Prices[i].set(&rows[i].price, isOriginal, 0);  // by the item's own price and the floor
    }
}

// --- What the audience throws, and what its Star Power is worth ---

const s32 KINDS = 13;  // the others aren't in the original

const btl::AudienceItemKind TOADS[] = {{"ITEM_USE_COIN", 10},         {"ITEM_USE_HEART", 10},           {"ITEM_USE_FLOWER", 10},
                                       {"ITEM_USE_KINOKO", 50},       {"ITEM_USE_SUPER_KINOKO", 10},    {"ITEM_USE_ULTRA_KINOKO", 1},
                                       {"ITEM_USE_KINKYUU_KINOKO", 5}, {"ITEM_USE_HONEY_SYRUP", 10},    {"ITEM_USE_FIRE_FLOWER", 10},
                                       {"ITEM_USE_KAMINARI_DOKKAN", 5}, {"ITEM_USE_KIRAKIRA_OTOSHI", 5}, {nullptr, 0}};
const btl::AudienceItemKind XNAUTS[] = {{"ITEM_TRASH_BRICK", 10}, {"ITEM_TRASH_EMPTY_CAN", 10}, {nullptr, 0}};
const btl::AudienceItemKind BOOS[] = {{"ITEM_USE_TEKI_YOKEERU", 10}, {"ITEM_USE_TERESANO_FUKU", 20}, {"ITEM_USE_SHIKAESHINO_KONA", 10},
                                      {"ITEM_TRASH_BRICK", 10},      {"ITEM_TRASH_EMPTY_CAN", 10},   {nullptr, 0}};
const btl::AudienceItemKind HAMMER_BROS[] = {{"ITEM_TRASH_HAMMER", 10}, {nullptr, 0}};
const btl::AudienceItemKind DULL_BONES[] = {{"ITEM_TRASH_BONE", 10}, {"ITEM_TRASH_BRICK", 10}, {"ITEM_TRASH_EMPTY_CAN", 10}, {nullptr, 0}};
const btl::AudienceItemKind SHY_GUYS[] = {
    {"ITEM_USE_KOORINO_IBUKI", 10},     {"ITEM_USE_YURAYURA_JISHIN", 10}, {"ITEM_USE_BIRIBIRI_KINOKO", 10}, {"ITEM_USE_NEMURE_YOIKOYO", 10},
    {"ITEM_USE_GURUGURU_MEMAWASHI", 10}, {"ITEM_USE_MADOWASENO_KONA", 10}, {"ITEM_USE_DEKADEKA_DRINK", 10}, {"ITEM_USE_STOP_WATCH", 10},
    {"ITEM_USE_MINIMINI_KUN", 10},      {"ITEM_USE_FUNYAFUNYA_KUN", 10},  {"ITEM_USE_IREKAEERU", 10},       {"ITEM_USE_ATTIIKE_SHISSHI", 10},
    {"ITEM_USE_NANIGA_OKORUKANA", 10},  {"ITEM_USE_SUITOORU", 10},        {"ITEM_TRASH_BRICK", 30},         {"ITEM_TRASH_EMPTY_CAN", 30},
    {nullptr, 0}};
const btl::AudienceItemKind PUNIES[] = {{"ITEM_USE_COIN", 10},           {"ITEM_USE_HEART", 10},         {"ITEM_USE_FLOWER", 10},
                                        {"ITEM_USE_SINABITA_KINOKO", 30}, {"ITEM_USE_HONEY_SYRUP", 20},   {"ITEM_USE_MAPLE_SYRUP", 5},
                                        {"ITEM_USE_ROYAL_JELLY", 1},      {"ITEM_USE_SUKKIRI_DRINK", 10}, {"ITEM_USE_JIWAJIWA_KINOKO", 10},
                                        {"ITEM_USE_JIWAJIWA_SYRUP", 10},  {nullptr, 0}};
const btl::AudienceItemKind KOOPAS[] = {{"ITEM_USE_COIN", 10},           {"ITEM_USE_HEART", 10},     {"ITEM_USE_FLOWER", 10},
                                        {"ITEM_USE_KATIKATI_KOURA", 10}, {"ITEM_USE_POW_BLOCK", 10}, {"ITEM_TRASH_BRICK", 10},
                                        {"ITEM_TRASH_EMPTY_CAN", 10},    {nullptr, 0}};
const btl::AudienceItemKind GOOMBAS[] = {{"ITEM_TRASH_BRICK", 20}, {"ITEM_TRASH_EMPTY_CAN", 20}, {nullptr, 0}};
const btl::AudienceItemKind LUIGI[] = {{"ITEM_USE_COIN", 10},         {"ITEM_USE_HEART", 10},        {"ITEM_USE_FLOWER", 10},
                                       {"ITEM_USE_KINOKO", 10},       {"ITEM_USE_SUPER_KINOKO", 10}, {"ITEM_USE_ULTRA_KINOKO", 10},
                                       {"ITEM_USE_HONEY_SYRUP", 10},  {"ITEM_USE_MAPLE_SYRUP", 10},  {"ITEM_USE_ROYAL_JELLY", 10},
                                       {"ITEM_USE_KIRAKIRA_OTOSHI", 10}, {"ITEM_TRASH_BRICK", 10},   {nullptr, 0}};
/** By the kinds' order; null for one that throws nothing in either game. */
const btl::AudienceItemKind* const THROWS[KINDS] = {TOADS,  XNAUTS, BOOS,    HAMMER_BROS, DULL_BONES, SHY_GUYS, nullptr,
                                                    PUNIES, KOOPAS, nullptr, GOOMBAS,     nullptr,    LUIGI};
/** A Toad counts for three, and a Dull Bones for nothing. */
const f32 STAR_WEIGHTS[KINDS] = {3.0f, 1.0f, 1.0f, 1.0f, 0.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f};

/** A battle takes the kinds from their file as it begins; the rules are put in after it. */
void SetAudience() {
    static Swap<const btl::AudienceItemKind*> s_Throws[KINDS];
    static Swap<f32> s_Weights[KINDS];
    for (s32 i = 0; i < KINDS; i++) {
        btl::AudienceKindParam& kind = btl::g_AudienceKindParams[i];
        // Filled anew with its own while the rule was on: it is this game's again.
        if (kind.m_Items != nullptr && THROWS[i] != nullptr) {
            if (kind.m_Items != THROWS[i]) {
                s_Throws[i] = {};
            }
            s_Throws[i].set(&kind.m_Items, pce_IsOriginal(PCE_ORIGINAL_GIFTS), THROWS[i]);
        }
        if (kind.m_Model != nullptr) {
            if (kind.m_SpWeight != STAR_WEIGHTS[i]) {
                s_Weights[i] = {};
            }
            s_Weights[i].set(&kind.m_SpWeight, pce_IsOriginal(PCE_ORIGINAL_BALANCE), STAR_WEIGHTS[i]);
        }
    }
}

/** Hammer Throw: more with each hammer, a failed command half as much, and it stops at defense. First Attack costs 1 BP. */
void SetBadges() {
    static const void* s_Table;
    static bool s_WasOriginal;
    static Swap<s64> s_Powers[6];
    static Swap<u32> s_Flags;
    static Swap<s8> s_Cost;
    const s64 POWERS[] = {0, 1, 1, 3, 2, 5};  // each hammer's, with a failed command and a good one
    const bool isOriginal = pce_IsOriginal(PCE_ORIGINAL_BALANCE);
    const void* const table = btl::data::g_WeaponTable.m_Count > 0 && fld::data::GetItemTable() != nullptr ? &btl::data::g_WeaponTable : nullptr;
    if (!IsNews(table, isOriginal, s_Table, s_WasOriginal)) {
        return;
    }
    if (btl::data::WEAPON* const weapon = btl::data::GetWeapon("MARIO_WEAPON_HAMMER_NAGERU")) {
        for (size_t i = 0; i < std::size(POWERS); i++) {
            s_Powers[i].set(&weapon->m_RawPower[i], isOriginal, POWERS[i]);
        }
        s_Flags.set(&weapon->m_SpecialFlags, isOriginal, weapon->m_SpecialFlags & ~btl::data::WEAPON_SPECIAL_FLAG_PIERCE_DEFENCE);
    }
    auto* const badge = const_cast<fld::item::ItemData*>(fld::data::GetItemData("ITEM_BADGE_YATTUKE_ATTACK"));
    s_Cost.set(badge != nullptr ? &badge->needBp : nullptr, isOriginal, 1);
}

// --- Running away costs coins ---

/** Mario loses a coin every half second for three seconds; he may pick them up again. */
void DropFleeCoins() {
    const f32 LOSES_FOR = 3.0f, EACH = 0.5f;
    static bool s_WasBattle;
    static f32 s_Left;
    if (pouch::g_PouchData == nullptr || fld::g_Manager == nullptr) {
        return;
    }
    if (s_WasBattle && !fld::g_IsInBattle && pce_IsOriginal(PCE_ORIGINAL_FLEE_COINS) &&
        pouch::g_PouchData->encount.battleInfo.m_Result == btl::BATTLERESULT_ESCAPE) {
        s_Left = LOSES_FOR;
    }
    s_WasBattle = fld::g_IsInBattle;
    if (s_Left <= 0.0f || s_WasBattle) {
        s_Left = s_WasBattle ? 0.0f : s_Left;
        return;
    }
    fld::player::Player* const mario = pce::features::IsFieldFree() ? pce::features::GetPlayer() : nullptr;
    if (mario == nullptr) {
        return;
    }
    const f32 before = s_Left;
    s_Left -= pouch::g_PouchData->fieldTimeStep / 60.0f;
    if (floorf(before / EACH) == floorf(s_Left / EACH) || s_Left <= 0.0f || pouch::g_PouchData->coin <= 0) {
        return;
    }
    pouch::g_PouchData->coin--;
    fld::item::SetupParam coin;
    coin.itemId = "ITEM_USE_COIN";
    coin.name = "dropitem";
    coin.pos = mario->m_Position + math::Vec3(0.0f, 3.0f, 0.0f);
    coin.dir = static_cast<f32>(math::Randi(359));
    coin.moveSpeed = 0.2f;
    coin.vanishType = fld::item::VANISH_TYPE_TIME;
    coin.entryType = fld::item::ENTRY_TYPE_DROP;
    coin.fromType = fld::item::FROM_TYPE_ENEMY;
    fld::g_Manager->m_ItemManager->entry(&coin);
}

pce::features::EachFrame s_Frame([] {
    SetPrices();
    SetPitShop();
    SetPitPrices();
    SetAudience();
    SetBadges();
    DropFleeCoins();
});

// --- Troubles and the Glitz Pit ---

/** The Troubles that pay 20 coins in the original, and one that pays more there than here. */
OnCall s_Trouble(PCE_ORIGINAL_TROUBLE_COINS, "field::GetFloatParameter", [](const Call& call) {
    const char REWARD[] = "IRI_REWARD_";
    const char* const name = call.getText(0);
    if (strncmp(name, REWARD, sizeof(REWARD) - 1) != 0) {
        return PCE_CALL_RUN;
    }
    const char* const trouble = name + sizeof(REWARD) - 1;
    for (const char* one : {"01", "02", "03", "04", "26", "28"}) {
        if (strcmp(trouble, one) == 0) {
            return call.answer(20.0f);
        }
    }
    return strcmp(trouble, "10") == 0 ? call.answer(60.0f) : PCE_CALL_RUN;
});

/** A match pays by Mario's own rank after it, and nothing for its condition. */
OnCall s_Match(PCE_ORIGINAL_GLITZ_PAY, "field::GetFloatParameter", [](const Call& call) {
    if (!call.isBy("fight_money")) {
        return PCE_CALL_RUN;
    }
    const char* const name = call.getText(0);
    const s32 which = call.get<s32>(1);
    if (strcmp(name, "TOU_REWARD_LOSE") == 0 || strncmp(name, "TOU_REWARD_PRINCEMUSH", 21) == 0) {
        return PCE_CALL_RUN;
    }
    if (which == 2 || which == 4) {
        return call.answer(0.0f);  // the condition's part
    }
    const s32 rank = tou_main::GetPlayerRank();
    const f32 half = static_cast<f32>(21 - rank) / 2.0f;
    return call.answer(rank <= 0 ? 20.0f : floorf((rank > 10 ? 2.0f : 5.0f) + half + 0.99f));
});

// --- The lottery: Power Plus is the first prize, and Lucky Day the second ---

OnCall s_Lottery(PCE_ORIGINAL_LOTTERY, "npc::GetHandle", [](const Call& call) {
    const char GIFTS[] = "gor_03::giftList";
    if (!call.isBy("gurume_talk_start")) {
        return PCE_CALL_RUN;
    }
    auto* const gifts = reinterpret_cast<CScriptArray*>(call.findNumber(GIFTS));
    if (gifts != nullptr && gifts->GetSize() == 8) {
        auto* const second = static_cast<as::string*>(gifts->At(5));
        auto* const first = static_cast<as::string*>(gifts->At(7));
        if (strcmp(second->c_str(), "ITEM_BADGE_POWER_PLUS") == 0) {
            const as::string other = *second;
            *second = *first;
            *first = other;
        }
    }
    return PCE_CALL_RUN;
});

// --- Mystery: thirteen things, all as likely ---

const char* const MYSTERIES[] = {
    "ITEM_USE_KINOKO",         "ITEM_USE_HONEY_SYRUP",    "ITEM_USE_ROYAL_JELLY",    "ITEM_USE_BIRIBIRI_KINOKO", "ITEM_USE_TEKI_YOKEERU",
    "ITEM_USE_JIWAJIWA_KINOKO", "ITEM_USE_JIWAJIWA_SYRUP", "ITEM_USE_ULTRA_KINOKO",   "ITEM_USE_SINABITA_KINOKO", "ITEM_USE_KAMINARI_DOKKAN",
    "ITEM_USE_FIRE_FLOWER",    "ITEM_USE_KIRAKIRA_OTOSHI", "ITEM_USE_STOP_WATCH",
};

/** The script's own list has room for seven: each time it gets seven of the thirteen, and one of those as the prize. */
struct MysteryRow {
    as::string* item;
    as::string own;
};
std::vector<MysteryRow> s_Mystery;

/** A battle that ended in the middle took its script along. */
pce::features::EachFrame s_MysteryFrame([] {
    if (!s_Mystery.empty() && !fld::g_IsInBattle) {
        s_Mystery.clear();
    }
});

OnCall s_MysteryDraw(PCE_ORIGINAL_MYSTERY, "util::Randi", [](const Call& call) {
    if (!call.isBy("_naniga_okorukana_check") || !s_Mystery.empty()) {
        return PCE_CALL_RUN;  // (the second draw is where the roulette begins)
    }
    const char* const LISTS[] = {"s_item_table1_10", "s_item_table11_"};
    auto* const list = reinterpret_cast<CScriptArray*>(call.findNumber(LISTS[pouch::g_PouchData->level <= 10 ? 0 : 1]));
    if (list == nullptr || list->GetSize() == 0 || list->GetSize() > std::size(MYSTERIES)) {
        return PCE_CALL_RUN;
    }
    std::vector<const char*> items(std::begin(MYSTERIES), std::end(MYSTERIES));
    for (size_t i = items.size(); i > 1; i--) {
        std::swap(items[i - 1], items[static_cast<size_t>(math::Randi(static_cast<s32>(i) - 1))]);
    }
    for (asUINT i = 0; i < list->GetSize(); i++) {
        asIScriptObject* const row = *static_cast<asIScriptObject**>(list->At(i));
        auto* const item = static_cast<as::string*>(row->GetAddressOfProperty(0));
        s_Mystery.push_back({item, *item});
        *item = as::string(items[i]);
    }
    return call.answer(0);  // the first of them
});
/** The list is the game's again once the prize is on its way. */
OnCall s_MysteryDone(PCE_ORIGINAL_MYSTERY, "btl::item::Entry", [](const Call& call) {
    if (call.isBy("_naniga_okorukana_check")) {
        for (MysteryRow& row : s_Mystery) {
            *row.item = row.own;
        }
        s_Mystery.clear();
    }
    return PCE_CALL_RUN;
});

}  // namespace

/** For the tests: the goods of a shop. */
void pce_SayShop(const char* name) {
    const wld::fld::data::UIShopData* const rows = FindShop(name);
    for (s32 i = 0; rows != nullptr && i < wld::fld::data::GetShopItemCount(name); i++) {
        fprintf(stderr, "[rule] %s %d %s %d\n", name, i, rows[i].item, rows[i].price);
    }
}
