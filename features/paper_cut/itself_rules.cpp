// Paper Cut's "Remake rules" in the remake itself: this game plays by them. Its rows aren't shown here; the choice is the other
// way round, "Play it like the original" (original_rules.cpp). Here are the rules of the battle's numbers, of sleep and
// defence, and of the purse; the others are in original_*.cpp.
//
// The numbers are those that Paper Cut's own rows name ("was 5"), or that its GameCube half plays by with a rule off.
#include "encore/gamecube_rules.h"
#include "encore/original_rules.h"

#include <string.h>

#include <algorithm>
#include <iterator>

#include "framework/kit.h"
#include "port/labs.h"
#include "port/settings.h"
#include "port/rules.h"
#include "pouch/pouch.h"
#include "wld/btl/data/unit_data.h"
#include "wld/btl/unit/btlunit.h"
#include "wld/btl/unit/parts.h"
#include "wld/res/res.h"

namespace {

using namespace wld::btl;

/** None of them is a row here. */
int IsRuleHere(const char*) { return 0; }

int GetDefault(const char* key, int value) {
    const int BAG_OF_15 = 2;  // "Bag size" (bigger_bag.cpp)
    // Minus opens the menu here, and Paper Cut's page is in it. The left stick pressed in is free, and L isn't.
    const int NO_BUTTON = -1, LEFT_STICK = 7;  // (SDL's numbers: settings/bind_actions.h)
    if (strcmp(key, "bind_settings_pad") == 0) {
        return NO_BUTTON;
    }
    if (strcmp(key, "bind_spin_dash_pad") == 0) {
        return LEFT_STICK;
    }
    if (strcmp(key, "remake_vivian_lines") == 0) {
        return 1;  // (this game's own lines, where Paper Cut's own are the GameCube game's)
    }
    if (strcmp(key, "side_bar_counters") == 0) {
        return 0;  // (whole game in Paper Cut: here the picture is as it always was until the player asks for more)
    }
    return strcmp(key, "bigger_bag") == 0 ? BAG_OF_15 : value;
}

/** Before every other global object, as the settings are declared and the rows are made by such objects. */
__attribute__((constructor(200))) void Announce() {
    gPortRemakeRuleHere = IsRuleHere;
    gPortSettingDefault = GetDefault;
}

// ---------------------------------------------------------------------------------------------------------------------
// The battle's named numbers
// ---------------------------------------------------------------------------------------------------------------------

/** One of the numbers, and what it is by the original's rule. */
struct Number {
    pce_OriginalRule rule;
    const char* name;
    f32 gamecube;
    data::ParamData* found = nullptr;
    f32 own = 0.0f;  // the game's
};

Number s_Numbers[] = {
    // An arrow of Power Lift counts a fifth of a point and not a quarter.
    {PCE_ORIGINAL_POWER_LIFT, "SAC_MUKI_POWER_UP_VALUE", 0.2f},
    {PCE_ORIGINAL_POWER_LIFT, "SAC_MUKI_DEFENSE_UP_VALUE", 0.2f},
    {PCE_ORIGINAL_SWEET_TREAT, "SAC_GENKIGENKI_POISON_KINOKO_NUM", 3.0f},
    // The battles run away from in a row that count.
    {PCE_ORIGINAL_RUN_STREAK, "ESCAPE_RATE_HALF_MAX_COUNT", 0.0f},
    // The chances of a mercy for a Mario with few HP, or who sleeps or is ill.
    {PCE_ORIGINAL_MERCY, "ADJUST_HP1_THROW_HEART", 0.0f},
    {PCE_ORIGINAL_MERCY, "ADJUST_HP2_THROW_HEART", 0.0f},
    {PCE_ORIGINAL_MERCY, "ADJUST_HP1_THROW_CANCEL", 0.0f},
    {PCE_ORIGINAL_MERCY, "ADJUST_HP2_THROW_CANCEL", 0.0f},
    {PCE_ORIGINAL_MERCY, "ADJUST_HP1_NOZZLE_CANCEL", 0.0f},
    {PCE_ORIGINAL_MERCY, "ADJUST_HP2_NOZZLE_CANCEL", 0.0f},
    {PCE_ORIGINAL_MERCY, "ADJUST_HP1_STAGE_DESTROY_CANCEL", 0.0f},
    {PCE_ORIGINAL_MERCY, "ADJUST_HP2_STAGE_DESTROY_CANCEL", 0.0f},
    {PCE_ORIGINAL_MERCY, "ADJUST_HP1_FALL_COIN", 0.0f},
    {PCE_ORIGINAL_MERCY, "ADJUST_HP2_FALL_COIN", 0.0f},
    {PCE_ORIGINAL_MERCY, "ADJUST_SLEEP_STATUS_FALL_FORK", 0.0f},
    {PCE_ORIGINAL_MERCY, "ADJUST_BAD_STATUS_FALL_WATER", 0.0f},
    // How often the audience throws: never, one, two or three things.
    {PCE_ORIGINAL_GIFTS, "THROW_ITEM_0_THROW_RATE", 80.0f},
    {PCE_ORIGINAL_GIFTS, "THROW_ITEM_1_THROW_RATE", 10.0f},
    {PCE_ORIGINAL_GIFTS, "THROW_ITEM_2_THROW_RATE", 5.0f},
    {PCE_ORIGINAL_GIFTS, "THROW_ITEM_3_THROW_RATE", 5.0f},
    // Star Power: what a command and a stylish move count for, few HP ("PINCH" is the Danger of the texts), and a BINGO.
    {PCE_ORIGINAL_BALANCE, "AP_BASE_POINT_APPEAL", 25.0f},
    {PCE_ORIGINAL_BALANCE, "AP_RATE_AC_SUCCESS", 1.0f},
    {PCE_ORIGINAL_BALANCE, "AP_RATE_ACROBAT_SUCCESS", 1.0f},
    {PCE_ORIGINAL_BALANCE, "AP_RATE_AC_ACROBAT_SUCCESS", 2.0f},
    {PCE_ORIGINAL_BALANCE, "AP_RATE_MARIO_PINCH", 2.0f},
    {PCE_ORIGINAL_BALANCE, "AP_RATE_MARIO_DANGER", 3.0f},
    {PCE_ORIGINAL_BALANCE, "AP_RATE_PARTY_PINCH", 1.5f},
    {PCE_ORIGINAL_BALANCE, "AP_RATE_PARTY_DANGER", 2.0f},
    {PCE_ORIGINAL_BALANCE, "BINGO_SLOT_BREAK_AP_RATE_KINOKO", 2.0f},
    {PCE_ORIGINAL_BALANCE, "BINGO_SLOT_BREAK_AP_RATE_FLOWER", 2.0f},
    {PCE_ORIGINAL_BALANCE, "BINGO_SLOT_BREAK_AP_RATE_STAR", 2.0f},
    {PCE_ORIGINAL_BALANCE, "BINGO_SLOT_BREAK_AP_RATE_SHINE", 3.0f},
};

/** Puts the chosen numbers into the game's table, which its code and its scripts read alike. */
void SetNumbers() {
    if (data::g_ParamDataRes.get() == nullptr || data::g_ParamDataRes.getAs<wld::res::ResElf>()->m_File == nullptr) {
        for (Number& number : s_Numbers) {
            number.found = nullptr;
        }
        return;
    }
    for (Number& number : s_Numbers) {
        data::ParamData* now = data::GetParamData(number.name, 0);
        if (now == nullptr) {
            continue;
        }
        if (now != number.found) {  // the table was loaded anew
            number.found = now;
            number.own = now->m_Value;
        }
        const f32 wanted = pce_IsOriginal(number.rule) ? number.gamecube : number.own;
        if (now->m_Value != wanted) {
            now->m_Value = wanted;
        }
    }
}

// ---------------------------------------------------------------------------------------------------------------------
// The purse
// ---------------------------------------------------------------------------------------------------------------------

/** With the GameCube's purse no coin beyond 999 is kept. Coins that Mario has already stay his. */
void LimitCoins() {
    const s16 MOST = 999, AT_ONCE = 100;  // more in one step are no coins he got: another file was loaded
    static s16 s_Last = -1;
    if (!pce::features::IsInGame() || pouch::g_PouchData == nullptr) {
        s_Last = -1;
        return;
    }
    s16& coins = pouch::g_PouchData->coin;
    if (s_Last >= 0 && coins > MOST && coins > s_Last && coins - s_Last <= AT_ONCE && pce_IsOriginal(PCE_ORIGINAL_PURSE)) {
        coins = std::max(s_Last, MOST);
    }
    s_Last = coins;
}

pce::features::EachFrame s_Frame([] {
    static bool s_IsShown = false;
    if (!s_IsShown) {
        s_IsShown = true;
        portSettingsSetShown("remake_rules", [] { return 0; });
    }
    SetNumbers();
    LimitCoins();
});

}  // namespace

