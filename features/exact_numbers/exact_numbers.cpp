// The numbers of the item, badge or move whose description is open, in the game's help window after the description's own words; in
// battle, whose help window is another, over it. The numbers are read from the items, the weapons and the parameters that the battles
// work with.
#include <string.h>

#include <algorithm>
#include <functional>
#include <map>
#include <vector>

#include "encore/gamecube_rules.h"
#include "framework/package.h"
#include "game_ui/game_ui.h"
#include "hud/hud.h"
#include "msg/manager.h"
#include "msg/pm2.h"
#include "paper_cut/comfort_setting.h"
#include "port/discover.h"
#include "text_size/text_size.h"
#include "wld/btl/ac.h"
#include "wld/btl/battle.h"
#include "wld/btl/data/unit_data.h"
#include "wld/btl/seq/constants.h"
#include "wld/btl/ui/ui.h"
#include "wld/fld/data/item_data.h"

static const pce::paper_cut::Setting s_OnSetting("exact_numbers");

using namespace pce::hud;
using wld::btl::data::WEAPON;
using wld::fld::data::ItemData;

namespace {

typedef std::vector<std::u16string> Parts;

std::u16string Say(const char* what) { return GetText((std::string("EXACT_NUMBERS_") + what).c_str()); }
std::u16string Say(const char* what, const std::vector<std::u16string>& values) {
    return GetText((std::string("EXACT_NUMBERS_") + what).c_str(), values);
}
std::u16string Signed(s32 number) { return (number > 0 ? u"+" : u"") + ToText(number); }

s32 GetParam(const char* name) {
    const auto* param = wld::btl::data::GetParamData(name, 0);
    return param != nullptr ? static_cast<s32>(param->m_Value) : 0;
}

// ---------------------------------------------------------------------------------------------------------------------
// Badges
// ---------------------------------------------------------------------------------------------------------------------

/** What one badge does (BattleCalculateDamage and the like); the partner's badges have the same names with "_P". */
Parts GetBadgeParts(std::string id) {
    if (id.size() > 2 && id.compare(id.size() - 2, 2, "_P") == 0) {
        id.resize(id.size() - 2);
    }
    static const std::map<std::string, std::function<Parts()>> BADGES = {
        {"ITEM_BADGE_POWER_PLUS", [] { return Parts{Say("ATTACK", {u"+1"})}; }},
        {"ITEM_BADGE_MOROHA_NO_YAIBA", [] { return Parts{Say("ATTACK", {u"+1"}), Say("DEFENSE", {u"-1"})}; }},
        {"ITEM_BADGE_NAMAKURA_YAIBA", [] { return Parts{Say("ATTACK", {u"-1"}), Say("DEFENSE", {u"+1"})}; }},
        {"ITEM_BADGE_ITI_KA_BATI_KA", [] { return Parts{Say("ATTACK_ON_COMMAND", {u"+1"})}; }},
        {"ITEM_BADGE_JUMP_ONLY", [] { return Parts{Say("JUMPS", {u"+1"})}; }},
        {"ITEM_BADGE_HAMMER_ONLY", [] { return Parts{Say("HAMMER", {u"+1"})}; }},
        {"ITEM_BADGE_BOUGYO_PLUS", [] { return Parts{Say("DEFENSE", {u"+1"})}; }},
        {"ITEM_BADGE_NICE_DE_BOUGYO", [] { return Parts{Say("DEFENSE_ON_GUARD", {u"+1"})}; }},
        {"ITEM_BADGE_HEART_FUERU", [] { return Parts{Say("MAX_HP", {Signed(GetParam("HEART_FUERU_VALUE"))})}; }},
        {"ITEM_BADGE_FLOWER_FUERU", [] { return Parts{Say("MAX_FP", {Signed(GetParam("FLOWER_FUERU_VALUE"))})}; }},
        {"ITEM_BADGE_FLOWER_SETUYAKU", [] { return Parts{Say("FP_COST", {u"-1"})}; }},
        {"ITEM_BADGE_2BAI_DAMAGE", [] { return Parts{Say("DAMAGE_TIMES", {u"2"})}; }},
        {"ITEM_BADGE_PINCH_DE_MAMORU", [] { return Parts{Say("IN_DANGER", {Say("DAMAGE_PART", {u"2"})})}; }},
        {"ITEM_BADGE_PINCH_DE_GANBARU", [] { return Parts{Say("IN_DANGER", {Say("ATTACK", {Signed(GetParam("PINCH_POWER"))})})}; }},
        {"ITEM_BADGE_KIKEN_DE_POWER", [] { return Parts{Say("IN_PERIL", {Say("ATTACK", {Signed(GetParam("KIKEN_POWER"))})})}; }},
        {"ITEM_BADGE_PINCH_DE_LUCKY", [] { return Parts{Say("IN_DANGER", {Say("DODGE", {ToText(GetParam("AVOID_RATE_PINCH_LUCKY"))})})}; }},
        {"ITEM_BADGE_TAMA_NI_LUCKY", [] { return Parts{Say("DODGE", {ToText(GetParam("AVOID_RATE_TAMANI_LUCKY"))})}; }},
        {"ITEM_BADGE_KEKKOU_LUCKY", [] { return Parts{Say("DODGE", {ToText(GetParam("AVOID_RATE_KEKKOU_LUCKY"))})}; }},
        // The battle's own number falls to 30 while HP (or FP) is full.
        {"ITEM_BADGE_HAPPY_HEART", [] { return Parts{Say("HP_A_TURN_CHANCE", {u"33"})}; }},
        {"ITEM_BADGE_HAPPY_FLOWER", [] { return Parts{Say("FP_A_TURN_CHANCE", {u"33"})}; }},
        {"ITEM_BADGE_DAMAGE_FLOWER", [] { return Parts{Say("FP_WHEN_HIT", {ToText(GetParam("DAMAGE_FLOWER_EXEC_RATE"))})}; }},
        {"ITEM_BADGE_HEART_SUITORU", [] { return Parts{Say("HP_BACK"), Say("ATTACK", {u"-1"})}; }},
        {"ITEM_BADGE_FLOWER_SUITORU", [] { return Parts{Say("FP_BACK"), Say("ATTACK", {u"-1"})}; }},
        {"ITEM_BADGE_ICENO_CHIKARA", [] {
             return Parts{Say("FIRE_DAMAGE", {u"-1"}), Say("ATTACK_ON_FIERY", {Signed(GetParam("ICEBADGE_POWER_VALUE"))})};
         }},
    };
    const auto found = BADGES.find(id);
    if (found == BADGES.end()) {
        return {};
    }
    Parts parts = found->second();
    parts.push_back(Say("STACKS"));
    return parts;
}

// ---------------------------------------------------------------------------------------------------------------------
// Weapons: what an item, a badge's move or a partner's move does
// ---------------------------------------------------------------------------------------------------------------------

void AddStatus(Parts* parts, const std::u16string& name, s32 chance, s32 turns) {
    if (chance <= 0) {
        return;
    }
    const std::u16string rate = ToText(chance);
    if (turns > 0) {
        parts->push_back(chance < 100 ? Say("TURNS_CHANCE", {name, ToText(turns), rate}) : Say("TURNS", {name, ToText(turns)}));
    } else {
        parts->push_back(chance < 100 ? Say("CHANCE", {name, rate}) : name);
    }
}

Parts GetStatusParts(const WEAPON* w) {
    Parts parts;
    const struct {
        const char* name;
        s32 chance, turns;
    } STATUSES[] = {
        {"SLEEP", w->m_SleepRate, pce_PickSleepTurns(w->m_ItemId, w->m_SleepTurn)},          {"IMMOBILE", w->m_StopRate, w->m_StopTurn},
        {"DIZZY", w->m_GuruguruRate, w->m_GuruguruTurn},    {"POISON", w->m_PoisonRate, w->m_PoisonTurn},
        {"CONFUSED", w->m_KonranRate, w->m_KonranTurn},     {"ELECTRIC", w->m_BiribiriRate, w->m_BiribiriTurn},
        {"DODGY", w->m_YokeyokeRate, w->m_YokeyokeTurn},    {"BURN", w->m_FireRate, w->m_FireTurn},
        {"FREEZE", w->m_FreezeRate, w->m_FreezeTurn},       {"ALLERGIC", w->m_AllergyRate, w->m_AllergyTurn},
        {"FAST", w->m_QuickRate, w->m_QuickTurn},           {"SLOW", w->m_SlowRate, w->m_SlowTurn},
        {"FRIGHT", w->m_BikkuriRate, 0},                    {"GALE", w->m_BlowRate, 0},
        {"INVISIBLE", w->m_TransRate, w->m_TransTurn},      {"PAYBACK", w->m_CounterTurn > 0 ? 100 : 0, w->m_CounterTurn},
        {"HOLD_FAST", w->m_BombCounterTurn > 0 ? 100 : 0, w->m_BombCounterTurn}, {"KO", w->m_KillRate, 0},
    };
    for (const auto& status : STATUSES) {
        AddStatus(&parts, Say(status.name), status.chance, status.turns);
    }
    if (w->m_SizeChangeStrength != 0) {
        AddStatus(&parts, Say(w->m_SizeChangeStrength > 0 ? "HUGE" : "TINY"), w->m_SizeChangeRate, w->m_SizeChangeTurn);
    }
    if (w->m_AttackChangeStrength != 0) {
        AddStatus(&parts, Say("ATTACK", {Signed(w->m_AttackChangeStrength)}), w->m_AttackChangeRate, w->m_AttackChangeTurn);
    }
    if (w->m_DefenceChangeStrength != 0) {
        AddStatus(&parts, Say("DEFENSE", {Signed(w->m_DefenceChangeStrength)}), w->m_DefenceChangeRate, w->m_DefenceChangeTurn);
    }
    if (w->m_RegenerationHpStrength > 0) {
        AddStatus(&parts, Say("HP_A_TURN", {Signed(w->m_RegenerationHpStrength)}), w->m_RegenerationHpTurn > 0 ? 100 : 0, w->m_RegenerationHpTurn);
    }
    if (w->m_RegenerationFpStrength > 0) {
        AddStatus(&parts, Say("FP_A_TURN", {Signed(w->m_RegenerationFpStrength)}), w->m_RegenerationFpTurn > 0 ? 100 : 0, w->m_RegenerationFpTurn);
    }
    return parts;
}

Parts GetWeaponParts(const WEAPON* weapon, bool isItem) {
    using namespace wld::btl::data;
    Parts parts;
    if (!isItem && weapon->m_FPRawPower > 0) {
        parts.push_back(Say("USES_FP", {ToText(static_cast<s32>(weapon->m_FPRawPower))}));
    }
    // Only this function takes the power as it is: the others go by Mario's or the partner's level.
    const bool hasDamage = weapon->m_DamageFunction != nullptr && strcmp(weapon->m_DamageFunction, "weaponGetPowerDefault") == 0 &&
                           weapon->m_RawPower[0] > 0;
    if (hasDamage) {
        parts.push_back(Say("DAMAGE", {ToText(static_cast<s32>(weapon->m_RawPower[0]))}));
    }
    const Parts statuses = GetStatusParts(weapon);
    if ((weapon->m_TargetFlags & WEAPON_TARGET_FLAG_SIDE_OTHER) != 0 && (hasDamage || !statuses.empty())) {
        if (weapon->m_TargetFlags & WEAPON_TARGET_FLAG_MULTIPLE) {
            parts.push_back(Say("ALL_ENEMIES"));
        } else if (weapon->m_TargetFlags & WEAPON_TARGET_FLAG_SINGLE) {
            parts.push_back(Say("ONE_ENEMY"));
        }
    }
    if (hasDamage) {
        switch (weapon->m_Element) {
        case WEAPON_ELEMENT_FIRE: parts.push_back(Say("FIRE")); break;
        case WEAPON_ELEMENT_COLD: parts.push_back(Say("ICE")); break;
        case WEAPON_ELEMENT_EXPLOSION: parts.push_back(Say("EXPLOSIVE")); break;
        case WEAPON_ELEMENT_THUNDER: parts.push_back(Say("ELECTRIC_HIT")); break;
        }
        if (weapon->m_SpecialFlags & WEAPON_SPECIAL_FLAG_PIERCE_DEFENCE) {
            parts.push_back(Say("PIERCES"));
        }
    }
    parts.insert(parts.end(), statuses.begin(), statuses.end());
    return parts;
}

// ---------------------------------------------------------------------------------------------------------------------
// The plate
// ---------------------------------------------------------------------------------------------------------------------

const ItemData* FindItem(const char* label) {
    const ItemData* item = wld::fld::data::GetItemTable();
    for (; item != nullptr && item->id != nullptr; item++) {
        if (item->contentsLabel != nullptr && strcmp(item->contentsLabel, label) == 0) {
            return item;
        }
    }
    return nullptr;
}

/** The move with this description, of the list that the battle's menu shows. */
const WEAPON* FindMove(const char* label) {
    if (!IsInBattle() || wld::btl::g_BattleWork->m_Command == nullptr) {
        return nullptr;
    }
    for (const wld::btl::CommandWeapon& entry : wld::btl::g_BattleWork->m_Command->m_Weapons) {
        if (entry.m_Weapon != nullptr && entry.m_Weapon->m_MsgExplain != nullptr && strcmp(entry.m_Weapon->m_MsgExplain, label) == 0) {
            return entry.m_Weapon;
        }
    }
    return nullptr;
}

std::u16string GetNumbers(const char* label) {
    Parts parts;
    if (const ItemData* item = FindItem(label)) {
        parts = GetBadgeParts(item->id);
        const bool isBadge = strncmp(item->id, "ITEM_BADGE_", 11) == 0;
        if (item->hpGain > 0) parts.push_back(Say("HP", {Signed(item->hpGain)}));
        if (item->fpGain > 0) parts.push_back(Say("FP", {Signed(item->fpGain)}));
        if (item->spGain > 0) parts.push_back(Say("SP", {Signed(item->spGain)}));
        const WEAPON* weapon = item->weapon != nullptr && wld::btl::data::g_WeaponTable.m_Sorted != nullptr
                                   ? wld::btl::data::g_WeaponTable.Find(item->weapon) : nullptr;
        if (weapon != nullptr) {
            const Parts more = GetWeaponParts(weapon, !isBadge);
            parts.insert(parts.end(), more.begin(), more.end());
        }
    } else if (const WEAPON* move = FindMove(label)) {
        parts = GetWeaponParts(move, false);
    }
    std::u16string text;
    for (const std::u16string& part : parts) {
        text += (text.empty() ? u"" : u", ") + part;
    }
    return text;
}

/** The numbers for this description, looked up once, and again when what they depend on is another. Null: it has none. */
const std::u16string* FindNumbers(const char* label, std::string* key) {
    // Without the attacks half of it is missing, and Paper Cut's rule for the sheep can be changed at any time.
    *key = std::string(label) + (wld::btl::data::g_WeaponTable.m_Sorted != nullptr ? "_w" : "_") +
           std::to_string(pce_PickSleepTurns("ITEM_USE_NEMURE_YOIKOYO", 1));
    static std::map<std::string, std::u16string> s_Numbers;
    const auto known = s_Numbers.find(*key);
    const std::u16string& numbers = known != s_Numbers.end() ? known->second : s_Numbers[*key] = GetNumbers(label);
    return numbers.empty() ? nullptr : &numbers;
}

const f32 PLATE_EDGES = 20.0f;  // a plate's room over and under its text

/** In battle the list's help is a window of another kind, with the room for its own text only: there they stand over it. */
Painter s_Painter([](Canvas& canvas) {
    if (!s_OnSetting.IsOn() || !IsInGame() || !IsInBattle() || wld::btl::g_BattleWork->m_Command == nullptr) {
        return;
    }
    const s32 state = wld::btl::g_ACHelpDisp.m_State;
    const bool isList = state == wld::btl::ui::ACHELP_STATE_LIST || state == wld::btl::ui::ACHELP_STATE_LIST_PARTY ||
                        state == wld::btl::ui::ACHELP_STATE_LIST_SPECIAL;
    const char* const label = isList ? wld::btl::g_ACHelpDisp.m_Message : nullptr;
    std::string key;
    const std::u16string* const numbers = label != nullptr && *label != 0 ? FindNumbers(label, &key) : nullptr;
    if (numbers != nullptr) {
        // The window grows upwards with "HUD size", and the numbers with it.
        static const pce::paper_cut::Setting s_HudSize("hud_scale");
        const f32 scale = static_cast<f32>(std::clamp<s32>(s_HudSize.Get(), 100, 150)) / 100.0f;
        // Larger letters and a second line go upwards, too.
        const TextStyle style = {.size = 28.0f * scale, .color = INK, .align = ALIGN_CENTER, .maxWidth = 1100.0f};
        TextStyle large = style;  // (as the plate will have it)
        large.size *= pce::text_scale::GetNoteScale();
        large.maxWidth *= pce::text_scale::GetNoteScale();
        canvas.plate(WIDTH * 0.5f, HEIGHT - 220.0f * scale - PLATE_EDGES - Canvas::Measure(*numbers, large).y, *numbers, style, PAPER);
    }
});

}  // namespace

