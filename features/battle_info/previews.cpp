// The damage and the chances of a move beside its targets, the lines of Danger and Peril, and who acts next.
#include <math.h>
#include <string.h>

#include <algorithm>
#include <map>
#include <vector>

#include "battle_ui/battle_ui.h"
#include "brothers/brothers.h"
#include "coop/coop.h"
#include "coop/lent.h"
#include "hud/hud.h"
#include "intents.h"
#include "names.h"
#include "paper_cut/comfort_setting.h"
#include "msg/text_writer.h"
#include "port/discover.h"
#include "ui/hud/hud.h"
#include "wide_picture/wide_picture.h"
#include "pouch/pouch.h"
#include "wld/btl/ac.h"
#include "wld/btl/battle.h"
#include "wld/btl/command.h"
#include "wld/btl/constants.h"
#include "wld/btl/data/unit_data.h"
#include "wld/btl/seq/constants.h"
#include "wld/btl/target.h"
#include "wld/btl/unit/parts.h"

extern "C" int portSettingsIsOpen(void);

using namespace wld::btl;
using data::WEAPON;
namespace battle_ui = pce::battle_ui;
using pce::hud::GetText;
using pce::hud::ToText;
using unit::BTLUNIT;
using unit::UNITPARTS;

namespace battle_info {
namespace {

const pce::paper_cut::Setting s_Damage("damage_preview"), s_Odds("status_odds"), s_Danger("danger_lines"), s_Order("battle_order"),
    s_HudScale("hud_scale");

// ---------------------------------------------------------------------------------------------------------------------
// The damage
// ---------------------------------------------------------------------------------------------------------------------

s32 GetDefenceIndex(const WEAPON* weapon) {
    switch (weapon->m_Element) {
    case data::WEAPON_ELEMENT_FIRE: return unit::DEFENCE_FIRE;
    case data::WEAPON_ELEMENT_COLD: return unit::DEFENCE_ICE;
    case data::WEAPON_ELEMENT_EXPLOSION: return unit::DEFENCE_EXP;
    case data::WEAPON_ELEMENT_THUNDER: return unit::DEFENCE_THUNDER;
    default: return unit::DEFENCE_NORMAL;
    }
}

/** Whether the target gets away from the weapon for certain: the rules of BattlePreCheckDamage without its chances. */
bool IsMissing(BTLUNIT* target, const UNITPARTS* part, const WEAPON* weapon) {
    if ((part->m_Attribute & unit::PARTSATTR_MirageBody) && !(weapon->m_SpecialFlags & data::WEAPON_SPECIAL_FLAG_HIT_MIRAGE)) {
        return true;
    }
    const u32 attribute = target->m_Attribute;
    if (weapon->m_SpecialFlags & data::WEAPON_SPECIAL_FLAG_CANNOT_MISS) {
        return (weapon->m_SpecialFlags & data::WEAPON_SPECIAL_FLAG_MISS_HIDDEN) && (attribute & unit::UNITATTR_Hide);
    }
    s32 turn = 0, power = 0;
    target->getStatus(STATUS_TRANS, &turn, &power);
    return turn != 0 || (attribute & (unit::UNITATTR_Trans | unit::UNITATTR_Hide)) != 0 ||
           ((attribute & unit::UNITATTR_Dodge_All) && !(weapon->m_TargetFlags & data::WEAPON_TARGET_FLAG_MULTIPLE)) ||
           ((attribute & unit::UNITATTR_Dodge_Jump) && (weapon->m_AttackFlags & data::WEAPON_ATTACK_FLAG_JUMP)) ||
           ((attribute & unit::UNITATTR_Dodge_Hammer) && (weapon->m_AttackFlags & data::WEAPON_ATTACK_FLAG_HAMMER));
}

/** Whether spikes, fire and the like hurt who attacks with the weapon. */
bool IsHurtingBack(const BTLUNIT* attacker, const UNITPARTS* part, const WEAPON* weapon) {
    const u32 counter = part->m_CounterAttribute;
    const u32 resist = weapon->m_CounterResistFlags;
    const bool isSpikeProof = attacker->m_BadgeTogeWoGuard != 0;
    const bool isFireProof = attacker->m_BadgeIcenoChikara != 0;
    return ((counter & unit::PARTSATTRCOUNTER_ThornHead) && !isSpikeProof && !(resist & data::WEAPON_COUNTER_RESIST_THORN_HEAD)) ||
           ((counter & unit::PARTSATTRCOUNTER_ThornFront) && !isSpikeProof && !(resist & data::WEAPON_COUNTER_RESIST_THORN_FRONT)) ||
           ((counter & unit::PARTSATTRCOUNTER_ThornSide) && !isSpikeProof && !(resist & data::WEAPON_COUNTER_RESIST_THORN_SIDE)) ||
           ((counter & (unit::PARTSATTRCOUNTER_Fire | unit::PARTSATTRCOUNTER_Spread_Fire)) && !isFireProof &&
            !(resist & data::WEAPON_COUNTER_RESIST_FIRE)) ||
           ((counter & (unit::PARTSATTRCOUNTER_Ice | unit::PARTSATTRCOUNTER_Spread_Ice)) && !(resist & data::WEAPON_COUNTER_RESIST_ICE)) ||
           ((counter & (unit::PARTSATTRCOUNTER_Thunder | unit::PARTSATTRCOUNTER_Spread_Thunder)) &&
            !(resist & data::WEAPON_COUNTER_RESIST_THUNDER));
}

/** What the game's own calculation gives with a good or a missed action command. Nothing of the battle is changed. */
s32 Calculate(BTLUNIT* attacker, BTLUNIT* target, UNITPARTS* part, WEAPON* weapon, bool isGood) {
    ACWork* command = g_BattleWork->m_AC;
    const s32 result = command->m_Result;
    const auto token = attacker->m_Token;
    const auto damageCount = target->m_HpDamageCount;
    const auto hitCount = attacker->m_AttackHitCount;
    command->m_Result = isGood ? result | ac::ACSTATUS_SUCCESS : result & ~ac::ACSTATUS_SUCCESS;
    target->m_HpDamageCount = 0;
    attacker->m_AttackHitCount = 0;
    u32 flags = 0;
    const s32 damage = BattleCalculateDamage(attacker, target, part, weapon, &flags, 0);
    command->m_Result = result;
    attacker->m_Token = token;
    target->m_HpDamageCount = damageCount;
    attacker->m_AttackHitCount = hitCount;
    return damage;
}

/** "" when the move is not for damage, or how much it does is only known once its action command was played. */
std::u16string DescribeDamage(BTLUNIT* attacker, BTLUNIT* target, UNITPARTS* part, WEAPON* weapon) {
    const char* function = weapon->m_DamageFunction;
    if (function == nullptr || data::GetDamageFunction(function) == nullptr || strcmp(function, "weaponGetACOutputParam") == 0) {
        return std::u16string();
    }
    if (IsMissing(target, part, weapon)) {
        return GetText("BATTLE_INFO_DAMAGE_MISSES");
    }
    std::u16string text;
    const s32 attribute = part->m_DefenceAttr[GetDefenceIndex(weapon)];
    // Asked for here, as the calculation would show its "no effect" mark.
    if ((part->m_Attribute & unit::PARTSATTR_Invincible) || attribute == unit::DEFENCE_ATTR_IMMUNE ||
        attribute == unit::DEFENCE_ATTR_IMMUNE_EXCEPT_GULP) {
        text = GetText("BATTLE_INFO_DAMAGE_NONE");
    } else {
        const s32 good = Calculate(attacker, target, part, weapon, true);
        const s32 bad = Calculate(attacker, target, part, weapon, false);
        if (good < 0) {
            text = GetText("BATTLE_INFO_DAMAGE_HEALS", {ToText(-good)});
        } else if (good == 0) {
            // A move with no power of its own is no attack.
            if (weapon->m_RawPower[0] == 0 && weapon->m_RawPower[1] == 0) {
                return std::u16string();
            }
            text = GetText("BATTLE_INFO_DAMAGE_NONE");
        } else {
            const bool isCertain = good == bad && (weapon->m_Accuracy >= 100 ||
                                                  (weapon->m_SpecialFlags & data::WEAPON_SPECIAL_FLAG_CANNOT_MISS) != 0);
            text = GetText(isCertain ? "BATTLE_INFO_DAMAGE_EXACT" : "BATTLE_INFO_DAMAGE_UP_TO", {ToText(good)});
        }
    }
    if (IsHurtingBack(attacker, part, weapon)) {
        text += u"\n" + GetText("BATTLE_INFO_DAMAGE_HURTS");
    }
    return text;
}

// ---------------------------------------------------------------------------------------------------------------------
// The chances
// ---------------------------------------------------------------------------------------------------------------------

struct Chance {
    s32 status, rate, regist;
    bool isAlways;  // it takes hold whatever its turns are
};

/** The bad statuses the weapon gives, as BattleSetStatusDamageFromWeapon reads them from it. */
std::vector<Chance> GetChances(const WEAPON* weapon) {
    std::vector<Chance> chances;
    const auto add = [&](s32 status, s32 regist, s32 turn, s32 rate, bool isAlways = false) {
        if (rate > 0 && (turn != 0 || isAlways)) {
            chances.push_back({status, rate, regist, isAlways});
        }
    };
    add(STATUS_SLEEP, data::REGIST_SLEEP, weapon->m_SleepTurn, weapon->m_SleepRate);
    add(STATUS_STAN, data::REGIST_STAN, weapon->m_StopTurn, weapon->m_StopRate);
    add(STATUS_GURUGURU, data::REGIST_GURUGURU, weapon->m_GuruguruTurn, weapon->m_GuruguruRate);
    add(STATUS_POISON, data::REGIST_POISON, weapon->m_PoisonTurn, weapon->m_PoisonRate);
    add(STATUS_CONFUSION, data::REGIST_CONFUSION, weapon->m_KonranTurn, weapon->m_KonranRate);
    add(STATUS_FIRE, data::REGIST_FIRE, weapon->m_FireTurn, weapon->m_FireRate);
    add(STATUS_FREEZE, data::REGIST_FREEZE, weapon->m_FreezeTurn, weapon->m_FreezeRate);
    if (weapon->m_SizeChangeStrength < 0) {
        add(STATUS_SMALL, data::REGIST_SMALL, weapon->m_SizeChangeTurn, weapon->m_SizeChangeRate);
    }
    if (weapon->m_AttackChangeStrength < 0) {
        add(STATUS_YOWAYOWA, data::REGIST_YOWAYOWA, weapon->m_AttackChangeTurn, weapon->m_AttackChangeRate);
    }
    if (weapon->m_DefenceChangeStrength < 0) {
        add(STATUS_SOFT, data::REGIST_SOFT, weapon->m_DefenceChangeTurn, weapon->m_DefenceChangeRate);
    }
    add(STATUS_SLOW, data::REGIST_SLOW, weapon->m_SlowTurn, weapon->m_SlowRate);
    add(STATUS_TERROR, data::REGIST_TERROR, 0, weapon->m_BikkuriRate, true);
    add(STATUS_BLOW, data::REGIST_BLOW, 0, weapon->m_BlowRate, true);
    add(STATUS_DEAD, data::REGIST_DEAD, weapon->m_KillRate, weapon->m_KillRate);
    return chances;
}

/** The chance in a hundred, by the rules of BattleSetStatusDamage. */
s32 GetPercent(const Chance& chance, const BTLUNIT* attacker, BTLUNIT* target, const UNITPARTS* part, const WEAPON* weapon) {
    s32 turn = 0, power = 0;
    target->getStatus(STATUS_ALLERGY, &turn, &power);
    if (turn != 0 || target->m_Regist == nullptr ||
        (part->m_Attribute & (unit::PARTSATTR_Invincible | unit::PARTSATTR_Allergy | unit::PARTSATTR_Immunity))) {
        return 0;
    }
    const s32 resistance = target->m_Regist->m_Values[chance.regist];
    const bool isResisted = !(weapon->m_SpecialFlags & data::WEAPON_SPECIAL_FLAG_IGNORE_RESIST);
    s32 rate = chance.rate;
    if (isResisted || resistance == 0) {
        rate = rate * resistance / 100;
        if (isResisted && resistance > 0 && chance.status == STATUS_BLOW) {
            rate += attacker->m_Rank - target->m_Rank;
        }
    }
    return std::min(std::max(rate, 0), 100);
}

std::u16string DescribeChances(BTLUNIT* attacker, BTLUNIT* target, UNITPARTS* part, WEAPON* weapon) {
    std::u16string text;
    if (IsMissing(target, part, weapon)) {
        return text;
    }
    for (const Chance& chance : GetChances(weapon)) {
        const s32 percent = GetPercent(chance, attacker, target, part, weapon);
        const char* label = percent >= 100 ? "BATTLE_INFO_ODDS_SURE" : percent <= 0 ? "BATTLE_INFO_ODDS_IMMUNE"
                            : percent >= 50 ? "BATTLE_INFO_ODDS_LIKELY" : "BATTLE_INFO_ODDS_UNLIKELY";
        text += (text.empty() ? u"" : u"\n") + GetText(label, {GetStatusName(chance.status), ToText(percent)});
    }
    return text;
}

const size_t MAX_STRIPS = 16;
const f32 STRIP_SCALE = 0.7f, STRIP_STEP = 40.0f;

/** Strips of paper beside the finger, as the battle has them for the targets' names. */
void ShowTargets() {
    static battle_ui::Marks s_Strips("Battle_TargetName");
    size_t count = 0;
    const bool hasDamage = s_Damage.IsOn();
    const bool hasOdds = s_Odds.IsOn();
    if ((!hasDamage && !hasOdds) || !IsChoosing() || g_BattleWork->m_Command->m_State != COMMAND_STATE_TARGET) {
        return;
    }
    const WeaponTargetWork& work = g_WeaponTargetWork;
    WEAPON* weapon = work.m_Weapon;
    BTLUNIT* attacker = g_BattleWork->getUnit(g_BattleWork->m_AttackUnitId);
    if (weapon == nullptr || attacker == nullptr) {
        return;
    }
    const bool isSingle = (weapon->m_TargetFlags & data::WEAPON_TARGET_FLAG_SINGLE) != 0;
    for (s32 i = isSingle ? work.m_Current : 0; i < (isSingle ? std::min(work.m_Current + 1, work.m_TargetCount) : work.m_TargetCount); i++) {
        const WeaponTarget& entry = work.m_Targets[work.m_Order[i]];
        BTLUNIT* target = g_BattleWork->getUnit(entry.m_UnitId);
        UNITPARTS* part = target != nullptr ? target->getParts(entry.m_PartsId) : nullptr;
        if (part == nullptr || target->m_Belong == attacker->m_Belong || !IsHpShown(target)) {
            continue;
        }
        std::u16string text = hasDamage ? DescribeDamage(attacker, target, part, weapon) : std::u16string();
        const std::u16string odds = hasOdds ? DescribeChances(attacker, target, part, weapon) : std::u16string();
        text += (text.empty() || odds.empty() ? u"" : u"\n") + odds;
        static bool s_IsTold = false;
        if (!s_IsTold && !odds.empty()) {
            s_IsTold = true;
            portDiscoverUsed("status_odds");
        }
        pce::hud::Point place;
        if (text.empty() ||
            !pce::hud::ProjectBattle(math::Vec3(entry.m_Position[0], entry.m_Position[1], entry.m_Position[2]), &place)) {
            continue;
        }
        // Beside the finger, which points at the target from above; one below the other where several stand close.
        f32 y = place.y - 24.0f + (isSingle ? 0.0f : 40.0f * (i % 3));
        for (size_t begin = 0; begin <= text.size() && count < MAX_STRIPS;) {
            const size_t end = std::min(text.find(u'\n', begin), text.size());
            const std::u16string line = text.substr(begin, end - begin);
            const f32 width = battle_ui::MeasureStrip(line, STRIP_SCALE);
            const f32 x = std::min(place.x + 64.0f, pce::hud::WIDTH - width - 16.0f);
            battle_ui::SetStrip(s_Strips.get(count++), {x + width * 0.5f, y}, width, STRIP_SCALE, line, false, 75.0f);
            y += STRIP_STEP;
            begin = end + 1;
        }
    }
}

// ---------------------------------------------------------------------------------------------------------------------
// Danger and Peril
// ---------------------------------------------------------------------------------------------------------------------

// Under the windows with Mario's and the partner's HP, at the top left.
const f32 BAR_LEFT = 70.0f, BAR_TOP = 168.0f, BAR_WIDTH = 260.0f, BAR_STEP = 330.0f;
const f32 MARK_SCALE = 0.55f, MARK_STEP = 92.0f;
const f32 GAUGE_WIDTH = 86.0f;  // of the gauge as it is in its layout

/** Where the status bar's left part has the point `x`, as far as this can paint: not beside a 16:9 picture (features/hud_size). */
f32 GetBarX(f32 x, f32 scale) {
    if (wide_picture::GetWidth() > 1.0f || scale > 1.0f) {
        return x * scale;
    }
    const f32 half = pce::hud::WIDTH / 2;
    return half + (x - half) * scale;
}

/** Whether the status bar has a row for more units below its own (features/hud_size/more_bars.cpp). */
bool HasSecondRow() {
    if (!pce::hud::IsInBattle()) {
        if (pce::brothers::IsOn() && pce::brothers::GetFigure(nullptr)) {
            return true;
        }
        for (int player = 1; player < pce::coop::PLAYER_COUNT; player++) {
            const s32 id = pce::coop::GetCompanion(player);
            if (id > 0 && id < pouch::PARTY_COUNT && id != pouch::g_PouchData->followingParty && !pce::coop::IsLent(id)) {
                return true;
            }
        }
        return false;
    }
    return pce::brothers::GetLuigi() != nullptr ||
           std::any_of(std::begin(g_BattleWork->m_Units), std::end(g_BattleWork->m_Units), [](const BTLUNIT* unit) { return unit != nullptr && pce::coop::IsFighter(unit); });
}

/** Mario's or the partner's HP, and whether a badge is worn that works in Danger or in Peril. */
struct DangerState {
    s32 hp = 0, most = 0, danger = 5, peril = 1;
    bool hasDanger = false, hasPeril = false;
};
DangerState GetDanger(bool isPartner) {
    DangerState state;
    if (pce::hud::IsInBattle()) {
        const BTLUNIT* const unit = isPartner ? g_BattleWork->getParty() : g_BattleWork->getMario();
        if (unit != nullptr && unit->m_UnitData != nullptr) {
            state = {unit->m_Hp, unit->m_MaxHp, unit->m_UnitData->m_DangerHp, unit->m_UnitData->m_PinchHp,
                     unit->m_BadgePinchDeGanbaru != 0 || unit->m_BadgePinchDeMamoru != 0 || unit->m_BadgePinchDeLucky != 0, unit->m_BadgeKikenDePower != 0};
        }
        return state;
    }
    pouch::PouchData* const bag = pouch::g_PouchData;
    const auto isWorn = [&](const char* badge) { return bag->equipCheckBadge((std::string(badge) + (isPartner ? "_P" : "")).c_str()) != 0; };
    const s32 partner = bag->followingParty;
    if (isPartner && (partner <= 0 || partner >= pouch::PARTY_COUNT)) {
        return state;
    }
    state.hp = isPartner ? bag->party[partner].hp : bag->hp;
    state.most = isPartner ? bag->party[partner].maxHp : bag->maxHp;
    state.hasDanger = isWorn("ITEM_BADGE_PINCH_DE_GANBARU") || isWorn("ITEM_BADGE_PINCH_DE_MAMORU") || isWorn("ITEM_BADGE_PINCH_DE_LUCKY");
    state.hasPeril = isWorn("ITEM_BADGE_KIKEN_DE_POWER");
    return state;
}

/** The bar of the enemies' HP under each window, and the plate and the burst of the battle's own warnings where Danger and Peril begin. */
void ShowDanger() {
    static battle_ui::Marks s_Bars("Battle_Gauge_EnemyHP"), s_Dangers("Battle_Balloon_CautionHP"), s_Perils("Battle_Balloon_CautionHP");
    const u16 bar = ::ui::hud::g_StatusWork.flags;
    if (!s_Danger.IsOn() || !pce::hud::IsInGame() || pouch::g_PouchData == nullptr || portSettingsIsOpen() != 0 ||  // (the bars would lie on the settings page)
        (bar & ::ui::hud::STATUS_OPENING) == 0 || (bar & ::ui::hud::STATUS_WIN_HIDDEN) != 0) {  // (nor alone where the status bar is away)
        return;
    }
    const f32 scale = static_cast<f32>(std::clamp<s32>(s_HudScale.Get(), 50, 150)) / 100.0f;
    const f32 top = (BAR_TOP + (HasSecondRow() ? 74.0f : 0.0f)) * scale;
    for (int i = 0; i < 2; i++) {
        const DangerState state = GetDanger(i == 1);
        if (state.most <= 0 || (!state.hasDanger && !state.hasPeril)) {
            continue;
        }
        const f32 left = GetBarX(BAR_LEFT + i * BAR_STEP, scale);
        const f32 full = std::min(std::max(state.hp, 0) / static_cast<f32>(state.most), 1.0f);
        const f32 across = BAR_WIDTH / GAUGE_WIDTH;
        s_Bars.get(i).set({left + BAR_WIDTH * 0.5f, top}, across, scale,
                          {{"Gauge_EnemyHP_Decrease", 0, (1.0f - full) * 100.0f}, {"Gauge_EnemyHP_In", 1}},
                          {{"Txt_Num_HP", "Battle__EnemyHP"}, {"Txt_Num_HP_Thickness", "Battle__EnemyHP"}}, 10.0f);
        const auto mark = [&](battle_ui::Marks& marks, s32 hp, f32 least, const char* part, const char* shadow, const char* anim) {
            const f32 x = std::max(left + BAR_WIDTH * std::min(hp / static_cast<f32>(state.most), 1.0f), least);
            marks.get(i).set({x, top + 38.0f * scale}, MARK_SCALE * scale, MARK_SCALE * scale, {{"Balloon_CautionHP_In", 0}, {anim, 1}},
                             {{part, "Battle_Caution_HP5", ToText(hp), msg::DRAW_FLAG_CENTERED}, {shadow, "Battle_Caution_HP5", ToText(hp), msg::DRAW_FLAG_CENTERED}}, 11.0f);
            return x;
        };
        // (with many HP both lie at the bar's very left: side by side then)
        f32 least = 0.0f;
        if (state.hasPeril) {
            least = mark(s_Perils, state.peril, left - 10.0f * scale, "Txt_HP1", "Txt_HP1_Shadow", "Balloon_CautionHP_HP1on") + MARK_STEP * scale;
        }
        if (state.hasDanger) {
            mark(s_Dangers, state.danger, least, "Txt_HP5", "Txt_HP5_Shadow", "Balloon_CautionHP_HP5on");
        }
    }
}

// ---------------------------------------------------------------------------------------------------------------------
// Who acts next
// ---------------------------------------------------------------------------------------------------------------------

const size_t ORDER_ROWS = 9;
const size_t ORDER_SKIPPED_ROWS = 3;
const size_t ORDER_MAX_TAGS = 3;
// At the right side, as in Paper Cut.
// (the symbol of the battle bingo has the corner above, down to 208)
const f32 ORDER_TOP = 288.0f, ORDER_STEP = 46.0f, ORDER_SCALE = 0.72f, ORDER_ICON_SCALE = 0.5f, ORDER_MIN_WIDTH = 220.0f, ORDER_MAX_WIDTH = 420.0f, TARGET_NAME_HEIGHT = 140.0f;

/** What is up with a unit: the icon of a status, or words for what has none. */
struct OrderTag {
    s32 icon = -1;
    std::u16string text = {};
};

struct OrderRow {
    std::u16string name;
    bool isOurs = false;
    std::vector<OrderTag> tags;
};

bool IsVisibleOrderUnit(BTLUNIT* unit) {
    return unit != nullptr && !IsDead(unit) && unit->m_KindId != UNITKIND_MAPOBJ &&
           (unit->m_Attribute & (unit::UNITATTR_Corpse | unit::UNITATTR_RealTime | unit::UNITATTR_DispOff)) == 0 &&
           !GetUnitName(unit).empty();
}

bool IsActing(BTLUNIT* unit) { return IsVisibleOrderUnit(unit) && unit->canAct(); }

bool HasUnitId(const std::vector<s32>& seen, s32 id) { return std::find(seen.begin(), seen.end(), id) != seen.end(); }

/** Why a unit that is alive cannot act right now, with the turns left. */
OrderTag DescribeBlockReason(BTLUNIT* unit) {
    if (unit->m_Status.m_FreezeTurn > 0) {
        return {battle_ui::GetStatusIcon(STATUS_FREEZE), ToText(unit->m_Status.m_FreezeTurn)};
    }
    if (unit->m_Status.m_SleepTurn > 0) {
        return {battle_ui::GetStatusIcon(STATUS_SLEEP), ToText(unit->m_Status.m_SleepTurn)};
    }
    if (unit->m_Status.m_StopTurn > 0) {
        return {battle_ui::GetStatusIcon(STATUS_STAN), ToText(unit->m_Status.m_StopTurn)};
    }
    if (unit->m_Status.m_OverTurnCount > 0 || (unit->m_StatusFlags & unit::STATUSFLAG_TURN) != 0) {
        return {-1, GetText("BATTLE_INFO_ORDER_FLIPPED")};
    }
    return {-1, GetText("BATTLE_INFO_ORDER_WAIT")};
}

/** The most important things about a unit that will act. */
std::vector<OrderTag> DescribeUnitTags(BTLUNIT* unit) {
    std::vector<OrderTag> tags;
    const auto add = [&](const std::u16string& text) {
        if (tags.size() < ORDER_MAX_TAGS) {
            tags.push_back({-1, text});
        }
    };
    const auto addStatus = [&](bool has, s32 status) {
        if (has && tags.size() < ORDER_MAX_TAGS) {
            tags.push_back({battle_ui::GetStatusIcon(status)});
        }
    };
    const auto& status = unit->m_Status;
    const bool showHp = unit->m_Belong == unit::BTL_BELONG_PLAYER || IsHpShown(unit);
    if (showHp && (unit->m_StatusFlags & unit::STATUSFLAG_DANGER) != 0) {
        add(GetText("BATTLE_INFO_ORDER_PERIL"));
    } else if (showHp && (unit->m_StatusFlags & unit::STATUSFLAG_PINCH) != 0) {
        add(GetText("BATTLE_INFO_ORDER_DANGER"));
    } else if (showHp && unit->m_Belong != unit::BTL_BELONG_PLAYER && unit->m_MaxHp > 0 && unit->m_Hp * 4 <= unit->m_MaxHp) {
        add(GetText("BATTLE_INFO_ORDER_LOW_HP"));
    }
    if (status.m_Charge > 0) {
        add(GetText("BATTLE_INFO_ORDER_CHARGE", {ToText(status.m_Charge)}));
    }
    if (status.m_OverTurnCount > 0 || (unit->m_StatusFlags & unit::STATUSFLAG_TURN) != 0) {
        add(GetText("BATTLE_INFO_ORDER_FLIPPED"));
    }
    addStatus(status.m_QuickTurn > 0, STATUS_QUICK);
    addStatus(status.m_QuickTurn <= 0 && status.m_SlowTurn > 0, STATUS_SLOW);
    addStatus(status.m_GuruguruTurn > 0, STATUS_GURUGURU);
    addStatus(status.m_ConfusionTurn > 0, STATUS_CONFUSION);
    addStatus(status.m_FireTurn > 0, STATUS_FIRE);
    addStatus(status.m_PoisonTurn > 0, STATUS_POISON);
    addStatus(unit->checkStatus(STATUS_BIRIBIRI), STATUS_BIRIBIRI);
    addStatus(status.m_DodgeTurn > 0, STATUS_DODGE);
    addStatus(status.m_TransTurn > 0, STATUS_TRANS);
    addStatus(status.m_AttackTurn > 0 && status.m_AttackPower > 0, STATUS_TUYOTUYO);
    addStatus(status.m_AttackTurn > 0 && status.m_AttackPower < 0, STATUS_YOWAYOWA);
    addStatus(status.m_DefenceTurn > 0 && status.m_DefencePower > 0, STATUS_HARD);
    addStatus(status.m_DefenceTurn > 0 && status.m_DefencePower < 0, STATUS_SOFT);
    addStatus(status.m_RegenerationHpTurn > 0, STATUS_REGENERATION_HP);
    return tags;
}

/** The units that move in `phase`, in the order CommandWork::sortPhaseMoveTable gives them. */
std::vector<BTLUNIT*> GetPhaseUnits(s32 phase) {
    std::vector<BTLUNIT*> units;
    for (BTLUNIT* unit : g_BattleWork->m_Units) {
        if (IsActing(unit) && unit->m_MovePhase == phase) {
            units.push_back(unit);
        }
    }
    std::stable_sort(units.begin(), units.end(), [](const BTLUNIT* a, const BTLUNIT* b) {
        return fabsf(a->m_HomePosition.get_x()) < fabsf(b->m_HomePosition.get_x());
    });
    std::stable_sort(units.begin(), units.end(),
                     [](const BTLUNIT* a, const BTLUNIT* b) { return a->m_MovePriority > b->m_MovePriority; });
    return units;
}

void ShowOrder() {
    if (!s_Order.IsOn() || !IsChoosing() || g_BattleWork == nullptr || portSettingsIsOpen() != 0) {
        return;
    }
    // It stays up over the game's lists and while the target is picked, until the command is settled.
    if (g_BattleWork->m_Command->m_State >= COMMAND_STATE_DECIDED) {
        return;
    }
    if (g_BattleWork->m_Phase < seq::BTLSEQ_PHASE_INIT || g_BattleWork->m_Phase > seq::BTLSEQ_PHASE_END) {
        return;
    }
    // First the unit choosing now, then who still moves in this phase, then the phases after it. Units that are alive
    // but incapacitated (asleep, frozen, stopped, flipped) come after them without a number.
    std::vector<OrderRow> rows;
    std::vector<s32> seen;
    s32 nextNumber = 1;
    std::map<s32, s32> places;  // over the units' heads stand the numbers of the list
    const auto addActive = [&](BTLUNIT* unit, bool isNow, bool isCurrentPhase) {
        if (unit == nullptr || rows.size() >= ORDER_ROWS || HasUnitId(seen, unit->m_Id)) {
            return;
        }
        seen.push_back(unit->m_Id);
        if (!isNow) {
            places[unit->m_Id] = nextNumber;
        }
        OrderRow row;
        row.name = (isNow ? GetText("BATTLE_INFO_ORDER_NOW") : ToText(nextNumber++)) + u"  " + GetUnitName(unit);
        if (isCurrentPhase && unit->m_MoveCount > 1) {
            row.name += u" " + GetText("BATTLE_INFO_ORDER_MOVES", {ToText(unit->m_MoveCount)});
        }
        row.isOurs = unit->m_Belong == unit::BTL_BELONG_PLAYER;
        row.tags = DescribeUnitTags(unit);
        rows.push_back(row);
    };

    BTLUNIT* actor = g_BattleWork->getUnit(g_BattleWork->m_AttackUnitId);
    if (IsActing(actor) && actor->m_MoveCount > 0) {
        addActive(actor, true, true);
    }
    for (const s32 id : g_BattleWork->m_UnitOrder) {
        if (id == -1) {
            break;
        }
        BTLUNIT* unit = g_BattleWork->getUnit(id);
        if (IsActing(unit) && id != g_BattleWork->m_AttackUnitId && unit->m_MoveCount > 0) {
            addActive(unit, false, true);
        }
    }
    const s32 count = seq::BTLSEQ_PHASE_END - seq::BTLSEQ_PHASE_INIT;
    for (s32 i = 1; i <= count && rows.size() < ORDER_ROWS; i++) {
        const s32 phase = seq::BTLSEQ_PHASE_INIT + (g_BattleWork->m_Phase - seq::BTLSEQ_PHASE_INIT + i) % (count + 1);
        for (BTLUNIT* unit : GetPhaseUnits(phase)) {
            addActive(unit, false, false);
        }
    }

    const size_t active = rows.size();
    for (BTLUNIT* unit : g_BattleWork->m_Units) {
        if (rows.size() >= active + ORDER_SKIPPED_ROWS || !IsVisibleOrderUnit(unit) || unit->canAct() || HasUnitId(seen, unit->m_Id)) {
            continue;
        }
        seen.push_back(unit->m_Id);
        rows.push_back({u"-  " + GetUnitName(unit), unit->m_Belong == unit::BTL_BELONG_PLAYER, {DescribeBlockReason(unit)}});
    }

    static battle_ui::Marks s_Strips("Battle_TargetName"), s_Icons("Battle_Balloon_Condition");
    f32 width = ORDER_MIN_WIDTH;
    for (OrderRow& row : rows) {
        for (const OrderTag& tag : row.tags) {
            if (tag.icon < 0) {
                row.name += u" (" + tag.text + u")";
            }
        }
        width = std::max(width, battle_ui::MeasureStrip(row.name, ORDER_SCALE));
    }
    width = std::min(width, ORDER_MAX_WIDTH);
    ShowIntents(places, s_Order.Get() >= 2);
    const f32 right = pce::hud::WIDTH - 24.0f;
    // (while a target is chosen, its name stands at the top of this side)
    const s32 state = g_BattleWork->m_Command->m_State;
    f32 y = ORDER_TOP + (state == COMMAND_STATE_TARGET_OPEN || state == COMMAND_STATE_TARGET ? TARGET_NAME_HEIGHT : 0.0f);
    static battle_ui::Marks s_Title("Battle_TargetName");
    battle_ui::SetStrip(s_Title.get(0), {right - width * 0.5f, y - ORDER_STEP}, width, ORDER_SCALE, GetText("BATTLE_INFO_ORDER_TITLE"), false, 10.0f);
    size_t icons = 0;
    for (size_t i = 0; i < rows.size(); i++) {
        y += i == active && active > 0 ? ORDER_STEP * 0.4f : 0.0f;
        battle_ui::SetStrip(s_Strips.get(i), {right - width * 0.5f, y}, width, ORDER_SCALE, rows[i].name, rows[i].isOurs, 10.0f);
        f32 x = right - width - 24.0f;
        for (const OrderTag& tag : rows[i].tags) {
            if (tag.icon >= 0) {
                battle_ui::SetIcon(s_Icons.get(icons++), {x, y}, ORDER_ICON_SCALE, tag.icon, tag.text, battle_ui::TAIL_NONE, 10.0f);
                x -= 50.0f;
            }
        }
        y += ORDER_STEP;
    }
}

pce::hud::Updater s_Updater([] {
    ShowTargets();
    ShowDanger();
    ShowOrder();
});

}  // namespace
}  // namespace battle_info
