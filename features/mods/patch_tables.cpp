// The tables of the game that a mod's patches can change, with the names their fields have there.
#include <stddef.h>

#include <type_traits>

#include "../paper_cut/world_numbers.h"
#include "patches.h"
#include "wld/btl/data/unit_data.h"
#include "wld/btl/unit/unit_fix_data.h"
#include "wld/fld/data/ui_data.h"
#include "wld/fld/item/data.h"

namespace port_evt {
bool constantValue(const std::string& name, long long& value);  // features/paper_cut/game_words.cpp
}

namespace pce {
namespace mods {
namespace {

template <class T>
PatchField Make(const char* name, size_t offset, const char* other) {
    typedef typename std::remove_all_extents<T>::type Plain;
    if constexpr (std::is_same<Plain, math::Vec3>::value) {
        return {name, other, static_cast<u32>(offset), sizeof(f32), 3, PATCH_REAL};
    } else {
        const PatchKind kind = std::is_pointer<Plain>::value          ? PATCH_TEXT
                               : std::is_floating_point<Plain>::value ? PATCH_REAL
                               : std::is_signed<Plain>::value         ? PATCH_SIGNED
                                                                      : PATCH_WHOLE;
        return {name, other, static_cast<u32>(offset), static_cast<u32>(sizeof(Plain)), static_cast<int>(sizeof(T) / sizeof(Plain)), kind};
    }
}
#define FIELD(TYPE, member, name) Make<decltype(TYPE::member)>(name, offsetof(TYPE, member), nullptr)
#define FIELD_AS(TYPE, member, name, other) Make<decltype(TYPE::member)>(name, offsetof(TYPE, member), other)

/** The rows of the unit files for what a kind resists. */
struct ResistRow {
    const char* name;
    s32 values[wld::btl::data::REGIST_NUM];
};
static_assert(sizeof(ResistRow) == 0x60, "as in data.cpp");
PatchField Resist(const char* name, int index) {
    return {name, nullptr, static_cast<u32>(offsetof(ResistRow, values) + static_cast<size_t>(index) * sizeof(s32)), sizeof(s32), 1, PATCH_SIGNED};
}

struct DefenceRow {
    const char* name;
    s32 values[wld::btl::unit::DEFENCE_MAX];
    s32 rest;
};
static_assert(sizeof(DefenceRow) == 0x20, "as in data.cpp");

std::vector<PatchTable> MakeTables() {
    using namespace wld::btl::data;
    using wld::fld::data::ItemData;
    using wld::fld::data::UIShopData;
    std::vector<PatchTable> tables;
    tables.push_back({"items", "itemDataTable", "data_character_item.elf", "_ZN3wld3fld4data6s_DataE", PATCH_ROWS, sizeof(ItemData), {0}, -1, nullptr, {
        FIELD_AS(ItemData, labelName, "name", nullptr),
        FIELD_AS(ItemData, contentsLabel, "description", nullptr),
        FIELD_AS(ItemData, monosiriLabel, "menu_description", nullptr),
        FIELD_AS(ItemData, price, "price", "buy_price"),
        FIELD_AS(ItemData, bargainPrice, "badge_shop_price", "discount_price"),
        FIELD_AS(ItemData, starPiecePrice, "star_piece_price", "star_piece_price"),
        FIELD(ItemData, kindOrder, "sort"),
        FIELD_AS(ItemData, needBp, "bp", "bp_cost"),
        FIELD_AS(ItemData, hpGain, "hp", "hp_restored"),
        FIELD_AS(ItemData, fpGain, "fp", "fp_restored"),
        FIELD(ItemData, spGain, "sp"),
        FIELD(ItemData, statField, "in_field"),
        FIELD(ItemData, statBattle, "in_battle"),
        FIELD(ItemData, consumable, "used_up"),
        FIELD(ItemData, icon, "icon"),
        FIELD(ItemData, model, "model"),
        FIELD(ItemData, weapon, "attack"),
        FIELD(ItemData, getSE, "get_sound"),
        FIELD(ItemData, useSE, "use_sound"),
    }});
    tables.push_back({"units", nullptr, "data_BattleUnit_", "_ZN3wld3btl4data10s_unitDataE", PATCH_ROWS, sizeof(UNITDATA),
                      {offsetof(UNITDATA, m_ScriptName), offsetof(UNITDATA, m_Name), offsetof(UNITDATA, m_UnitName)}, -1, nullptr, {
        FIELD_AS(UNITDATA, m_MaxHp, "hp", "maxHp"),
        FIELD_AS(UNITDATA, m_MaxFp, "fp", "maxFp"),
        FIELD(UNITDATA, m_DangerHp, "danger_hp"),
        FIELD(UNITDATA, m_PinchHp, "peril_hp"),
        FIELD(UNITDATA, m_Level, "level"),
        FIELD(UNITDATA, m_FirstStrikeLevel, "first_strike_level"),
        FIELD(UNITDATA, m_Exp, "star_points"),
        FIELD(UNITDATA, m_CoinBase, "coins"),
        FIELD(UNITDATA, m_CoinRolls, "extra_coins"),
        FIELD(UNITDATA, m_CoinRate, "extra_coin_chance"),
        FIELD(UNITDATA, m_EscapeRate, "escape_chance"),
        FIELD(UNITDATA, m_TurnOrder, "turn_order"),
        FIELD(UNITDATA, m_TurnOrderVariance, "turn_order_variance"),
        FIELD(UNITDATA, m_BlowRate, "blow_away_chance"),
        FIELD(UNITDATA, m_ItemStealSuccessGaugeWidth, "steal_gauge"),
        FIELD(UNITDATA, m_JumpSound, "jump_sound"),
        FIELD(UNITDATA, m_LandSound, "land_sound"),
        FIELD(UNITDATA, m_DamageSound, "hurt_sound"),
        FIELD(UNITDATA, m_DeadSound, "defeat_sound"),
        FIELD(UNITDATA, m_TalkSound, "talk_sound"),
    }});
    tables.push_back({"defence", nullptr, "data_BattleUnit_", "_ZN3wld3btl4data18s_defencePowerDataE", PATCH_ROWS, sizeof(DefenceRow), {0}, -1, "_DEFENCE", {
        FIELD(DefenceRow, values, "value"),
        {"normal", nullptr, 8, 4, 1, PATCH_SIGNED}, {"fire", nullptr, 12, 4, 1, PATCH_SIGNED}, {"ice", nullptr, 16, 4, 1, PATCH_SIGNED},
        {"explosion", nullptr, 20, 4, 1, PATCH_SIGNED}, {"electric", nullptr, 24, 4, 1, PATCH_SIGNED},
    }});
    tables.push_back({"weakness", nullptr, "data_BattleUnit_", "_ZN3wld3btl4data17s_defenceAttrDataE", PATCH_ROWS, sizeof(DefenceRow), {0}, -1, "_DEFENCE_ATTR", {
        FIELD(DefenceRow, values, "value"),
        {"normal", nullptr, 8, 4, 1, PATCH_SIGNED}, {"fire", nullptr, 12, 4, 1, PATCH_SIGNED}, {"ice", nullptr, 16, 4, 1, PATCH_SIGNED},
        {"explosion", nullptr, 20, 4, 1, PATCH_SIGNED}, {"electric", nullptr, 24, 4, 1, PATCH_SIGNED},
    }});
    tables.push_back({"status", nullptr, "data_BattleUnit_", "_ZN3wld3btl4data12s_registDataE", PATCH_ROWS, sizeof(ResistRow), {0}, -1, "_REGIST_STATUS", {
        Resist("sleep", REGIST_SLEEP), Resist("stop", REGIST_STAN), Resist("dizzy", REGIST_GURUGURU), Resist("poison", REGIST_POISON),
        Resist("confuse", REGIST_CONFUSION), Resist("electric", REGIST_BIRIBIRI), Resist("burn", REGIST_FIRE), Resist("freeze", REGIST_FREEZE),
        Resist("huge", REGIST_BIG), Resist("tiny", REGIST_SMALL), Resist("attack_up", REGIST_TUYOTUYO), Resist("attack_down", REGIST_YOWAYOWA),
        Resist("defence_up", REGIST_HARD), Resist("defence_down", REGIST_SOFT), Resist("allergic", REGIST_ALLERGY), Resist("fright", REGIST_TERROR),
        Resist("gale", REGIST_BLOW), Resist("fast", REGIST_QUICK), Resist("slow", REGIST_SLOW), Resist("dodgy", REGIST_DODGE),
        Resist("invisible", REGIST_TRANS), Resist("ko", REGIST_DEAD),
    }});
    tables.push_back({"attacks", nullptr, "data_battle_weapon_", "_ZN3wld3btl4data12s_weaponDataE", PATCH_ROWS, sizeof(WEAPON), {0}, -1, nullptr, {
        FIELD_AS(WEAPON, m_RawPower, "power", "damage_function_params"),
        FIELD_AS(WEAPON, m_FPRawPower, "fp_damage", nullptr),
        FIELD(WEAPON, m_Accuracy, "accuracy"),
        FIELD(WEAPON, m_ItemValue, "cost"),
        FIELD(WEAPON, m_SpCost, "sp_cost"),
        FIELD(WEAPON, m_Element, "element"),
        FIELD(WEAPON, m_DamagePattern, "damage_pattern"),
        FIELD(WEAPON, m_CounterAllowed, "superguard"),
        FIELD(WEAPON, m_TargetFlags, "target_flags"),
        FIELD(WEAPON, m_AttackFlags, "attack_flags"),
        FIELD(WEAPON, m_SpecialFlags, "special_flags"),
        FIELD(WEAPON, m_CounterResistFlags, "counter_flags"),
        FIELD(WEAPON, m_ChoiceFlags, "choice_flags"),
        FIELD(WEAPON, m_ActionLv, "command_level"),
        FIELD(WEAPON, m_AcSuccessRate, "command_audience"),
        FIELD(WEAPON, m_AcrobatRate, "stylish_audience"),
        FIELD(WEAPON, m_BingoRate, "bingo_chance"),
        FIELD(WEAPON, m_SleepRate, "sleep_chance"), FIELD(WEAPON, m_SleepTurn, "sleep_turns"),
        FIELD(WEAPON, m_StopRate, "stop_chance"), FIELD(WEAPON, m_StopTurn, "stop_turns"),
        FIELD(WEAPON, m_GuruguruRate, "dizzy_chance"), FIELD(WEAPON, m_GuruguruTurn, "dizzy_turns"),
        FIELD(WEAPON, m_PoisonRate, "poison_chance"), FIELD(WEAPON, m_PoisonTurnMin, "poison_turns_least"),
        FIELD(WEAPON, m_PoisonTurn, "poison_turns"), FIELD(WEAPON, m_PoisonStrength, "poison_strength"),
        FIELD(WEAPON, m_KonranRate, "confuse_chance"), FIELD(WEAPON, m_KonranTurn, "confuse_turns"),
        FIELD(WEAPON, m_BiribiriRate, "electric_chance"), FIELD(WEAPON, m_BiribiriTurn, "electric_turns"),
        FIELD(WEAPON, m_YokeyokeRate, "dodgy_chance"), FIELD(WEAPON, m_YokeyokeTurn, "dodgy_turns"),
        FIELD(WEAPON, m_FireRate, "burn_chance"), FIELD(WEAPON, m_FireTurn, "burn_turns"),
        FIELD(WEAPON, m_FreezeRate, "freeze_chance"), FIELD(WEAPON, m_FreezeTurn, "freeze_turns"),
        FIELD(WEAPON, m_SizeChangeRate, "size_chance"), FIELD(WEAPON, m_SizeChangeTurn, "size_turns"), FIELD(WEAPON, m_SizeChangeStrength, "size_strength"),
        FIELD(WEAPON, m_AttackChangeRate, "attack_chance"), FIELD(WEAPON, m_AttackChangeTurn, "attack_turns"), FIELD(WEAPON, m_AttackChangeStrength, "attack_strength"),
        FIELD(WEAPON, m_DefenceChangeRate, "defence_chance"), FIELD(WEAPON, m_DefenceChangeTurn, "defence_turns"), FIELD(WEAPON, m_DefenceChangeStrength, "defence_strength"),
        FIELD(WEAPON, m_AllergyRate, "allergic_chance"), FIELD(WEAPON, m_AllergyTurn, "allergic_turns"),
        FIELD(WEAPON, m_KillRate, "ko_chance"), FIELD(WEAPON, m_ChargeTurn, "charge_turns"),
        FIELD(WEAPON, m_QuickRate, "fast_chance"), FIELD(WEAPON, m_QuickTurn, "fast_turns"),
        FIELD(WEAPON, m_SlowRate, "slow_chance"), FIELD(WEAPON, m_SlowTurn, "slow_turns"),
        FIELD(WEAPON, m_BikkuriRate, "fright_chance"), FIELD(WEAPON, m_BlowRate, "gale_chance"),
        FIELD(WEAPON, m_CounterTurn, "payback_turns"), FIELD(WEAPON, m_BombCounterTurn, "hold_fast_turns"),
        FIELD(WEAPON, m_TransRate, "invisible_chance"), FIELD(WEAPON, m_TransTurn, "invisible_turns"),
        FIELD(WEAPON, m_RegenerationHpTurn, "hp_regen_turns"), FIELD(WEAPON, m_RegenerationHpStrength, "hp_regen_strength"),
        FIELD(WEAPON, m_RegenerationFpTurn, "fp_regen_turns"), FIELD(WEAPON, m_RegenerationFpStrength, "fp_regen_strength"),
        FIELD(WEAPON, m_WakeupRate, "wake_chance"),
        FIELD(WEAPON, m_MsgName, "name"), FIELD(WEAPON, m_MsgExplain, "description"), FIELD(WEAPON, m_Icon, "icon"),
    }});
    tables.push_back({"shops", nullptr, "data_ui.elf", "_ZN3wld3fld4data12s_UIShopDataE", PATCH_GROUPS, sizeof(UIShopData), {0}, offsetof(UIShopData, item), nullptr, {
        FIELD(UIShopData, item, "item"),
        FIELD(UIShopData, price, "price"),
        FIELD(UIShopData, soldOut, "sold_out"),
    }});
    tables.push_back({"commands", nullptr, "data_battle_weaponac_", "_ZN3wld3btl4data6s_dataE", PATCH_ROWS, sizeof(WeaponAC), {0}, -1, nullptr, {
        FIELD(WeaponAC, m_Params, "value"),  // eight for each level: 8 is the first of level 1
        FIELD(WeaponAC, m_GaugeParams, "gauge"),
    }});
    tables.push_back({"drops", nullptr, "data_ItemList.elf", "_ZN3wld3btl4data6s_DataE", PATCH_LISTS, sizeof(BtlUnitItemList), {0}, -1, nullptr, {
        FIELD(BtlUnitItemList, itemName, "item"),
        FIELD(BtlUnitItemList, weight, "held_weight"),
        FIELD(BtlUnitItemList, dropWeight, "drop_weight"),
    }});
    tables.push_back({"battles", nullptr, "data_BattleDispos.elf", "_ZN3wld3btl4data", PATCH_SYMBOLS, sizeof(ENTRYUNIT), {0}, -1, nullptr, {
        FIELD(ENTRYUNIT, m_Name, "unit"),
        FIELD(ENTRYUNIT, m_Position, "position"),
        FIELD(ENTRYUNIT, m_UnitWork, "work"),
    }});
    return tables;
}

}  // namespace

const std::vector<PatchTable>& GetPatchTables() {
    static const auto* const s_Tables = new std::vector<PatchTable>(MakeTables());
    return *s_Tables;
}

std::string FromGameCubeName(const std::string& name) {
    long long number = 0;
    if (!port_evt::constantValue(name, number)) {
        return std::string();
    }
    const char* const own = name.compare(0, 5, "ITEM_") == 0  ? paper_cut::FindItem(static_cast<int>(number))
                            : name.compare(0, 5, "GSWF_") == 0 ? paper_cut::FindFlag(static_cast<int>(number))
                            : name.compare(0, 4, "GSW_") == 0  ? paper_cut::FindWord(static_cast<int>(number))
                                                               : nullptr;
    return own != nullptr ? own : "";
}

}  // namespace mods
}  // namespace pce
