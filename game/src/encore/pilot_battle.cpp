// Battles that play themselves (pilot_battle.h).
//
// The menus are read from the game's own work (CommandWork) and driven with buttons through pce::input::SetOverride, so
// that a battle runs through everything a player's would: the ring, the lists, the target cursor, the action commands'
// displays and the attacks' scripts. Only the A of the jumps' action command is written into the battle's key record.
#include "encore/pilot_battle.h"

#include <set>
#include <sstream>
#ifndef _WIN32
#include <unistd.h>
#endif

#include "as/context.h"
#include "as/manager.h"
#include "encore/adventure.h"
#include "encore/feature_events.h"
#include "encore/features.h"
#include "encore/versus.h"
#include "pce/input.h"
#include "pce/testing.h"
#include "pouch/pouch.h"
#include "ui/hud/message_window.h"
#include "ui/hud/selector.h"
#include "wld/btl/ac.h"
#include "wld/btl/audience.h"
#include "wld/btl/battle.h"
#include "wld/btl/command.h"
#include "wld/btl/constants.h"
#include "wld/btl/data/unit_data.h"
#include "wld/btl/seq/constants.h"
#include "wld/btl/seq/steps.h"
#include "wld/btl/target.h"
#include "wld/btl/ui/btl_pad.h"
#include "wld/btl/ui/ui.h"
#include "wld/btl/unit/btlunit.h"
#include "wld/btl/unit/lecture/constants.h"
#include "wld/btl/unit/parts.h"
#include "wld/fld/data/item_data.h"
#include "wld/fld/item/data.h"
#include "wld/fld/manager.h"
#include "wld/fld/npc/manager.h"
#include "wld/fld/npc/npc.h"
#include "wld/fld/player/manager.h"
#include "wld/fld/player/player.h"
#include "wld/fld/state.h"

extern "C" int portStoryMode(void);  // features/auto_battle: 0 when battles don't play themselves

namespace wld {
namespace btl {
namespace ac {
s32 TimingWideMain();
s32 KeepLeftMain();
s32 RepeatDlyMain();
s32 RepeatDlyLvMain();
s32 GaugeTimingMain();
s32 GaugeTiming2Main();
s32 PendulumCraneTimingMain();
s32 AirGaugeMain();
s32 ButtonDownMain();
s32 PowerGaugeMain();
s32 PowerGaugeLv2Main();
s32 SignalTimingMain();
s32 ShotMain();
s32 ShotTargetMain();
s32 MonosiriTargetMain();
}  // namespace ac
}  // namespace btl
}  // namespace wld

void pce_ListScripts();  // pilot.cpp

using namespace wld::btl;
using unit::BTLUNIT;
using unit::UNITPARTS;
namespace hud = ::ui::hud;

namespace {

int GetNumber(const char* name) {
    const char* text = getenv(name);
    return text != nullptr ? atoi(text) : 0;
}

const int PLAYS_SUPERGUARDS = 3;    // every attack on our side is met with a superguard
const int PLAYS_NO_COMMANDS = 4;    // no action command is entered, and no guard

struct Options {
    int autoBattle = GetNumber("PCE_AUTO_BATTLE");
    bool god = GetNumber("PCE_GOD") != 0;
    int power = GetNumber("PCE_GOD_POWER");
};

Options& GetOptions() {
    static Options options;
    return options;
}

/** Whether the player wants battles to play themselves (features/auto_battle). The Pit is his own. */
bool IsWantedByPlayer() {
    return portStoryMode() != 0 && pouch::g_PouchData != nullptr &&
           pouch::g_PouchData->mapName.compare(0, 3, "jon") != 0;
}

bool IsPlaying() { return GetOptions().autoBattle != 0 || IsWantedByPlayer(); }

#define SAY(...) (fprintf(stderr, "[battle] " __VA_ARGS__), fputc('\n', stderr), fflush(stderr))

const int STUCK_SECONDS = 60;
const int LONELY_SECONDS = 180;
// The partner is changed after so many commands without effect, and again after so many more.
const int SWAP_FIRST = 6;
const int SWAP_AGAIN = 4;
const int STUCK_COMMANDS = 60;
// A defence from here on means "not to be hurt" (the game's own go to 5 or so).
const s32 DEFENCE_BY_DESIGN = 50;

// ---------------------------------------------------------------------------------------------------------------------
// The buttons
// ---------------------------------------------------------------------------------------------------------------------

/** What is held on controller 1, in the battle's own keys (BTLPAD_*), or the stick as it is. */
class Hands {
public:
    /** Presses `keys` for two frames, as soon as the last press is over. To be asked for in every frame it is wanted. */
    void tap(u32 keys, int rest = 3) {
        m_IsAsked = true;
        if (m_Frames == 0) {
            m_Tapped = keys;
            m_Frames = 2 + rest;
            m_Rest = rest;
        }
    }

    void hold(u32 keys) { m_Held |= keys; }

    void stick(f32 x, f32 y) {
        m_IsStick = true;
        m_X = x;
        m_Y = y;
    }

    /** Gives the frame's buttons to the controller. */
    void flush() {
        u32 keys = m_Held;
        if (m_Frames > 0) {
            keys |= m_Frames > m_Rest ? m_Tapped : 0;
            m_Frames--;
        }
        using namespace pce::input;
        static const struct {
            u32 key, button;
        } BUTTONS[] = {
            {BTLPAD_A, Button_A}, {BTLPAD_B, Button_B}, {BTLPAD_X, Button_X}, {BTLPAD_Y, Button_Y},
            {BTLPAD_TRIGGERLEFT, Button_L}, {BTLPAD_TRIGGERRIGHT, Button_R}, {BTLPAD_PAD_UP, Button_Up},
            {BTLPAD_PAD_DOWN, Button_Down}, {BTLPAD_PAD_LEFT, Button_Left}, {BTLPAD_PAD_RIGHT, Button_Right},
        };
        u32 buttons = 0;
        for (const auto& entry : BUTTONS) {
            buttons |= (keys & entry.key) != 0 ? entry.button : 0;
        }
        f32 x = ((keys & BTLPAD_STICK_RIGHT) != 0) - ((keys & BTLPAD_STICK_LEFT) != 0);
        f32 y = ((keys & BTLPAD_STICK_UP) != 0) - ((keys & BTLPAD_STICK_DOWN) != 0);
        if (m_IsStick) {
            x = m_X;
            y = m_Y;
        }
        if (pce_VersusTakesHands(keys, x, y)) {
            // (controller 1 is that of the player who guards against it)
            m_Held = 0;
            m_IsStick = false;
            return;
        }
        SetOverride(buttons, static_cast<int32_t>(x * STICK_MAX), static_cast<int32_t>(y * STICK_MAX));
        m_IsOn = true;
        m_Held = 0;
        m_IsStick = false;
    }

    void letGo() {
        pce_VersusTakesHands(0, 0.0f, 0.0f);
        if (m_IsOn) {
            pce::input::ClearOverride();
        }
        *this = Hands();
    }

private:
    bool m_IsOn = false;
    bool m_IsAsked = false;
    u32 m_Tapped = 0;
    int m_Frames = 0;
    int m_Rest = 0;
    u32 m_Held = 0;
    bool m_IsStick = false;
    f32 m_X = 0.0f, m_Y = 0.0f;
};

// ---------------------------------------------------------------------------------------------------------------------
// The choice of a command
// ---------------------------------------------------------------------------------------------------------------------

/** A command: the ring's entry, then the weapon and its target, or the operation. */
struct Plan {
    bool isSet = false;
    s32 kind = 0;        // seq::ACTCLASS_*
    s32 operation = -1;  // seq::ACT_OPERATION_*
    std::string weapon;  // or the partner to change to
    s32 unitId = -1;
    s32 partsId = -1;
    f32 score = 0.0f;
    int ringVisits = 0;
    bool isHealing = false;  // it isn't meant to change the foes' HP