/**
 * For the game's help window: as in Paper Cut, a description has its numbers after its own words, on the next line or, where the
 * window's two are full, on the next page. The label of that text, or `label` itself.
 */
const char* pce_GetExactLabel(const char* label) {
    if (label == nullptr || *label == 0 || !s_OnSetting.IsOn() || !IsInGame()) {
        return label;
    }
    std::string key;
    const std::u16string* const numbers = FindNumbers(label, &key);
    const u16* const text = numbers != nullptr && msg::g_Manager != nullptr ? msg::g_Manager->getText(label) : nullptr;
    if (text == nullptr) {
        return label;
    }
    struct Made {
        std::string label;
        const u16* from = nullptr;
    };
    static std::map<std::string, Made> s_Made;
    Made& made = s_Made[key];
    if (made.from != text) {
        made.from = text;
        made.label = "pc_numbers_" + key;
        portDiscoverUsed("exact_numbers");
        // The game puts the item's own numbers into the text by its label, which this one won't have: so that is done here.
        char16_t words[0x400];
        msg::pm2::InsertValues values;
        const s32 length = msg::pm2::ExpandText(values, words, static_cast<s32>(sizeof(words)), label);
        pce::features::SetText(made.label, std::u16string(words, static_cast<size_t>(std::max(length, 0))) + u"\n" + pce::game_ui::WrapHelp(*numbers));
    }
    return made.label.c_str();
}
