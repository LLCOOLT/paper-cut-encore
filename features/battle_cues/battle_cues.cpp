// When to press, in the battle's own marks: its Stylish mark, the red star of its gauges when a press counts, and for guards the icon
// of a raised Defense, the crosshairs on whom something is thrown at, and the icons of the elements for spells.
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <algorithm>
#include <map>
#include <string>

#include "battle_ui/battle_ui.h"
#include "coop/coop.h"
#include "encore/feature_events.h"
#include "haptics/haptics.h"
#include "hud/hud.h"
#include "paper_cut/comfort_setting.h"
#include "pce/controls.h"
#include "pce/testing.h"
#include "port/ac_cue.h"
#include "port/settings.h"
#include "pouch/pouch.h"
#include "wld/btl/ac.h"
#include "wld/btl/ac/constants.h"
#include "wld/btl/battle.h"
#include "wld/btl/constants.h"
#include "wld/btl/data/unit_data.h"
#include "wld/btl/seq/constants.h"
#include "wld/btl/unit/btlunit.h"
#include "wld/btl/unit/constants.h"
#include "wld/btl/work.h"
#include "wld/chr/chr.h"
#include "wld/chr/manager.h"

namespace wld {
namespace btl {
namespace ac {
s32 TimingWideMain();
s32 GaugeTimingMain();
s32 GaugeTiming2Main();
s32 PowerGaugeMain();
s32 PowerGaugeLv2Main();
s32 AirGaugeMain();
s32 SignalTimingMain();
s32 ShotTargetMain();
s32 MonosiriTargetMain();
}  // namespace ac
}  // namespace btl
}  // namespace wld

using namespace wld::btl;
namespace battle_ui = pce::battle_ui;
using pce::hud::Point;
using unit::BTLUNIT;