    std::string getKey() const {
        return weapon + "/" + std::to_string(unitId) + "/" + std::to_string(kind * 100 + operation);
    }
};

struct State {
    bool isOn = false;
    Hands hands;
    Plan plan;
    std::map<std::string, int> failures;  // the plans that changed no enemy's HP, by their key
    std::string lastKey;
    long lastFoeHp = 0;
    int idleCommands = 0;  // commands in a row that changed nothing
    long bestFoeHp = 0;    // the least the foes have had, and the commands since then: foes may keep coming back
    int slowCommands = 0;
    bool isStrongestFirst = false;  // the helpers of the strongest foe are left alone
    s32 strongestHp = 0;             // what it had when that was last looked at
    int nextSwap = SWAP_FIRST;  // the partner is changed once that many did
    std::set<std::string> used;  // the weapons
    std::map<std::string, int> swaps;  // how often each partner was called in
    int commands = 0;
    int saidStuckAt = 0;
    bool isInCommand = false;
    int targetTaps = 0;
    s32 result = 0, turns = 0;
    bool isInChoice = false;
    s32 choiceRow = 0;
    std::map<std::string, int> choices;  // how often each was asked, by its label
    // The stall guard.
    u64 signature = 0;
    double stillFrames = 0.0;
    double nextStuck = 0.0;
    double commandFrames = 0.0;  // since the last command
    const void* acMain = nullptr;
};
State s;

const char* GetSide(const BTLUNIT* unit) {
    return unit->m_Belong == unit::BTL_BELONG_PLAYER ? "ours" : unit->m_Belong == unit::BTL_BELONG_MONSTER ? "foe" : "other";
}

const char* Shorten(const std::string& kind) {
    const char* name = kind.c_str();
    for (const char* prefix : {"UNITKIND_", "ENEMY_", "PARTY_"}) {
        const size_t size = strlen(prefix);
        name += strncmp(name, prefix, size) == 0 ? size : 0;
    }
    return name;
}

bool IsFoe(const BTLUNIT* unit) {
    return unit != nullptr && unit->m_Belong == unit::BTL_BELONG_MONSTER;
}

bool IsOurs(const BTLUNIT* unit) {
    return unit != nullptr && unit->m_Belong == unit::BTL_BELONG_PLAYER &&
           (unit->m_KindId == UNITKIND_MARIO || unit->m_KindId == UNITKIND_PARTY);
}

long GetFoeHp() {
    long hp = 0;
    for (const BTLUNIT* unit : g_BattleWork->m_Units) {
        hp += IsFoe(unit) ? unit->m_Hp + 1000 : 0;
    }
    return hp;
}

std::string ListUnits(bool onlyFoes) {
    std::string text;
    for (const BTLUNIT* unit : g_BattleWork->m_Units) {
        if (unit == nullptr || (onlyFoes && !IsFoe(unit))) {
            continue;
        }
        char line[160];
        snprintf(line, sizeof(line), "%s%d:%s %d/%d%s%s", text.empty() ? "" : ", ", unit->m_Id, Shorten(unit->m_Kind),
                 unit->m_Hp, unit->m_MaxHp, onlyFoes ? "" : " ", onlyFoes ? "" : GetSide(unit));
        text += line;
    }
    return text;
}

s32 GetStatusPower(BTLUNIT* unit, s32 status) {
    s32 turn = 0, power = 0;
    unit->getStatus(status, &turn, &power);
    return turn != 0 ? power : 0;
}

s32 GetDefenceIndex(const data::WEAPON* weapon) {
    switch (weapon->m_Element) {
    case data::WEAPON_ELEMENT_FIRE: return unit::DEFENCE_FIRE;
    case data::WEAPON_ELEMENT_COLD: return unit::DEFENCE_ICE;
    case data::WEAPON_ELEMENT_EXPLOSION: return unit::DEFENCE_EXP;
    case data::WEAPON_ELEMENT_THUNDER: return unit::DEFENCE_THUNDER;
    default: return unit::DEFENCE_NORMAL;
    }
}

/** Whether `part` is made not to be hurt by `weapon`. */
bool IsUnhurtable(const UNITPARTS* part, const data::WEAPON* weapon) {
    const s32 index = GetDefenceIndex(weapon);
    const s32 attribute = part->m_DefenceAttr[index];
    return (part->m_Attribute & unit::PARTSATTR_Invincible) != 0 || attribute == unit::DEFENCE_ATTR_IMMUNE ||
           attribute == unit::DEFENCE_ATTR_IMMUNE_EXCEPT_GULP || attribute == unit::DEFENCE_ATTR_ABSORB ||
           part->m_Defence[index] >= DEFENCE_BY_DESIGN;
}

/** Whether the attack is stopped by what `part` is covered with, or dodged. */
bool IsBlocked(BTLUNIT* attacker, BTLUNIT* target, const UNITPARTS* part, const data::WEAPON* weapon) {
    const u32 counter = part->m_CounterAttribute;
    const u32 resist = weapon->m_CounterResistFlags;
    const bool isSpikeProof = attacker->m_BadgeTogeWoGuard != 0;
    if ((counter & unit::PARTSATTRCOUNTER_ThornHead) && !isSpikeProof && !(resist & data::WEAPON_COUNTER_RESIST_THORN_HEAD)) {
        return true;
    }
    if ((counter & unit::PARTSATTRCOUNTER_ThornFront) && !isSpikeProof && !(resist & data::WEAPON_COUNTER_RESIST_THORN_FRONT)) {
        return true;
    }
    if ((counter & unit::PARTSATTRCOUNTER_ThornSide) && !isSpikeProof && !(resist & data::WEAPON_COUNTER_RESIST_THORN_SIDE)) {
        return true;
    }
    if ((counter & (unit::PARTSATTRCOUNTER_Fire | unit::PARTSATTRCOUNTER_Spread_Fire)) &&
        attacker->m_BadgeIcenoChikara == 0 && !(resist & data::WEAPON_COUNTER_RESIST_FIRE)) {
        return true;
    }
    if ((counter & (unit::PARTSATTRCOUNTER_Ice | unit::PARTSATTRCOUNTER_Spread_Ice)) &&
        !(resist & data::WEAPON_COUNTER_RESIST_ICE)) {
        return true;
    }
    if ((counter & (unit::PARTSATTRCOUNTER_Thunder | unit::PARTSATTRCOUNTER_Spread_Thunder)) &&
        !(resist & data::WEAPON_COUNTER_RESIST_THUNDER)) {
        return true;
    }
    if ((part->m_Attribute & unit::PARTSATTR_MirageBody) && !(weapon->m_SpecialFlags & data::WEAPON_SPECIAL_FLAG_HIT_MIRAGE)) {
        return true;
    }
    const u32 attribute = target->m_Attribute;
    return ((attribute & unit::UNITATTR_Dodge_All) && !(weapon->m_TargetFlags & data::WEAPON_TARGET_FLAG_MULTIPLE)) ||
           ((attribute & unit::UNITATTR_Dodge_Jump) && (weapon->m_AttackFlags & data::WEAPON_ATTACK_FLAG_JUMP)) ||
           ((attribute & unit::UNITATTR_Dodge_Hammer) && (weapon->m_AttackFlags & data::WEAPON_ATTACK_FLAG_HAMMER)) ||
           (attribute & (unit::UNITATTR_Trans | unit::UNITATTR_Hide)) != 0;
}

/** About the damage of a hit, after BattleCalculateDamage but without its effects on the battle. */
s32 GuessDamage(BTLUNIT* attacker, BTLUNIT* target, UNITPARTS* part, data::WEAPON* weapon) {
    const weapon::DamageFunction function = data::GetDamageFunction(weapon->m_DamageFunction);
    if (function == nullptr || IsUnhurtable(part, weapon) || IsBlocked(attacker, target, part, weapon)) {
        return 0;
    }
    s32 power = function(attacker, weapon, target, part);
    if (power <= 0) {
        // The power depends on the action command, which has not been played yet.
        for (const s64 raw : weapon->m_RawPower) {
            power = raw < 100 ? std::max(power, static_cast<s32>(raw)) : power;
        }
    }
    if (power <= 0) {
        return 0;
    }
    if (weapon->m_SpecialFlags & data::WEAPON_SPECIAL_FLAG_BADGE_POWER) {
        power += attacker->m_BadgePowerPlus + attacker->m_BadgeMorohaNoYaiba;
    }
    if (weapon->m_SpecialFlags & data::WEAPON_SPECIAL_FLAG_CHARGEABLE) {
        power += GetStatusPower(attacker, STATUS_CHARGE);
    }
    s32 defence = part->m_Defence[GetDefenceIndex(weapon)] + target->m_BadgeBougyoPlus + GetStatusPower(target, STATUS_HARD);
    if (weapon->m_SpecialFlags & data::WEAPON_SPECIAL_FLAG_PIERCE_DEFENCE) {
        defence = std::min(defence, 0);
    }
    const s32 damage = std::max(power - defence, 0);
    const int boost = GetOptions().power;
    return boost > 0 ? std::max(damage * boost, boost) : damage;
}

CommandCursor* GetRingCursor(CommandWork* command, const BTLUNIT* unit) {
    return unit->m_KindId == UNITKIND_MARIO ? &command->m_MarioActClass : &command->m_PartyActClass;
}

CommandCursor* GetWeaponCursor(CommandWork* command, s32 kind) {
    switch (kind) {
    case seq::ACTCLASS_JUMP: return &command->m_JumpCursor;
    case seq::ACTCLASS_HAMMER: return &command->m_HammerCursor;
    case seq::ACTCLASS_PARTY_TECH: return &command->m_PartyTechCursor;
    case seq::ACTCLASS_SUPER_ACTION: return &command->m_SuperActionCursor;
    case seq::ACTCLASS_ITEM: return &command->m_ItemCursor;
    default: return nullptr;
    }
}

/** The move of Yoshi that swallows a foe and spits it at the next: all that hurts an Iron Cleft. */
bool IsGulp(const data::WEAPON* weapon) { return strcmp(weapon->m_Name, "PARTY_WEAPON_PYS_LV1_SHOT") == 0; }

bool HasGulpOnlyPart(const BTLUNIT* unit) {
    for (const UNITPARTS* part = unit->m_Parts; part != nullptr; part = part->m_Next) {
        if (part->m_DefenceAttr[unit::DEFENCE_NORMAL] == unit::DEFENCE_ATTR_IMMUNE_EXCEPT_GULP) {
            return true;
        }
    }
    return false;
}

/** Whether no part of any foe can be hurt by a plain hit now. */
bool AreAllFoesUnhurtable() {
    bool isAny = false;
    for (const BTLUNIT* unit : g_BattleWork->m_Units) {
        for (const UNITPARTS* part = IsFoe(unit) ? unit->m_Parts : nullptr; part != nullptr; part = part->m_Next) {
            isAny = true;
            const s32 kind = part->m_DefenceAttr[unit::DEFENCE_NORMAL];
            if (!(part->m_Attribute & unit::PARTSATTR_Invincible) && kind != unit::DEFENCE_ATTR_IMMUNE &&
                part->m_Defence[unit::DEFENCE_NORMAL] < DEFENCE_BY_DESIGN) {
                return false;
            }
        }
    }
    return isAny;
}

/** The partner whose moves are made for one of the foes, or null. */
const char* GetWantedPartner() {
    const char* wanted = nullptr;
    for (const BTLUNIT* unit : g_BattleWork->m_Units) {
        if (!IsFoe(unit)) {
            continue;
        }
        if (HasGulpOnlyPart(unit)) {
            return "UNITKIND_PARTY_YOSHI";
        }
        for (const UNITPARTS* part = unit->m_Parts; part != nullptr; part = part->m_Next) {
            if (part->m_CounterAttribute & (unit::PARTSATTRCOUNTER_ThornFront | unit::PARTSATTRCOUNTER_ThornSide)) {
                wanted = "UNITKIND_PARTY_NOKOTAROU";  // a shell does not mind spikes
            }
        }
    }
    return wanted;
}

/** The partner to try next, or "": the one made for a foe, else the next one of the list. */
std::string ChoosePartner(CommandWork* command) {
    const s32 count = command->makePartyTable();
    const s32 current = command->m_ChangePartyCursor.m_Index;
    if (const char* wanted = GetWantedPartner()) {
        for (s32 i = 0; i < count; i++) {
            if (command->m_ChangeParty[i].m_Enable && command->m_ChangeParty[i].m_Kind == wanted &&
                s.swaps[wanted] == 0) {
                return wanted;
            }
        }
    }
    for (s32 i = 1; i < count; i++) {
        const CommandParty& party = command->m_ChangeParty[(current + i) % count];
        if (party.m_Enable) {
            return party.m_Kind;
        }
    }
    return "";
}

/** The most health one of the foes can have. */
s32 GetHighestFoeMaxHp() {
    s32 highest = 0;
    for (const BTLUNIT* unit : g_BattleWork->m_Units) {
        if (IsFoe(unit)) {
            highest = std::max(highest, static_cast<s32>(unit->m_MaxHp));
        }
    }
    return highest;
}

/** The health of the foes that can have the most. */
s32 GetStrongestFoeHp() {
    const s32 highest = GetHighestFoeMaxHp();
    s32 hp = 0;
    for (const BTLUNIT* unit : g_BattleWork->m_Units) {
        if (IsFoe(unit) && unit->m_MaxHp == highest) {
            hp += unit->m_Hp;
        }
    }
    return hp;
}

/** A part of the name of the weapon that is to be used whenever it can be (pce_SetBattleWish). */
std::string s_Wish;

/** Tries every weapon of the ring's entry `kind` on every target it can have, and keeps the best in `best`. */
void TryWeapons(CommandWork* command, BTLUNIT* unit, s32 kind, Plan* best) {
    CommandCursor* cursor = GetWeaponCursor(command, kind);
    const CommandCursor saved = *cursor;
    const s32 count = command->makeSelectWeaponTable(kind);
    for (s32 i = 0; i < count; i++) {
        if (!s_Wish.empty() && command->m_Weapons[i].m_Weapon != nullptr) {
            fprintf(stderr, "[battle] could use %s%s\n", command->m_Weapons[i].m_Weapon->m_Name, command->m_Weapons[i].m_Enable ? "" : " (not now)");
        }
        if (!command->m_Weapons[i].m_Enable) {
            continue;
        }
        data::WEAPON* weapon = command->m_Weapons[i].m_Weapon;
        command->selectWeaponDecide(kind, i);
        const WeaponTargetWork& work = g_WeaponTargetWork;
        const bool isMultiple = (weapon->m_TargetFlags & data::WEAPON_TARGET_FLAG_MULTIPLE) != 0;
        f32 total = 0.0f;
        bool isHopeful = false;  // does damage, as far as is known here
        for (s32 k = 0; k < work.m_TargetCount; k++) {
            const WeaponTarget& entry = work.m_Targets[work.m_Order[k]];
            BTLUNIT* target = g_BattleWork->getUnit(entry.m_UnitId);
            UNITPARTS* part = target != nullptr ? target->getParts(entry.m_PartsId) : nullptr;
            f32 score = 0.0f;
            if (part != nullptr && IsFoe(target)) {
                const s32 damage = std::min(GuessDamage(unit, target, part, weapon), std::max(target->m_Hp, 1));
                score = damage;
                isHopeful = isHopeful || damage > 0;
                if (damage > 0 && damage >= target->m_Hp) {
                    score += 1.5f;  // one enemy fewer
                }
                if (damage > 0 && (target->m_Attribute & unit::UNITATTR_Leader)) {
                    score += 0.75f;
                }
                if (damage > 0 && s.isStrongestFirst && target->m_MaxHp == GetHighestFoeMaxHp()) {
                    score += 20.0f;  // for the case that its helpers keep coming back
                }
                if (damage <= 0 && IsGulp(weapon) && HasGulpOnlyPart(target)) {
                    score = 1.0f;
                    isHopeful = true;
                }
                score = std::max(score, 0.05f);  // it can at least be aimed at
            }
            total += score;
            Plan plan;
            plan.isSet = true;
            plan.kind = kind;
            plan.weapon = weapon->m_Name;
            plan.unitId = isMultiple ? -1 : entry.m_UnitId;
            plan.partsId = isMultiple ? -1 : entry.m_PartsId;
            if (isMultiple && k + 1 < work.m_TargetCount) {
                continue;
            }
            plan.score = isMultiple ? total : score;
            if (plan.score <= 0.0f && (s_Wish.empty() || plan.weapon.find(s_Wish) == std::string::npos)) {
                continue;
            }
            const auto failed = s.failures.find(plan.getKey());
            if (kind == seq::ACTCLASS_SUPER_ACTION && s.slowCommands >= 10 && s.used.count(plan.weapon) == 0) {
                // Foes that keep coming back: each special move gets one try, whatever is known of its damage.
                plan.score = std::max(plan.score, 10.0f);
                isHopeful = true;
            }
            if (!isHopeful) {
                // Nothing known helps: every move that can be paid for gets its turn, whatever it costs.
                plan.score = 0.05f / (1.0f + (failed != s.failures.end() ? failed->second : 0)) - 0.0001f * i;
            } else {
                plan.score -= 0.1f * unit->getWeaponCost(weapon) + 0.01f * i;
            }
            if (isHopeful && failed != s.failures.end()) {
                plan.score /= 1.0f + 3.0f * failed->second;
            }
            plan.score = std::max(plan.score, 0.001f);
            if (!s_Wish.empty() && plan.weapon.find(s_Wish) != std::string::npos) {
                plan.score = 1000.0f + (IsFoe(g_BattleWork->getUnit(entry.m_UnitId)) ? 1.0f : 0.0f) - 0.01f * k;
            }
            if (!best->isSet || plan.score > best->score) {
                *best = plan;
            }
        }
    }
    *cursor = saved;
}

/**
 * An item that heals the one of ours that is worst off, when he has a quarter of his HP or less. The smallest that brings
 * him over half is taken, else the strongest.
 */
Plan ChooseHealing(CommandWork* command) {
    Plan best;
    const BTLUNIT* hurt = nullptr;
    for (const BTLUNIT* unit : {g_BattleWork->getMario(), g_BattleWork->getParty()}) {
        if (unit != nullptr && unit->m_Hp > 0 && unit->m_Hp * 4 <= unit->m_MaxHp &&
            (hurt == nullptr || unit->m_Hp * hurt->m_MaxHp < hurt->m_Hp * unit->m_MaxHp)) {
            hurt = unit;
        }
    }
    CommandCursor* cursor = GetWeaponCursor(command, seq::ACTCLASS_ITEM);
    if (hurt == nullptr || cursor == nullptr) {
        return best;
    }
    const CommandCursor saved = *cursor;
    const s32 wanted = hurt->m_MaxHp / 2 - hurt->m_Hp;
    const s32 count = command->makeSelectWeaponTable(seq::ACTCLASS_ITEM);
    s32 bestGain = 0;
    for (s32 i = 0; i < count; i++) {
        const CommandWeapon& entry = command->m_Weapons[i];
        const char* id = entry.m_ItemId;
        const wld::fld::item::ItemData* item = entry.m_Enable && id[0] != '\0' ? wld::fld::data::GetItemData(id) : nullptr;
        const s32 gain = item != nullptr ? item->hpGain : 0;
        const bool isBetter = bestGain >= wanted ? gain >= wanted && gain < bestGain : gain > bestGain;
        if (gain <= 0 || !isBetter) {
            continue;
        }
        command->selectWeaponDecide(seq::ACTCLASS_ITEM, i);
        const WeaponTargetWork& work = g_WeaponTargetWork;
        for (s32 k = 0; k < work.m_TargetCount; k++) {
            const WeaponTarget& target = work.m_Targets[work.m_Order[k]];
            if (g_BattleWork->getUnit(target.m_UnitId) == hurt) {
                bestGain = gain;
                best.isSet = true;
                best.isHealing = true;
                best.kind = seq::ACTCLASS_ITEM;
                best.weapon = entry.m_Weapon->m_Name;
                best.unitId = target.m_UnitId;
                best.partsId = target.m_PartsId;
                break;
            }
        }
    }
    *cursor = saved;
    return s.failures.count(best.getKey()) == 0 ? best : Plan();
}

/** Chooses the unit's command while the ring is open. */
Plan ChooseCommand(CommandWork* command, BTLUNIT* unit) {
    Plan best;
    const s32 count = GetRingCursor(command, unit)->m_Num;
    bool hasOperation = false;
    bool hasLectureEnd = false;
    for (s32 i = 0; i < count; i++) {
        const CommandRingItem& item = command->m_Ring[i];
        if (!item.m_Enable) {
            continue;
        }
        switch (item.m_Kind) {
        case seq::ACTCLASS_JUMP:
        case seq::ACTCLASS_HAMMER:
        case seq::ACTCLASS_PARTY_TECH: TryWeapons(command, unit, item.m_Kind, &best); break;
        case seq::ACTCLASS_ITEM:
            if (IsWantedByPlayer()) {
                const Plan healing = ChooseHealing(command);
                if (healing.isSet) {
                    return healing;
                }
            }
            [[fallthrough]];
        case seq::ACTCLASS_SUPER_ACTION:
            // The Bristles, for one, stop everything that comes near them: only these reach them.
            if (s.idleCommands >= 6 || s.slowCommands >= 10 || !s_Wish.empty()) {
                TryWeapons(command, unit, item.m_Kind, &best);
            }
            break;
        case seq::ACTCLASS_OPERATION: hasOperation = true; break;
        case seq::ACTCLASS_LECTURE_END: hasLectureEnd = true; break;
        }
    }
    if (hasLectureEnd && (s.commands >= 2 || !best.isSet)) {
        Plan plan;
        plan.isSet = true;
        plan.kind = seq::ACTCLASS_LECTURE_END;
        return plan;
    }
    // A foe that nothing hurts may be one to run from (the false Mario before his name is known).
    if (hasOperation && s.idleCommands >= 8 && AreAllFoesUnhurtable()) {
        command->makeOperationTable();
        const s32 num = unit->m_KindId == UNITKIND_MARIO ? command->m_MarioOperation.m_Num : command->m_PartyOperation.m_Num;
        for (s32 i = 0; i < num; i++) {
            if (command->m_Operations[i].m_Enable && command->m_Operations[i].m_Kind == seq::ACT_OPERATION_ESCAPE) {
                Plan plan;
                plan.isSet = true;
                plan.kind = seq::ACTCLASS_OPERATION;
                plan.operation = seq::ACT_OPERATION_ESCAPE;
                return plan;
            }
        }
    }
    // Another partner may do what this one and Mario cannot.
    const char* wanted = GetWantedPartner();
    const bool isWantedAway = s.idleCommands >= 2 && wanted != nullptr && s.swaps[wanted] == 0 &&
                              g_BattleWork->getParty() != nullptr && g_BattleWork->getParty()->m_Kind != wanted;
    if (hasOperation && (s.idleCommands >= s.nextSwap || isWantedAway)) {
        const std::string partner = ChoosePartner(command);
        command->makeOperationTable();
        const s32 num = unit->m_KindId == UNITKIND_MARIO ? command->m_MarioOperation.m_Num : command->m_PartyOperation.m_Num;
        for (s32 i = 0; i < num && !partner.empty() && (s.idleCommands >= s.nextSwap || partner == wanted); i++) {
            if (command->m_Operations[i].m_Enable && command->m_Operations[i].m_Kind == seq::ACT_OPERATION_CHANGE) {
                s.nextSwap = s.idleCommands + SWAP_AGAIN;
                s.swaps[partner]++;
                Plan plan;
                plan.isSet = true;
                plan.kind = seq::ACTCLASS_OPERATION;
                plan.operation = seq::ACT_OPERATION_CHANGE;
                plan.weapon = partner;
                return plan;
            }
        }
    }
    // Nothing to hit, or every hit so far was for nothing: a battle that goes on by itself, or asks for an Appeal.
    if (hasOperation && (!best.isSet || (s.idleCommands >= 4 && s.idleCommands % 5 == 4))) {
        command->makeOperationTable();
        const s32 num = unit->m_KindId == UNITKIND_MARIO ? command->m_MarioOperation.m_Num : command->m_PartyOperation.m_Num;
        const s32 first = s.idleCommands % 10 == 4 ? seq::ACT_OPERATION_APPEAL : seq::ACT_OPERATION_DEFEND;
        for (const s32 wanted : {first, seq::ACT_OPERATION_APPEAL, seq::ACT_OPERATION_DEFEND, seq::ACT_OPERATION_WAKEUP,
                                 seq::ACT_OPERATION_NO_ACT}) {
            for (s32 i = 0; i < num; i++) {
                if (command->m_Operations[i].m_Enable && command->m_Operations[i].m_Kind == wanted) {
                    Plan plan;
                    plan.isSet = true;
                    plan.kind = seq::ACTCLASS_OPERATION;
                    plan.operation = wanted;
                    return plan;
                }
            }
        }
    }
    if (best.isSet) {
        return best;
    }
    // A lesson that wants a special move, or whatever else is left.
    for (const s32 kind : {seq::ACTCLASS_SUPER_ACTION, seq::ACTCLASS_JUMP, seq::ACTCLASS_HAMMER, seq::ACTCLASS_PARTY_TECH,
                           seq::ACTCLASS_GUARD, seq::ACTCLASS_SUPER_GUARD}) {
        for (s32 i = 0; i < count; i++) {
            if (!command->m_Ring[i].m_Enable || command->m_Ring[i].m_Kind != kind) {
                continue;
            }
            Plan plan;
            plan.kind = kind;
            if (GetWeaponCursor(command, kind) == nullptr) {
                plan.isSet = true;
                return plan;
            }
            const s32 weapons = command->makeSelectWeaponTable(kind);
            for (s32 k = 0; k < weapons; k++) {
                if (command->m_Weapons[k].m_Enable) {
                    plan.isSet = true;
                    plan.weapon = command->m_Weapons[k].m_Weapon->m_Name;
                    return plan;
                }
            }
        }
    }
    return best;
}

// ---------------------------------------------------------------------------------------------------------------------
// The menus
// ---------------------------------------------------------------------------------------------------------------------

/** Moves a cursor to `wanted` with the keys for back and on, then presses A. */
void Steer(const CommandCursor& cursor, s32 wanted, u32 back, u32 on) {
    if (cursor.m_Index == wanted) {
        s.hands.tap(BTLPAD_A);
    } else {
        s.hands.tap(cursor.m_Index < wanted ? on : back);
    }
}

void PlayRing(CommandWork* command, BTLUNIT* unit) {
    if (g_BattleWork->m_BattleFlags & BATTLEFLAG_LECTURE_ATTACK_AUDIENCE) {
        s.hands.tap(BTLPAD_X, 20);  // the lesson on the audience: X as someone is about to throw something
        return;
    }
    if (!BtlIsCommandInputReady()) {
        return;
    }
    if (!s.plan.isSet) {
        s.plan = ChooseCommand(command, unit);
        if (!s.plan.isSet) {
            return;
        }
    }
    const CommandCursor& cursor = *GetRingCursor(command, unit);
    for (s32 i = 0; i < cursor.m_Num; i++) {
        if (command->m_Ring[i].m_Kind == s.plan.kind) {
            Steer(cursor, i, BTLPAD_PAD_LEFT, BTLPAD_PAD_RIGHT);
            return;
        }
    }
    s.plan = Plan();
}

void PlayWeapons(CommandWork* command) {
    const CommandCursor* cursor = GetWeaponCursor(command, command->m_ActKind);
    if (cursor == nullptr || command->m_ActKind != s.plan.kind) {
        s.hands.tap(BTLPAD_B);
        return;
    }
    for (s32 i = 0; i < cursor->m_Num; i++) {
        const data::WEAPON* weapon = command->m_Weapons[i].m_Weapon;
        if (weapon != nullptr && s.plan.weapon == weapon->m_Name) {
            if (!command->m_Weapons[i].m_Enable) {
                break;
            }
            Steer(*cursor, i, BTLPAD_PAD_UP, BTLPAD_PAD_DOWN);
            return;
        }
    }
    s.failures[s.plan.getKey()] += 5;
    s.plan = Plan();
    s.hands.tap(BTLPAD_B);
}

void PlayTargets() {
    const WeaponTargetWork& work = g_WeaponTargetWork;
    const bool isSingle = work.m_Weapon != nullptr && (work.m_Weapon->m_TargetFlags & data::WEAPON_TARGET_FLAG_SINGLE);
    if (isSingle && s.plan.isSet && s.plan.unitId >= 0 && work.m_Current < work.m_TargetCount &&
        s.targetTaps < 5 * 2 * WEAPON_TARGET_MAX) {
        const WeaponTarget& target = work.m_Targets[work.m_Order[work.m_Current]];
        if (target.m_UnitId != s.plan.unitId || target.m_PartsId != s.plan.partsId) {
            s.targetTaps++;
            s.hands.tap(BTLPAD_PAD_RIGHT);
            return;
        }
    }
    s.hands.tap(BTLPAD_A);
}

void PlayOperations(CommandWork* command, const BTLUNIT* unit) {
    const CommandCursor& cursor = unit->m_KindId == UNITKIND_MARIO ? command->m_MarioOperation : command->m_PartyOperation;
    for (s32 i = 0; i < cursor.m_Num; i++) {
        if (command->m_Operations[i].m_Kind == s.plan.operation) {
            Steer(cursor, i, BTLPAD_PAD_UP, BTLPAD_PAD_DOWN);
            return;
        }
    }
    s.hands.tap(BTLPAD_B);
}

void PlayPartners(CommandWork* command) {
    const CommandCursor& cursor = command->m_ChangePartyCursor;
    for (s32 i = 0; i < cursor.m_Num; i++) {
        if (command->m_ChangeParty[i].m_Enable && command->m_ChangeParty[i].m_Kind == s.plan.weapon) {
            Steer(cursor, i, BTLPAD_PAD_UP, BTLPAD_PAD_DOWN);
            return;
        }
    }
    s.plan = Plan();
    s.hands.tap(BTLPAD_B);
}

void PlayMenu() {
    CommandWork* command = g_BattleWork->m_Command;
    BTLUNIT* unit = g_BattleWork->getUnit(g_BattleWork->m_AttackUnitId);
    if (unit == nullptr) {
        return;
    }
    switch (command->m_State) {
    case COMMAND_STATE_RING: s.targetTaps = 0; PlayRing(command, unit); break;
    case COMMAND_STATE_AUDIENCE_LECTURE: s.hands.tap(BTLPAD_X, 20); break;
    case COMMAND_STATE_WEAPON: PlayWeapons(command); break;
    case COMMAND_STATE_TARGET: PlayTargets(); break;
    case COMMAND_STATE_OPERATION: PlayOperations(command, unit); break;
    case COMMAND_STATE_PARTY: PlayPartners(command); break;
    case COMMAND_STATE_MULTI_ITEM:
    case COMMAND_STATE_MONOSIRI_SELECT: s.hands.tap(BTLPAD_B); break;
    case COMMAND_STATE_RING_ERROR:
    case COMMAND_STATE_WEAPON_ERROR:
    case COMMAND_STATE_OPERATION_ERROR:
    case COMMAND_STATE_MONOSIRI_ERROR:
    case COMMAND_STATE_MULTI_ITEM_ERROR:
        if (s.plan.isSet) {
            s.failures[s.plan.getKey()] += 5;
            s.plan = Plan();
        }
        s.hands.tap(BTLPAD_A);
        break;
    case COMMAND_STATE_MULTI_ITEM_CANCEL: s.hands.tap(BTLPAD_A); break;
    }
}

/** Notes a command as it is settled: what it is, and whether the last one did anything. */
void SayCommand() {
    const BTLUNIT* unit = g_BattleWork->getUnit(g_BattleWork->m_AttackUnitId);
    const Plan& plan = s.plan;
    const BTLUNIT* target = plan.unitId >= 0 ? g_BattleWork->getUnit(plan.unitId) : nullptr;
    static const char* const KINDS[] = {"jump", "hammer", "item", "items", "special", "operation", "move", "swap", "partner",
                                        "", "", "", "end lesson", "guard", "superguard"};
    static const char* const OPERATIONS[] = {"change", "charge", "super charge", "run", "appeal", "defend", "nothing", "wake up"};
    const bool isKnown = plan.isSet && plan.kind >= 0 && plan.kind < 15;
    s.commands++;
    s.commandFrames = 0.0;
    if (target != nullptr && plan.score > 0.0f && plan.score < 0.2f) {
        for (const UNITPARTS* part = target->m_Parts; part != nullptr; part = part->m_Next) {
            SAY("  %s part %d: attributes %x, counters %x, defence %d (kind %d)", Shorten(target->m_Kind), part->getId(),
                part->m_Attribute, part->m_CounterAttribute, part->m_Defence[unit::DEFENCE_NORMAL],
                part->m_DefenceAttr[unit::DEFENCE_NORMAL]);
        }
    }
    SAY("turn %d, %s: %s %s%s%s%s; foes %s", g_BattleWork->m_Turn, unit != nullptr ? Shorten(unit->m_Kind) : "?",
        isKnown ? KINDS[plan.kind] : "(not ours)",
        plan.operation == seq::ACT_OPERATION_CHANGE ? Shorten(plan.weapon)
        : plan.operation >= 0 && plan.operation < 8 ? OPERATIONS[plan.operation] : plan.weapon.c_str(),
        target != nullptr ? " on " : "", target != nullptr ? Shorten(target->m_Kind) : "",
        plan.score > 0.0f && plan.score < 0.2f ? " (no damage expected)" : "", ListUnits(true).c_str());
    s.lastKey = plan.isHealing ? "" : plan.getKey();
    s.used.insert(plan.weapon);
    s.lastFoeHp = GetFoeHp();
    s.plan = Plan();
}

/** As the next command starts: what the last one was good for. */
void JudgeLastCommand() {
    if (s.lastKey.empty()) {
        return;
    }
    const long foeHp = GetFoeHp();
    s.slowCommands = s.bestFoeHp == 0 || foeHp < s.bestFoeHp ? 0 : s.slowCommands + 1;
    s.bestFoeHp = s.slowCommands == 0 ? foeHp : s.bestFoeHp;
    if (s.slowCommands > 0 && s.slowCommands % 10 == 0) {
        const s32 hp = GetStrongestFoeHp();
        s.isStrongestFirst = !s.isStrongestFirst || hp < s.strongestHp;  // kept for as long as it helps
        s.strongestHp = hp;
    }
    if (foeHp == s.lastFoeHp) {
        s.failures[s.lastKey]++;
        s.idleCommands++;
    } else {
        s.failures.erase(s.lastKey);
        s.idleCommands = 0;
        s.nextSwap = SWAP_FIRST;
    }
    s.lastKey.clear();
}

// ---------------------------------------------------------------------------------------------------------------------
// The action commands
// ---------------------------------------------------------------------------------------------------------------------

/** Plays the action command that is up; false when it is none of those known here. */
bool PlayActionCommand(ACWork* ac) {
    Hands& hands = s.hands;
    if (GetOptions().autoBattle == PLAYS_NO_COMMANDS) {
        return true;
    }
    const auto main = ac->m_MainFunc;
    const bool isRunning = ac->m_Step >= AC_STEP_START && ac->m_Result == ac::ACSTATUS_WAIT;
    if (main == ac::TimingAMain) {
        return true;  // pce_BattlePressTimingA
    }
    if (main == ac::TimingWideMain) {
        const f32 time = ac->m_TimingWideTime;
        if (ac->m_TimingWideKeyMode == 1) {
            if (isRunning && time >= ac->m_Params[2]) {
                hands.tap(ac->m_TimingWideKey);
            }
        } else if (ac->m_Result == ac::ACSTATUS_WAIT && time < ac->m_Params[2] &&
                   (ac->m_Params[0] != ac::ACTIMINGWIDE_INPUTTYPE_STICK_LEFT_RELEASE_INPUT_WAIT || isRunning)) {
            hands.hold(ac->m_TimingWideKey);
        }
        return true;
    }
    if (main == ac::KeepLeftMain) {
        if (ac->m_Step >= AC_STEP_READY && ac->m_Result == ac::ACSTATUS_WAIT &&
            ac->m_KeepLeftLights <= ac->m_Params[ac::ACPARAM_STICKKEEPLEFT_COUNT_MAX]) {
            hands.hold(BTLPAD_STICK_LEFT);
        }
        return true;
    }
    if (main == ac::RepeatDlyMain) {
        if (ac->m_Step >= AC_STEP_READY) {
            hands.hold(ac->m_MashWaitKey);
        }
        if (isRunning) {
            hands.tap(ac->m_MashKey, 1);
        }
        return true;
    }
    if (main == ac::RepeatDlyLvMain) {
        if (ac->m_Step >= AC_STEP_READY) {
            hands.hold(ac->m_RepeatLvWaitKey);
        }
        const bool isFullBad = (ac->m_Flag & ac::ACFLAG_REPEATEDLY_LV_AC100_PENALTY) != 0;
        if (isRunning && !(isFullBad && ac->m_RepeatLvGauge > 90.0f)) {
            hands.tap(ac->m_RepeatLvKey, 1);
        }
        return true;
    }
    if (main == ac::GaugeTimingMain) {
        const bool isIn = isRunning && ac->m_StickHeld && ac->m_StickTime > 0.0f;
        if (ac->m_StickReleased == 0) {
            if (ac->m_Result == ac::ACSTATUS_WAIT && !isIn) {
                hands.hold(ac->m_StickKey);
            }
        } else if (isIn) {
            hands.tap(ac->m_StickKey);
        }
        return true;
    }
    if (main == ac::GaugeTiming2Main) {
        const f32 rate = ac->m_TimingDuration > 0 ? 100.0f / ac->m_TimingDuration : 0.0f;
        for (s32 i = 0; isRunning && i < ac->m_Params[2] && i < 8; i++) {
            if (ac->m_TimingKeyResult[i] == 0) {
                if (ac->m_TimingGauge + 1.5f * rate >= ac->m_TimingKeyPos[i]) {
                    hands.tap(ac->m_TimingKey, 1);
                }
                break;
            }
        }
        return true;
    }
    if (main == ac::PendulumCraneTimingMain) {
        if (isRunning && ac->m_PendulumTime > 10.0f && ac->m_OutputParams[ac::ACOUTPUTPARAM_PENDULUMCRANETIMING_HP] > 7) {
            hands.tap(ac->m_PendulumKey);
        }
        return true;
    }
    if (main == ac::AirGaugeMain) {
        // The gauge rises most while A has been held from 20 to 40 frames.
        if (isRunning && ac->m_AirHoldTime < 55.0f) {
            hands.hold(BTLPAD_A);
        }
        return true;
    }
    if (main == ac::ButtonDownMain) {
        for (s32 i = 0; isRunning && i < ac->m_Params[2] && i < 13; i++) {
            if (ac->m_ButtonDownKeys[i] != 0 && ac->m_ButtonDownResults[i] == 0) {
                hands.tap(ac->m_ButtonDownKeys[i], 4);
                break;
            }
        }
        return true;
    }
    if (main == ac::PowerGaugeMain) {
        const bool isIn = isRunning && ac->m_PowerGauge >= std::min(ac->m_Params[4] + 1, 100);
        if (ac->m_PowerHoldMode == 0) {
            if (ac->m_Result == ac::ACSTATUS_WAIT && ac->m_Step >= AC_STEP_READY && !(isIn && ac->m_PowerStep == 1)) {
                hands.hold(ac->m_PowerKeys);
            }
        } else if (isIn) {
            hands.tap(ac->m_PowerKeys);
        }
        return true;
    }
    if (main == ac::PowerGaugeLv2Main) {
        if (isRunning && ac->m_PowerLv2Held) {
            hands.hold(ac->m_PowerLv2Key);
        }
        return true;
    }
    if (main == ac::SignalTimingMain) {
        if (isRunning && ac->m_SignalInWindow && ac->m_SignalJudged == 0) {
            hands.tap(ac->m_SignalCurrentKey);
        }
        return true;
    }
    if (main == ac::ShotMain) {
        if (isRunning && ac->m_OutputParams[ac::ACOUTPUTPARAM_SHOT_TRIGGER] == 0) {
            hands.tap(BTLPAD_A, 10);
        }
        return true;
    }
    if (main == ac::ShotTargetMain) {
        if (isRunning) {
            const f32 speed = std::max(ac->m_Params[5], 1) / 1000.0f;  // how far a frame moves for a unit of the stick
            const auto toStick = [speed](f32 distance) {
                return std::min(std::max(distance / speed / 2.0f / 100.0f, -1.0f), 1.0f);
            };
            hands.stick(toStick(ac->m_ShotTargetPos.get_x() - ac->m_ShotCursorPos.get_x()),
                        toStick(ac->m_ShotTargetPos.get_y() - ac->m_ShotCursorPos.get_y()));
        }
        return true;
    }
    if (main == ac::MonosiriTargetMain) {
        if (isRunning && ac->m_MonosiriTargetEffect) {
            hands.tap(BTLPAD_A);
        }
        return true;
    }
    return false;
}

const char* GetActionCommandName(const ACWork* ac) {
    const auto main = ac->m_MainFunc;
    return main == ac::TimingAMain ? "timing A" : main == ac::TimingWideMain ? "timing wide" :
           main == ac::KeepLeftMain ? "hold left" : main == ac::RepeatDlyMain ? "mash" :
           main == ac::RepeatDlyLvMain ? "mash levels" : main == ac::GaugeTimingMain ? "gauge" :
           main == ac::GaugeTiming2Main ? "gauge marks" : main == ac::PendulumCraneTimingMain ? "pendulum" :
           main == ac::AirGaugeMain ? "air gauge" : main == ac::ButtonDownMain ? "button row" :
           main == ac::PowerGaugeMain ? "power gauge" : main == ac::PowerGaugeLv2Main ? "power gauge 2" :
           main == ac::SignalTimingMain ? "signals" : main == ac::ShotMain ? "shot" :
           main == ac::ShotTargetMain ? "aim" : main == ac::MonosiriTargetMain ? "tattle" : "unknown";
}

// ---------------------------------------------------------------------------------------------------------------------
// The rest of a battle
// ---------------------------------------------------------------------------------------------------------------------

/** Whether a message waits for a key or offers a choice. */
bool IsMessageWaiting() {
    if (hud::g_MessageWindowManager == nullptr) {
        return false;
    }
    for (const hud::MessageWindow& window : hud::g_MessageWindowManager->m_Windows) {
        if ((window.m_Flags & hud::MessageWindow::FLAG_OPEN) &&
            (window.m_Request == hud::MessageWindow::REQUEST_KEY_WAIT || window.m_Selector != nullptr)) {
            return true;
        }
    }
    return false;
}

/**
 * Answers a choice as PCE_CHOICE wants it ("LABEL:N,*:N", 0 the first option); false when there is none. A choice that
 * comes back takes the next option each time, so that a teacher's list of lessons is gone through to its end.
 */
bool PlayChoice() {
    if (hud::g_MessageWindowManager == nullptr) {
        return false;
    }
    for (const hud::MessageWindow& window : hud::g_MessageWindowManager->m_Windows) {
        const hud::Selector* selector = window.m_Selector;
        if (selector == nullptr || selector->m_State != hud::Selector::STATE_CHOOSE || selector->m_Cells.empty()) {
            continue;
        }
        if (!s.isInChoice) {
            s.isInChoice = true;
            s.choiceRow = -1;
            std::stringstream rules(getenv("PCE_CHOICE") != nullptr ? getenv("PCE_CHOICE") : "");
            for (std::string rule; std::getline(rules, rule, ',');) {
                const size_t colon = rule.rfind(':');
                const std::string label = rule.substr(0, colon);
                if (colon != std::string::npos && (label == "*" || selector->m_Label.find(label) != std::string::npos)) {
                    s.choiceRow = atoi(rule.c_str() + colon + 1);
                    break;
                }
            }
            const s32 rows = static_cast<s32>(selector->m_Cells.size());
            const int times = s.choices[selector->m_Label]++;
            s.choiceRow = std::min(s.choiceRow >= 0 ? s.choiceRow : times, rows - 1);
            SAY("choice %s: option %d of %d", selector->m_Label.c_str(), s.choiceRow, rows);
        }
        if (selector->m_Opened && !selector->m_Answered) {
            const s32 row = selector->m_CursorRow;
            s.hands.tap(row < s.choiceRow ? BTLPAD_STICK_DOWN : row > s.choiceRow ? BTLPAD_STICK_UP : BTLPAD_A, 6);
        }
        return true;
    }
    s.isInChoice = false;
    return false;
}

/** The level-up: badge points first, as they are what a long run needs least luck with. */
void PlayLevelUp() {
    CommandWork* command = g_BattleWork->m_Command;
    const pouch::PouchData* data = pouch::g_PouchData;
    const s32 wanted = data->maxBp < pce_GetStatCap(PCE_STAT_BP) ? wld::btl::ui::LEVEL_UP_SELECT_BP
                       : data->maxHpBase < pce_GetStatCap(PCE_STAT_HP) ? wld::btl::ui::LEVEL_UP_SELECT_HP
                                                                        : wld::btl::ui::LEVEL_UP_SELECT_FP;
    const CommandCursor cursor = {command->m_LvupStatusCursor, 0, command->m_LvupStatusNum};
    Steer(cursor, wanted, BTLPAD_PAD_LEFT, BTLPAD_PAD_RIGHT);
}

void Play() {
    BattleWork* wp = g_BattleWork;
    const bool isInCommand = wp->m_SeqStage == BATTLE_STAGE_TURN && wp->m_SeqAct == BTLSEQ_ACT_COMMAND_INPUT &&
                             (wp->m_BattleFlags & BATTLEFLAG_COMMAND) != 0;
    if (isInCommand != s.isInCommand) {
        s.isInCommand = isInCommand;
        if (isInCommand) {
            JudgeLastCommand();
        } else if (wp->m_Command->m_State == COMMAND_STATE_DECIDED) {
            SayCommand();
        }
    }
    ACWork* ac = wp->m_AC;
    const void* acMain = reinterpret_cast<const void*>(ac->m_MainFunc);
    if (GetOptions().autoBattle >= 2 && acMain != s.acMain) {
        if (acMain != nullptr) {
            SAY("action command: %s", GetActionCommandName(ac));
        } else {
            SAY("action command over: result %d", ac->m_ResultAC);
        }
    }
    s.acMain = acMain;

    if (PlayChoice()) {
    } else if (IsMessageWaiting()) {
        s.hands.tap(BTLPAD_A, 6);
    } else if (isInCommand) {
        PlayMenu();
    } else if (ac->m_MainFunc != nullptr && PlayActionCommand(ac)) {
    } else if (wp->m_SeqStage == BATTLE_STAGE_END && wp->m_SeqEnd == BTLSEQ_END_LEVEL_UP_CURTAIN) {
        // The curtain's script waits for a direction, the first choice; PlayLevelUp then goes on from there.
        static const u32 KEYS[] = {BTLPAD_STICK_RIGHT, BTLPAD_STICK_UP, BTLPAD_STICK_LEFT, BTLPAD_STICK_DOWN};
        s.hands.tap(KEYS[static_cast<int>(s.stillFrames / 60.0) % 4], 10);
    } else if (wp->m_SeqStage == BATTLE_STAGE_END && wp->m_SeqEnd == BTLSEQ_END_LEVEL_UP_SELECT) {
        PlayLevelUp();
    } else if (wp->m_SeqStage == BATTLE_STAGE_END || ac->m_MainFunc != nullptr) {
        s.hands.tap(BTLPAD_A, 10);
    } else if (s.stillFrames > 120.0) {
        // A script that waits for a key of its own: the lessons on guarding ask for B, others for Y or X.
        static const u32 KEYS[] = {BTLPAD_A, BTLPAD_B, BTLPAD_Y, BTLPAD_X};
        s.hands.tap(KEYS[static_cast<int>(s.stillFrames / 60.0) % 4], 10);
    }
    s.hands.flush();
}

// ---------------------------------------------------------------------------------------------------------------------
// The stall guard
// ---------------------------------------------------------------------------------------------------------------------

/** A number that changes when anything a battle consists of does. */
u64 GetSignature() {
    const BattleWork* wp = g_BattleWork;
    u64 hash = 14695981039346656037ull;
    const auto add = [&hash](u64 value) { hash = (hash ^ value) * 1099511628211ull; };
    for (const s32 step : {wp->m_SeqStage, wp->m_SeqInit, wp->m_SeqFirstAct, wp->m_SeqTurn, wp->m_Phase, wp->m_SeqMove,
                           wp->m_SeqEnd, wp->m_Turn, wp->m_AttackUnitId}) {
        add(step);
    }
    // A command that keeps being cancelled is no progress: the menu's states are left out.
    add(wp->m_SeqAct);
    for (const BTLUNIT* unit : wp->m_Units) {
        add(unit != nullptr ? unit->m_Hp * 64 + unit->m_Id + 1 : 0);
    }
    if (hud::g_MessageWindowManager != nullptr) {
        for (const hud::MessageWindow& window : hud::g_MessageWindowManager->m_Windows) {
            if ((window.m_Flags & hud::MessageWindow::FLAG_OPEN) && window.m_Owner != nullptr && *window.m_Owner != nullptr) {
                add((*window.m_Owner)->m_Page + 100);
                add(reinterpret_cast<uintptr_t>((*window.m_Owner)->m_Label));
            }
        }
    }
    return hash;
}

void SayStuck(const char* why) {
    const BattleWork* wp = g_BattleWork;
    const BTLUNIT* unit = g_BattleWork->getUnit(wp->m_AttackUnitId);
    SAY("STUCK (%s): turn %d, stage %d, first %x, turn step %x, phase %x, move %x, act %x, end %x, menu %x (act kind %d), "
        "acting %s, flags %x/%x, action command %s step %d",
        why, wp->m_Turn, wp->m_SeqStage, wp->m_SeqFirstAct, wp->m_SeqTurn, wp->m_Phase, wp->m_SeqMove, wp->m_SeqAct,
        wp->m_SeqEnd, wp->m_Command->m_State, wp->m_Command->m_ActKind, unit != nullptr ? Shorten(unit->m_Kind) : "none",
        wp->m_BattleFlags, wp->m_BattleFlags2, wp->m_AC->m_MainFunc != nullptr ? GetActionCommandName(wp->m_AC) : "none",
        wp->m_AC->m_Step);
    SAY("  units: %s", ListUnits(false).c_str());
    if (hud::g_MessageWindowManager != nullptr) {
        for (const hud::MessageWindow& window : hud::g_MessageWindowManager->m_Windows) {
            if ((window.m_Flags & hud::MessageWindow::FLAG_OPEN) && window.m_Owner != nullptr && *window.m_Owner != nullptr) {
                const char* label = (*window.m_Owner)->m_Label;
                SAY("  message %s, request %d", label != nullptr ? label : "?", window.m_Request);
            }
        }
    }
    pce_ListScripts();
    if (getenv("PCE_BATTLE") != nullptr) {
        _exit(7);  // the next battle gets a new game
    }
}

void GuardAgainstStalls() {
    const u64 signature = GetSignature();
    if (signature != s.signature) {
        s.signature = signature;
        s.stillFrames = 0.0;
        s.nextStuck = STUCK_SECONDS * 60.0;
    }
    s.stillFrames += pouch::g_PouchData->fieldTimeStep;
    if (s.stillFrames >= s.nextStuck) {
        char why[64];
        snprintf(why, sizeof(why), "nothing for %d s", static_cast<int>(s.stillFrames / 60.0));
        SayStuck(why);
        s.nextStuck += STUCK_SECONDS * 60.0;
    }
    // A script that goes round in circles without letting us act.
    s.commandFrames += pouch::g_PouchData->fieldTimeStep;
    if (s.commandFrames >= LONELY_SECONDS * 60.0) {
        s.commandFrames = 0.0;
        SayStuck("no command for long");
    }
    if (s.commands >= s.saidStuckAt + STUCK_COMMANDS) {
        s.saidStuckAt = s.commands;
        SayStuck((std::to_string(s.commands) + " commands").c_str());
    }
}

/** PCE_GOD: HP and FP are filled up as our side gets its turn, or on the field. */
void FillUp(bool isInBattle) {
    pouch::PouchData* data = pouch::g_PouchData;
    if (data == nullptr) {
        return;
    }
    if (!isInBattle) {
        data->hp = data->maxHp;
        data->fp = data->maxFp;
        for (pouch::PouchParty& party : data->party) {
            party.hp = party.maxHp;
        }
        return;
    }
    if (g_BattleWork->m_SeqStage != BATTLE_STAGE_TURN || g_BattleWork->m_SeqAct != BTLSEQ_ACT_COMMAND_INPUT) {
        return;
    }
    for (BTLUNIT* unit : g_BattleWork->m_Units) {
        if (IsOurs(unit) && unit->m_Hp > 0) {
            unit->m_Hp = unit->m_MaxHp;
            unit->m_Fp = unit->m_MaxFp;
        }
    }
}

// ---------------------------------------------------------------------------------------------------------------------
// Battles by name
// ---------------------------------------------------------------------------------------------------------------------

/** Whether Mario stands on the field and can walk. */
bool IsFieldFree() {
    const wld::fld::Manager* field = wld::fld::g_Manager;
    if (field == nullptr || field->m_StateManager == nullptr || field->m_StateManager->m_Current == nullptr ||
        field->m_StateManager->m_Current->m_Id != wld::fld::STATE_FIELD_MAIN || field->isBattle() ||
        wld::fld::player::g_Manager == nullptr) {
        return false;
    }
    for (wld::chr::Chr& chr : wld::fld::player::g_Manager->m_ChrList) {
        return static_cast<wld::fld::player::Player&>(chr).isFree();
    }
    return false;
}

s32 s_FirstStrike = 0;  // FIRSTATTACK_*, for the next battle only

/** Begins the battle that is set for `npc`, as btl::Start of a map's script does. */
void EnterBattle(wld::fld::npc::Npc* npc) {
    using namespace wld::fld::npc;
    wld::fld::npc::Manager* npcs = wld::fld::npc::g_Manager;
    pouch::PouchData* data = pouch::g_PouchData;
    npcs->entryBattle(npc, s_FirstStrike != FIRSTATTACK_NOTHING ? ENCOUNTTYPE_MONSTER_ATTACK : ENCOUNTTYPE_NULL, s_FirstStrike, ENCOUNTFLAG_NO_DEAD);
    s_FirstStrike = FIRSTATTACK_NOTHING;
    npcs->m_BattleNpc = NpcHandle(npc);
    npc->m_BattleStarted = true;
    data->encount.entry.handle = NpcHandle(npc);
    data->encount.battleInfo.m_Result = BATTLERESULT_NO_RESULT;
    if (const s32 points = GetNumber("PCE_STAR_POINTS")) {
        data->starPoint = static_cast<s16>(points);
    }
    wld::fld::g_Manager->m_BattleStarting = true;
}

/** PCE_BATTLE: the battles of the list one after another, each as btl::Start of a map's script begins it. */
void StartWantedBattle() {
    static std::vector<std::string> list = [] {
        std::vector<std::string> names;
        std::stringstream stream(getenv("PCE_BATTLE") != nullptr ? getenv("PCE_BATTLE") : "");
        for (std::string name; std::getline(stream, name, ',');) {
            names.push_back(name);
        }
        return names;
    }();
    static size_t next = 0;
    static int freeFrames = 0;
    if (list.empty()) {
        return;
    }
    freeFrames = IsFieldFree() ? freeFrames + 1 : 0;
    if (freeFrames < 60) {
        return;
    }
    freeFrames = 0;
    if (next >= list.size()) {
        SAY("all of PCE_BATTLE done");
        _exit(0);
    }
    using namespace wld::fld::npc;
    wld::fld::npc::Manager* npcs = wld::fld::npc::g_Manager;
    Npc* npc = nullptr;
    for (wld::chr::Chr& chr : npcs->m_ChrList) {
        npc = static_cast<Npc*>(&chr);
        break;
    }
    if (npc == nullptr) {
        SAY("PCE_BATTLE needs a map with a character on it");
        _exit(6);
    }
    const std::string& name = list[next++];
    npc->setBattleSetIdDirect(name);
    if (npc->m_BattleSetData.m_Group == nullptr) {
        SAY("PCE_BATTLE: no battle is called %s", name.c_str());
        return;
    }
    SAY("PCE_BATTLE: %s", name.c_str());
    EnterBattle(npc);
}

/** For the player who wants only the action commands played: every button is his but while one is up. */
void PlayOnlyActionCommands() {
    static bool s_IsPlaying = false;
    bool isPlaying = false;
    if (pce_PlaysActionCommands() && pce_IsBattleOn()) {
        ACWork* ac = g_BattleWork->m_AC;
        // Once it is judged, the buttons are needed for the stylish move.
        if (ac->m_MainFunc != nullptr && ac->m_MainFunc != ac::TimingAMain && ac->m_Result == ac::ACSTATUS_WAIT && IsOurs(ac->m_Unit)) {
            isPlaying = PlayActionCommand(ac);
        }
    }
    if (isPlaying) {
        s.hands.flush();
    } else if (s_IsPlaying) {
        s.hands.letGo();
    }
    s_IsPlaying = isPlaying;
}

}  // namespace