s32 pce_PickSleepTurns(const char* itemId, s32 turns) {
    const s32 GAMECUBE = 5;
    const bool isSheep = turns > 0 && itemId != nullptr && strcmp(itemId, "ITEM_USE_NEMURE_YOIKOYO") == 0;
    return isSheep && pce_IsOriginal(PCE_ORIGINAL_SLEEPY_SHEEP) ? GAMECUBE : turns;
}

s32 pce_PickWakeRate(s32 rate) {
    const s32 GAMECUBE = 50;  // whoever hits, and however hard
    const bool isOriginal = pce_IsOriginal(PCE_ORIGINAL_SLEEP);
    portRuleTrace("original_sleep", isOriginal, "a hit wakes %d times in 100", isOriginal ? GAMECUBE : rate);
    return isOriginal ? GAMECUBE : rate;
}

bool pce_IsArenaHeadClear() {
    const bool isOriginal = pce_IsOriginal(PCE_ORIGINAL_CONFUSION);
    portRuleTrace("original_confusion", isOriginal, "confusion in a Glitz Pit match: %s", isOriginal ? "it may take hold" : "never of Mario's side");
    return !isOriginal;
}

s32 pce_PickBlastDefence(const unit::BTLUNIT* target, s32 attribute) {
    static const char* const BUZZIES[] = {"UNITKIND_ENEMY_MET", "UNITKIND_ENEMY_TOGEMET", "UNITKIND_ENEMY_PATAMET",
                                          "UNITKIND_ENEMY_PATATOGEMET", "UNITKIND_ENEMY_CRIMSON_TOGEMET"};
    if (attribute != unit::DEFENCE_ATTR_IMMUNE || !pce_IsOriginal(PCE_ORIGINAL_BUZZIES)) {
        return attribute;
    }
    const bool isBuzzy = std::any_of(std::begin(BUZZIES), std::end(BUZZIES), [&](const char* kind) { return target->m_Kind == kind; });
    return isBuzzy ? static_cast<s32>(unit::DEFENCE_ATTR_NONE) : attribute;
}

u32 pce_PickPiercing(const unit::BTLUNIT* attacker, u32 flags) {
    const bool isStage = attacker != nullptr && attacker->m_Kind == "UNITKIND_NPC_SYSTEM";
    if (!isStage || (flags & data::WEAPON_SPECIAL_FLAG_PIERCE_DEFENCE) == 0) {
        return flags;
    }
    const bool isOriginal = pce_IsOriginal(PCE_ORIGINAL_HAZARDS);
    portRuleTrace("original_hazards", isOriginal, "the stage hits, defense %s", isOriginal ? "helps" : "doesn't help");
    return isOriginal ? flags & ~data::WEAPON_SPECIAL_FLAG_PIERCE_DEFENCE : flags;
}

bool pce_HealsEveryPartner() { return !pce_IsOriginal(PCE_ORIGINAL_LEVEL_HEAL); }

bool pce_KeepsMerleeExp() { return pce_IsOriginal(PCE_ORIGINAL_MERLEE); }