namespace {

// The ring that closes on the A Button is drawn by Paper Cut itself (its settings_ui.cpp), which is told when to press here.
const pce::paper_cut::Setting s_Cue("ac_cue"), s_AreShapesShown("shape_cues"), s_IsStylishShown("stylish_cue");

/** The attack that an enemy has chosen, until it has landed for the last time. */
struct Aim {
    const data::WEAPON* weapon = nullptr;
    s32 unit = -1, target = -1;
} s_Aim;

pce::hud::Updater s_Forget([] {
    if (!pce::hud::IsInBattle()) {
        s_Aim = Aim();
    }
});

bool GetPlaceOver(const BTLUNIT* unit, Point* place) {
    math::Vec3 head = unit->m_Position;
    head.set_y(head.get_y() + static_cast<f32>(unit->m_Height) + 20.0f);
    return pce::hud::ProjectBattle(head, place);
}

bool IsOurs(const BTLUNIT* unit) {
    return unit != nullptr && (unit == g_BattleWork->getMario() || unit == g_BattleWork->getParty());
}

enum ThreatKind { THREAT_NONE = 0, THREAT_MELEE = 1, THREAT_PROJECTILE = 2, THREAT_SPELL = 3 };

struct ThreatInfo {
    ThreatKind kind = THREAT_NONE;
    const BTLUNIT* attacker = nullptr;
    const BTLUNIT* target = nullptr;
    bool hitsAll = false;
    u32 element = 0;
};

/** What an attack is like for the one it is meant for, by the game's data of the weapon. */
ThreatKind ClassifyWeapon(const data::WEAPON& weapon) {
    if (weapon.m_CounterAllowed == 0 || (weapon.m_SpecialFlags & data::WEAPON_SPECIAL_FLAG_UNGUARDABLE) != 0) {
        return THREAT_NONE;
    }
    // A Superguard hurts the attacker only when he is there himself, and such attacks reach the first in the row or nobody high up.
    // The damage patterns 8 to 12 turn somebody over or press him flat.
    if (weapon.m_CounterAllowed == data::WEAPON_SUPERGUARD_DAMAGE ||
        (weapon.m_AttackFlags & (data::WEAPON_ATTACK_FLAG_ONLY_FRONT | data::WEAPON_ATTACK_FLAG_NO_HIGH)) != 0 ||
        (weapon.m_DamagePattern >= 8 && weapon.m_DamagePattern <= 12)) {
        return THREAT_MELEE;
    }
    // Spells and breaths have an element, go through Defense without breaking ice as things do, or leave one helpless.
    const u32 through = weapon.m_SpecialFlags & (data::WEAPON_SPECIAL_FLAG_PIERCE_DEFENCE | data::WEAPON_SPECIAL_FLAG_CRUSH_ICE);
    if ((weapon.m_Element >= data::WEAPON_ELEMENT_FIRE && weapon.m_Element <= data::WEAPON_ELEMENT_THUNDER) ||
        through == data::WEAPON_SPECIAL_FLAG_PIERCE_DEFENCE || weapon.m_SleepRate > 0 || weapon.m_StopRate > 0 || weapon.m_GuruguruRate > 0 ||
        weapon.m_KonranRate > 0 || strstr(weapon.m_Name, "MAGIC") != nullptr) {
        return THREAT_SPELL;
    }
    return THREAT_PROJECTILE;
}

// ---------------------------------------------------------------------------------------------------------------------
// Stylish moves
// ---------------------------------------------------------------------------------------------------------------------

const f32 GROW_FRAMES = 24.0f;
battle_ui::Mark s_StylishMark("Battle_Acrobat_Icon");

// The game shows this mark itself for who wears the Timing Tutor.
pce::hud::Updater s_Stylish([] {
    if (!s_IsStylishShown.IsOn() || !pce::hud::IsInBattle()) {
        return;
    }
    const ACWork* ac = g_BattleWork->m_AC;
    if (!ac->m_AcrobatActive || ac->m_AcrobatFrame > ac->m_AcrobatEnd) {
        return;
    }
    const BTLUNIT* unit = g_BattleWork->getUnit(ac->m_AcrobatUnit);
    const f32 left = ac->m_AcrobatStart - ac->m_AcrobatFrame;
    Point place;
    if (!IsOurs(unit) || left > GROW_FRAMES || !GetPlaceOver(unit, &place)) {
        return;
    }
    // Small and growing on the way to its time, in full size and beating while the press counts.
    const f32 beat = static_cast<s32>(ac->m_AcrobatFrame) / 2 % 2 == 0 ? 1.45f : 1.15f;
    s_StylishMark.set({place.x + 96.0f, place.y - 20.0f}, left > 0.0f ? 0.5f + 0.4f * (1.0f - left / GROW_FRAMES) : beat, {{"Acrobat_Icon_On"}});
});

// ---------------------------------------------------------------------------------------------------------------------
// Action command & threat detection
// ---------------------------------------------------------------------------------------------------------------------

bool IsPressTime(const ACWork* ac) {
    const auto main = ac->m_MainFunc;
    if (main == ac::TimingAMain) {
        // (after the hit the flags stay, and the display closes)
        // (nor is it time while he rises again for the next one)
        const f32 window = static_cast<f32>(g_TimingATables[ac->m_Difficulty][0].frames);
        return ac->m_Step <= AC_STEP_START && ac->m_Unit != nullptr && ac->m_Unit->m_MoveFrame <= window + 1.0f && (ac->m_TimingFlags & (ac::AC_TIMING_FLAG_PUSH_PRETRG | ac::AC_TIMING_FLAG_PUSH_TRG)) != 0;
    }
    if (ac->m_Step < AC_STEP_START || ac->m_Result != ac::ACSTATUS_WAIT) {
        return false;
    }
    if (main == ac::TimingWideMain) {
        return ac->m_TimingWideTime >= ac->m_Params[2] && ac->m_TimingWideTime < ac->m_Params[3];
    }
    if (main == ac::SignalTimingMain) {
        return ac->m_SignalInWindow && ac->m_SignalJudged == 0;
    }
    if (main == ac::MonosiriTargetMain) {
        return ac->m_MonosiriTargetEffect;
    }
    return pce::haptics::ReadGauge().isInside;
}

const f32 GUARD_FRAMES = 10.0f;
const f32 GUARD_DISTANCE = 30.0f;

const BTLUNIT* GetGuardUnit(const ACWork* ac, f32 frames) {
    BattleWork* battle = g_BattleWork;
    if (ac->m_GuardFlags & ac::AC_TIMING_FLAG_PUSH_PRETRG) {
        return battle->getParty() != nullptr ? battle->getParty() : battle->getMario();
    }
    const BTLUNIT* attacker = battle->getUnit(battle->m_AttackUnitId);
    if (attacker == nullptr || attacker->m_Belong != unit::BTL_BELONG_MONSTER || attacker->m_MoveFrame <= 0.0f ||
        attacker->m_MoveFrame > frames) {
        return nullptr;
    }
    for (const BTLUNIT* unit : {battle->getMario(), battle->getParty()}) {
        if (unit != nullptr && unit->m_Hp > 0 &&
            fabsf(attacker->m_MoveTargetPosition.get_x() - unit->m_Position.get_x()) < GUARD_DISTANCE) {
            return unit;
        }
    }
    return nullptr;
}

ThreatInfo DetectThreat(const ACWork* ac, f32 meleeFrames) {
    ThreatInfo info;
    BattleWork* battle = g_BattleWork;
    if (battle == nullptr) {
        return info;
    }
    const BTLUNIT* attacker = battle->getUnit(battle->m_AttackUnitId);
    const bool isAimed = s_Aim.weapon != nullptr && s_Aim.unit == battle->m_AttackUnitId;
    const ThreatKind kind = isAimed ? ClassifyWeapon(*s_Aim.weapon) : THREAT_MELEE;
    if (kind == THREAT_MELEE) {
        info.target = GetGuardUnit(ac, meleeFrames);
        info.attacker = attacker;
        info.kind = info.target != nullptr ? THREAT_MELEE : THREAT_NONE;
        return info;
    }
    if (kind == THREAT_NONE || attacker == nullptr || attacker->m_Belong != unit::BTL_BELONG_MONSTER || attacker->m_Hp <= 0) {
        return info;
    }
    const BTLUNIT* const target = battle->getUnit(s_Aim.target);
    if (target == nullptr || target->m_Belong != unit::BTL_BELONG_PLAYER) {
        return info;
    }
    info.kind = kind;
    info.attacker = attacker;
    info.target = target;
    info.element = s_Aim.weapon->m_Element;
    info.hitsAll = (s_Aim.weapon->m_TargetFlags & data::WEAPON_TARGET_FLAG_MULTIPLE) != 0;
    return info;
}

// ---------------------------------------------------------------------------------------------------------------------
// When to press
// ---------------------------------------------------------------------------------------------------------------------

const f32 LEAD_FRAMES = 24.0f;

s32 GetGuardLevel(const BTLUNIT* mario) { return std::clamp(mario->m_BadgeAcDifficult - mario->m_BadgeAcEasy + 3, 0, 6); }

f32 GetGuardWindow() {
    const BTLUNIT* mario = g_BattleWork->getMario();
    const data::WeaponAC* row = data::g_WeaponACTable.Find("MARIO_WEAPON_DEFENCE");
    if (mario == nullptr || row == nullptr) {
        return 1.0f;
    }
    s32 guard = row->m_Params[GetGuardLevel(mario)][0], counter = guard;
    pce_WidenGuard(&guard, &counter);
    return static_cast<f32>(guard);
}

bool GetPressLead(const BTLUNIT** unit, f32* lead) {
    const ACWork* ac = g_BattleWork->m_AC;
    if (ac->m_MainFunc == ac::TimingAMain) {
        if (!IsOurs(ac->m_Unit) || ac->m_Step > AC_STEP_START) {
            return false;
        }
        *unit = ac->m_Unit;
        if (IsPressTime(ac)) {
            *lead = 0.0f;
            return true;
        }
        const f32 window = static_cast<f32>(g_TimingATables[ac->m_Difficulty][0].frames);
        *lead = ac->m_Unit->m_MoveFrame - window;
        return ac->m_Unit->m_MoveFrame > 0.0f && *lead <= LEAD_FRAMES && ac->m_Unit->m_MoveTargetPosition.get_y() > 1.0f;
    }
    if (ac->m_MainFunc != nullptr && ac->m_Result == ac::ACSTATUS_WAIT) {
        return false;
    }
    const f32 window = GetGuardWindow();
    *unit = GetGuardUnit(ac, LEAD_FRAMES + window);
    if (*unit == nullptr) {
        return false;
    }
    const BTLUNIT* attacker = g_BattleWork->getUnit(g_BattleWork->m_AttackUnitId);
    const bool isLesson = (ac->m_GuardFlags & ac::AC_TIMING_FLAG_PUSH_PRETRG) != 0;
    *lead = isLesson || attacker == nullptr ? 0.0f : attacker->m_MoveFrame - window;
    return true;
}

/**
 * Tells the controller each time a command with a gauge or a target comes to where it succeeds, or its gauge fills to a higher
 * level. The stick's gauge tells of itself (haptics.cpp), the timed press is told below.
 */
void TellZone() {
    static bool s_WasInside = false;
    static s32 s_LastLevel = 0;
    const ACWork* ac = pce::hud::IsInBattle() && g_BattleWork != nullptr ? g_BattleWork->m_AC : nullptr;
    if (ac == nullptr || ac->m_MainFunc == nullptr || !IsOurs(ac->m_Unit) || ac->m_MainFunc == ac::TimingAMain ||
        ac->m_MainFunc == ac::GaugeTimingMain || ac->m_Step < AC_STEP_START) {
        s_WasInside = false;
        s_LastLevel = 0;
        return;
    }
    const bool hasLevels = ac->m_MainFunc == ac::PowerGaugeLv2Main || ac->m_MainFunc == ac::AirGaugeMain;
    const s32 level = hasLevels ? ac->m_OutputParams[0] : 0;  // (ACOUTPUTPARAM_POWERGAUGELV2_LV and ACOUTPUTPARAM_AIRGAUGE_LV)
    const s32 top = ac->m_MainFunc == ac::PowerGaugeLv2Main ? ac->m_Params[4] : 5;
    const bool isInside = IsPressTime(ac), isFull = level > s_LastLevel && level >= top;
    if ((isInside && !s_WasInside) || isFull) {
        pce::coop::TellController(pce::coop::GetPlayerOf(ac->m_Unit), PORT_HAPTICS_ZONE);
    } else if (level > s_LastLevel) {  // (a faint one for a step on the way)
        pce::coop::TellController(pce::coop::GetPlayerOf(ac->m_Unit), PORT_HAPTICS_TICK);
    }
    s_WasInside = isInside;
    s_LastLevel = level;
}

/** The triggers of a DualSense resist while a command wants them pulled, as the Super Hammer's and Gale Force's do. */
void TellTriggers() {
    static const int* const s_IsOn = portSettingsDeclare("controller_haptics", 1, 0, 1);
    static u32 s_LastKeys = 0;
    const ACWork* ac = pce::hud::IsInBattle() && g_BattleWork != nullptr ? g_BattleWork->m_AC : nullptr;
    u32 keys = 0;
    if (*s_IsOn != 0 && ac != nullptr && ac->m_MainFunc != nullptr && IsOurs(ac->m_Unit) && ac->m_Step >= AC_STEP_START) {
        keys = ac->m_MainFunc == ac::GaugeTimingMain ? ac->m_StickKey : ac->m_MainFunc == ac::PowerGaugeMain ? ac->m_PowerKeys : 0;
        keys &= BTLPAD_TRIGGERLEFT | BTLPAD_TRIGGERRIGHT;
    }
    const int player = keys != 0 ? pce::coop::GetPlayerOf(ac->m_Unit) : -1;
    for (int i = 0; i < 4; i++) {
        gPortHapticsTriggers[i] = i == player ? ((keys & BTLPAD_TRIGGERLEFT) != 0 ? 1 : 0) | ((keys & BTLPAD_TRIGGERRIGHT) != 0 ? 2 : 0) : 0;
    }
    gPortHapticsTriggersAt++;
    if (keys != s_LastKeys) {
        s_LastKeys = keys;
        pce::input::SetTriggerWall(player == 0 && (keys & BTLPAD_TRIGGERRIGHT) != 0);  // (Windows' own way to player 1's: host/src/playstation.h)
        if (pce::testing::IsOn()) {
            fprintf(stderr, "[rumble] the triggers of player %d: %s\n", player + 1,
                    keys == 0 ? "free" : (keys & BTLPAD_TRIGGERLEFT) != 0 ? "both resist" : "the right one resists");
        }
    }
}

/** Where the game itself shows the button for a timed press (as UITimingA::draw places it); false: it doesn't. */
bool GetOwnButton(Point* place) {
    const ACWork* ac = g_BattleWork->m_AC;
    if (ac->m_MainFunc != ac::TimingAMain || !ac->m_TargetPositionSet || (ac->m_DispFlags & ac::ACCOMMONFLAG_AC_DISP_OFF) != 0 ||
        !pce::hud::ProjectBattle(math::Vec3(ac->m_TargetPositions[0]._v), place)) {
        return false;
    }
    const auto* const x = data::GetParamData("UITIMINGA_OFFSET_POS_X", 0);
    const auto* const y = data::GetParamData("UITIMINGA_OFFSET_POS_Y", 0);
    place->x += x != nullptr ? x->m_Value : 0.0f;
    place->y -= y != nullptr ? y->m_Value : 0.0f;
    return true;
}

/**
 * The cue: the crosshairs of the Clubbas' command, which close on the button and light up when it is time. The button is the game's
 * own where it shows one, else, as for a guard, one of the same low in the middle, above the help for a command.
 */
void ShowCue(f32 lead) {
    static battle_ui::Mark s_Key("AC_Parts_Key"), s_Ring("AC_CLDA1_Aimicon");
    Point place;
    const bool isTime = lead <= 0.0f;
    const f32 far = isTime ? 0.0f : std::min(lead / LEAD_FRAMES, 1.0f);
    if (!GetOwnButton(&place)) {
        place = {pce::hud::WIDTH * 0.5f, 750.0f};
        s_Key.without({"Lct_Check"}).set(place, isTime ? 1.1f : 0.95f,
                                         {{"AC_Parts_Key_Type", 0, 0.0f},
                                          {isTime ? "AC_Parts_Key_1Push" : "AC_Parts_Key_Default", 1},
                                          {isTime ? "AC_Parts_Key_Glow" : "AC_Parts_Key_Glow_Off", 3}});
    }
    s_Ring.set(place, 0.72f + 1.2f * far, {{"AC_CLDA1_Aimicon_Default", 0}, {isTime ? "AC_CLDA1_Aimicon_Glow" : "AC_CLDA1_Aimicon_Glow_Off", 2}});
}

pce::hud::Updater s_Press([] {
    TellZone();
    TellTriggers();
    enum { CUE_NONE, CUE_ATTACK, CUE_GUARD };
    static f32 s_LastLead = 99.0f;
    const BTLUNIT* unit = nullptr;
    f32 lead = 99.0f;
    const bool isDue = pce::hud::IsInBattle() && g_BattleWork != nullptr && g_BattleWork->m_AC != nullptr && GetPressLead(&unit, &lead);
    if (!isDue) {
        gPortAcCueState = CUE_NONE;
        s_LastLead = 99.0f;
        return;
    }
    const bool isAttack = g_BattleWork->m_AC->m_MainFunc == ac::TimingAMain;
    gPortAcCueLead = static_cast<int>(ceilf(lead));
    gPortAcCueState = !s_Cue.IsOn() ? CUE_NONE : isAttack ? CUE_ATTACK : CUE_GUARD;
    if (s_Cue.IsOn() && (!isAttack || unit->m_MoveFrame > 0.0f)) {  // (with his landing the game's button goes, too)
        ShowCue(lead);
    }
    if (lead <= 0.0f && s_LastLead > 0.0f) {
        pce::coop::TellController(pce::coop::GetPlayerOf(unit), isAttack ? PORT_HAPTICS_ATTACK : PORT_HAPTICS_GUARD);
    }
    s_LastLead = lead;
});

// Attacks that don't jump at anybody tell nothing of when they hit. What the same foe's same attack took the last two times does,
// when both took as long: the controller then tells of the guard as it does with a jump.
struct Learned {
    s32 last = -1, before = -1;  // frames from the choice of the target to the first hit
};
std::map<std::string, Learned> s_Learned;
struct Coming {
    Learned* attack = nullptr;  // (a map's entries stay where they are)
    s32 target = -1, frames = 0;
    bool isTold = false;
} s_Coming;
const s32 LONGEST_ATTACK = 600;  // frames

void BeginLearning(s32 unit, s32 target, const data::WEAPON* weapon) {
    s_Coming = Coming();
    const BTLUNIT* const foe = g_BattleWork->getUnit(unit);
    if (weapon == nullptr || foe == nullptr || foe->m_Belong != unit::BTL_BELONG_MONSTER || !IsOurs(g_BattleWork->getUnit(target))) {
        return;
    }
    // From another place in the row it takes longer.
    const s32 place = static_cast<s32>(foe->m_HomePosition.get_x()) / 8;
    s_Coming.attack = &s_Learned[foe->m_Kind + "/" + weapon->m_Name + "/" + std::to_string(place) + "/" + std::to_string(target)];
    s_Coming.target = target;
}

pce::hud::Updater s_Learn([] {
    if (s_Coming.attack == nullptr) {
        return;
    }
    if (!pce::hud::IsInBattle() || g_BattleWork == nullptr || ++s_Coming.frames > LONGEST_ATTACK) {
        s_Coming = Coming();  // (it missed, or was no attack on us after all)
        return;
    }
    const Learned& attack = *s_Coming.attack;
    const BTLUNIT* const target = g_BattleWork->getUnit(s_Coming.target);
    if (gPortAcCueState != 0 || GetGuardUnit(g_BattleWork->m_AC, LEAD_FRAMES) != nullptr) {
        s_Coming.isTold = true;  // a jump, which tells of itself
    }
    if (s_Coming.isTold || target == nullptr || attack.last <= 0 || attack.before <= 0 || abs(attack.last - attack.before) > 1) {
        return;
    }
    const f32 left = static_cast<f32>(attack.last - s_Coming.frames) * pouch::g_PouchData->fieldTimeStep;
    if (left >= 0.0f && left <= GetGuardWindow()) {
        s_Coming.isTold = true;
        fprintf(stderr, "[battle_cues] a guard told of, %d frames after the attack began\n", s_Coming.frames);
        pce::coop::TellController(pce::coop::GetPlayerOf(target), PORT_HAPTICS_GUARD);
    }
});

battle_ui::Mark s_PressMark("AC_Parts_Redstar");
battle_ui::Marks s_GuardMarks("Battle_Balloon_Condition"), s_AimMarks("AC_CLDA1_Aimicon");

s32 GetSpellIcon(u32 element) {
    switch (element) {
    case data::WEAPON_ELEMENT_FIRE: return battle_ui::GetStatusIcon(STATUS_FIRE);
    case data::WEAPON_ELEMENT_COLD: return battle_ui::GetStatusIcon(STATUS_FREEZE);
    case data::WEAPON_ELEMENT_THUNDER: return battle_ui::GetStatusIcon(STATUS_BIRIBIRI);
    default: return battle_ui::GetStatusIcon(STATUS_GURUGURU);
    }
}

pce::hud::Updater s_Shapes([] {
    if (!s_AreShapesShown.IsOn() || !pce::hud::IsInBattle()) {
        return;
    }
    if (BattleGetSeq(g_BattleWork, SEQ_END) != 0) {
        return;  // (the attack that ended the battle is still the last one)
    }
    s_PressMark.prepare();
    s_GuardMarks.get(0).prepare();
    s_AimMarks.get(0).prepare();
    const ACWork* ac = g_BattleWork->m_AC;
    Point place;
    if (ac->m_MainFunc != nullptr && IsOurs(ac->m_Unit) && IsPressTime(ac)) {
        if (GetPlaceOver(ac->m_Unit, &place)) {
            s_PressMark.set({place.x, place.y - 50.0f}, 0.9f, {{"AC_Parts_Redstar_Type_Star", 0}, {"AC_Parts_Redstar_On", 1}});
        }
        return;
    }
    const ThreatInfo threat = DetectThreat(ac, GUARD_FRAMES);
    if (threat.kind == THREAT_NONE || threat.target == nullptr) {
        return;
    }
    size_t count = 0;
    const auto showOn = [&](const BTLUNIT* target) {
        if (target == nullptr || target->m_Hp <= 0 || !GetPlaceOver(target, &place)) {
            return;
        }
        const s32 icon = threat.kind == THREAT_SPELL ? GetSpellIcon(threat.element) : battle_ui::GetStatusIcon(STATUS_HARD);
        battle_ui::SetIcon(s_GuardMarks.get(count), {place.x, place.y - 54.0f}, 1.1f, icon, u"", battle_ui::TAIL_LEFT);
        if (threat.kind == THREAT_PROJECTILE) {
            math::Vec3 middle = target->m_Position;
            middle.set_y(middle.get_y() + static_cast<f32>(target->m_Height) * 0.5f);
            if (pce::hud::ProjectBattle(middle, &place)) {
                s_AimMarks.get(count).set(place, 0.8f, {{"AC_CLDA1_Aimicon_Default", 0}, {"AC_CLDA1_Aimicon_Glow", 2}});
            }
        }
        count++;
    };
    if (threat.hitsAll) {
        showOn(g_BattleWork->getMario());
        showOn(g_BattleWork->getParty());
    } else {
        showOn(threat.target);
    }
});

}  // namespace