/** Starts the battle called `name` with the map's first character; a loss leads back to the field, or to Game Over if it is final. False: it can't. */
void pce_SetFirstStrike(s32 kind) { s_FirstStrike = kind; }

bool pce_StartBattle(const char* name, bool isLossFinal) {
    wld::fld::npc::Npc* npc = nullptr;
    if (wld::fld::npc::g_Manager != nullptr && IsFieldFree()) {
        for (wld::chr::Chr& chr : wld::fld::npc::g_Manager->m_ChrList) {
            npc = static_cast<wld::fld::npc::Npc*>(&chr);
            break;
        }
    }
    if (npc == nullptr) {
        SAY("no battle now: Mario isn't free, or nobody is on the map");
        return false;
    }
    const std::string area = name;
    data::LoadMapDispos(area.substr(0, area.find('_')).c_str());
    npc->m_BattleSetData.m_Group = nullptr;
    npc->setBattleSetIdDirect(name);
    if (npc->m_BattleSetData.m_Group == nullptr) {
        SAY("no battle is called %s", name);
        return false;
    }
    if (isLossFinal) {
        npc->m_BattleSetData.m_Flags &= ~BATTLESET_FLAG_LOSS_ALLOWED;
    } else {
        npc->m_BattleSetData.m_Flags |= BATTLESET_FLAG_LOSS_ALLOWED;
    }
    EnterBattle(npc);
    return true;
}

/** Changes PCE_AUTO_BATTLE, PCE_GOD and PCE_GOD_POWER while the game runs. */
void pce_SetBattlePlayer(int autoBattle, bool god, int power) {
    Options& options = GetOptions();
    options.autoBattle = autoBattle;
    options.god = god;
    options.power = power;
    if (autoBattle == 0 && s.isOn) {
        s.hands.letGo();
    }
}

bool pce_IsBattleOn() { return g_BattleWork != nullptr && g_BattleWork->m_Active; }

void pce_BattleFrame() {
    StartWantedBattle();
    const Options& options = GetOptions();
    if (!IsPlaying()) {
        PlayOnlyActionCommands();
    }
    if (!IsPlaying() && !options.god) {
        if (s.isOn) {
            // It was switched off in the middle of a battle.
            s.hands.letGo();
            s = State();
        }
        return;
    }
    const bool isOn = pce_IsBattleOn();
    if (options.god) {
        FillUp(isOn);
    }
    if (!isOn) {
        if (s.isOn) {
            static const char* const RESULTS[] = {"no result", "won", "won without a battle", "LOST", "escaped", "interrupted"};
            SAY("over: %s, %d turns, %d commands; level %d, HP %d, FP %d, BP %d", s.result >= 0 && s.result < 6 ? RESULTS[s.result] : "?",
                s.turns, s.commands, pouch::g_PouchData->level, pouch::g_PouchData->maxHp, pouch::g_PouchData->maxFp,
                pouch::g_PouchData->maxBp);
            s.hands.letGo();
            s = State();
        }
        return;
    }
    const BattleWork* wp = g_BattleWork;
    if (!s.isOn) {
        // The units are there once the set-up is done.
        if (wp->m_SeqStage == BATTLE_STAGE_INIT || wp->m_FieldBattleInfo == nullptr) {
            return;
        }
        s = State();
        s.isOn = true;
        const BattleSetData* set = wp->m_FieldBattleInfo->m_SetData;
        SAY("start: %s; %s", set != nullptr && set->m_Group != nullptr ? set->m_Group->m_Id : "?", ListUnits(false).c_str());
    }
    s.result = wp->m_FieldBattleInfo->m_Result;
    s.turns = wp->m_Turn;
    GuardAgainstStalls();
    if (IsPlaying()) {
        Play();
    }
}