void pce_EnemyAims(s32 unit, s32 target, const data::WEAPON* weapon) {
    s_Aim = Aim();
    BeginLearning(unit, target, weapon);
    if (target >= 0) {
        s_Aim.weapon = weapon;
        s_Aim.unit = unit;
        s_Aim.target = target;
    }
}

void pce_EnemyAttackLands(s32 unit, bool isLast) {
    if (isLast && unit == s_Aim.unit) {
        s_Aim = Aim();
    }
}

/** A guard of ours was asked for: the first hit of an attack tells how long that attack takes. */
void pce_LearnGuard() {
    if (s_Coming.attack != nullptr) {
        s_Coming.attack->before = s_Coming.attack->last;
        s_Coming.attack->last = s_Coming.frames;
        s_Coming = Coming();
    }
}

/** Who of ours a foe is about to land on, and how many sixtieths of a second are left; null when nobody comes. For the practice bar. */
const wld::btl::unit::BTLUNIT* pce_GetGuardComing(f32* left) {
    const f32 SOON = 60.0f;
    const ACWork* const ac = g_BattleWork->m_AC;
    if ((ac->m_GuardFlags & ac::AC_TIMING_FLAG_PUSH_PRETRG) != 0) {
        return nullptr;  // (in the lesson time stands still)
    }
    const BTLUNIT* const unit = GetGuardUnit(ac, SOON);
    const BTLUNIT* const attacker = g_BattleWork->getUnit(g_BattleWork->m_AttackUnitId);
    if (unit == nullptr || attacker == nullptr) {
        return nullptr;
    }
    *left = attacker->m_MoveFrame;
    return unit;
}