void pce_BattlePressTimingA() {
    ACWork* ac = g_BattleWork->m_AC;
    // A chain of jumps goes on for as long as A is pressed in time: it has to end some time.
    if ((!IsPlaying() && !pce_PlaysActionCommands()) || !IsOurs(ac->m_Unit) || ac->m_ResultCountAC >= 10 ||
        GetOptions().autoBattle == PLAYS_NO_COMMANDS) {
        pce_JumpIsJudged();
        return;
    }
    u32* trigger = g_BtlPads[0].m_Trigger;
    for (s32 i = 0; i < BTL_PAD_HISTORY && i <= std::max(ac->m_Params[1], 20); i++) {
        trigger[i] &= ~BTLPAD_A;
    }
    trigger[0] |= BTLPAD_A;
    pce_JumpIsJudged();
}

void pce_BattleGuardInTime(BTLUNIT* unit, f32* guardTime, f32* counterTime) {
    if (!IsPlaying() || !IsOurs(unit)) {
        if (IsOurs(unit)) {
            pce_GuardLands(unit, guardTime, counterTime);
            pce_GuardIsJudged(unit);
        }
        return;
    }
    const BattleWork* wp = g_BattleWork;
    const bool isCounter = GetOptions().autoBattle == PLAYS_SUPERGUARDS || wp->m_AC->m_CounterLectureMode || ((wp->m_BattleFlags & BATTLEFLAG_BADGE_SWITCH) &&
                                                              wp->m_ACMasterMode == unit::lecture::BTLLECTURE_AC_MASTER_MODE_COUNTER);
    // A counter also breaks what makes some foes unhurtable (Prince Mush).
    *guardTime = isCounter || GetOptions().autoBattle == PLAYS_NO_COMMANDS ? 0.0f : 1.0f;
    *counterTime = isCounter || AreAllFoesUnhurtable() ? 1.0f : 0.0f;
}

s32 pce_BattleBoostDamage(BTLUNIT* attacker, BTLUNIT* target, UNITPARTS* part, data::WEAPON* weapon, s32 damage, u32* result) {
    const s32 power = GetOptions().power;
    if (power <= 0 || !IsOurs(attacker) || !IsFoe(target) || part == nullptr || damage < 0 || IsUnhurtable(part, weapon) ||
        (*result & (BTL_CODE_FLAG_ABSORB | BTL_CODE_FLAG_INVALID_ATTACK)) != 0) {
        return damage;
    }
    if (damage == 0) {
        const weapon::DamageFunction function = data::GetDamageFunction(weapon->m_DamageFunction);
        if (function == nullptr || function(attacker, weapon, target, part) <= 0) {
            return 0;
        }
        static const u32 CODES[] = {BTL_CODE_DMG_NORMAL, BTL_CODE_DMG_FIRE, BTL_CODE_DMG_COLD, BTL_CODE_DMG_EXPLOSION,
                                    BTL_CODE_DMG_THUNDER};
        *result = (*result & ~0xffu) | CODES[GetDefenceIndex(weapon)];
    }
    return std::max(damage * power, power);
}

void pce_BattleGuardDamage(BTLUNIT* target, s32* damage, s32* fpDamage) {
    if (pce::testing::IsOn()) {
        SAY("hit on %d:%s for %d HP, %d FP", target->m_Id, Shorten(target->m_Kind), *damage, *fpDamage);
    }
    if (GetOptions().god && IsOurs(target)) {
        *damage = std::min(*damage, 0);
        *fpDamage = std::min(*fpDamage, 0);
    }
}

void pce_SetBattleWish(const char* weapon) {
    // "party:3": that partner comes along from the next room on.
    int party = 0;
    if (sscanf(weapon, "party:%d", &party) == 1) {
        pouch::g_PouchData->followingParty = static_cast<s16>(party);
        return;
    }
    s_Wish = weapon;
}
