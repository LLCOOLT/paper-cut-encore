// Plays the moves of own_moves.h. Unproven, since nothing of it was seen in play yet: the numbers given to the action
// commands (how long, how strict), the distances, and that the displays of the commands open without a script.
#include "own_moves.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

#include <algorithm>
#include <vector>

#include "../framework/kit.h"
#include "as/manager.h"
#include "encore/own_moves.h"
#include "hid/manager.h"
#include "pouch/pouch.h"
#include "wld/btl/ac.h"
#include "wld/btl/audience.h"
#include "wld/btl/battle.h"
#include "wld/btl/command.h"
#include "wld/btl/constants.h"
#include "wld/btl/effect.h"
#include "wld/btl/seq/constants.h"
#include "wld/btl/seq/steps.h"
#include "wld/btl/seq_command.h"
#include "wld/btl/target.h"
#include "wld/btl/ui/ui.h"
#include "wld/btl/ui/ui_keep_left.h"
#include "wld/btl/ui/ui_repeat_dly_lv.h"
#include "wld/btl/ui/ui_timing_a.h"
#include "wld/btl/unit/constants.h"

namespace wld {
namespace btl {
namespace ui {
// Defined with their commands (game/src/wld/btl/ac).
template <>
UITimingA* Manager::getUI<UITimingA>();
template <>
UIKeepLeft* Manager::getUI<UIKeepLeft>();
template <>
UIRepeatDlyLv* Manager::getUI<UIRepeatDlyLv>();
}  // namespace ui
}  // namespace btl
}  // namespace wld

namespace pce {
namespace own_moves {
namespace {

using namespace wld::btl;
namespace bui = ::wld::btl::ui;  // there is a ::ui too

// Times in frames of 1/60 second, places in the stage's units.
const f32 WALK_FRAMES = 30.0f, BACK_FRAMES = 24.0f, REST_FRAMES = 24.0f;
const f32 LEAD_FRAMES = 24.0f;    // between a command that is over, or the start of a timed one, and the attack
const f32 READY_FRAMES = 180.0f;  // a display that takes longer to load is done without; the command is lost then
const f32 COMMAND_FRAMES = 600.0f;
const f32 RAM_FRAMES = 16.0f, LEAP_FRAMES = 30.0f, DROP_FRAMES = 44.0f, SLIDE_FRAMES = 40.0f, STAND_FRAMES = 20.0f;
const f32 AGAIN_FRAMES = 24.0f;  // from a hit to the next one
const f32 AWAY = 100.0f, LEAP_AWAY = 60.0f, TOUCH = 20.0f, PAST = 60.0f;
const f32 LEAP_HEIGHT = 60.0f, DROP_HEIGHT = 240.0f, AGAIN_HEIGHT = 30.0f;

// The commands.
const s32 HOLD_LIGHTS = 4, HOLD_INTERVAL = 20, HOLD_WINDOW = 16;
const s32 MASH_FRAMES = 150, MASH_RISE = 25, MASH_FALL = 20, MASH_LEVELS = 3, MASH_LEVEL = 34;
const s32 EARLY_FRAMES = 20;  // two presses of A in so many frames before a hit are mashing
const s32 DIFFICULTY_MAX = 6;

std::vector<MoveSet*>& GetSets() {
    static std::vector<MoveSet*> s_Sets;
    return s_Sets;
}

struct Target {
    s32 unitId, partsId;
    BTLUNIT* unit;
    math::Vec3 place;
    bool isHit;
};

enum Phase { PHASE_WALK, PHASE_LOAD, PHASE_COMMAND, PHASE_LEAD, PHASE_ATTACK, PHASE_REST, PHASE_BACK };

struct Play {
    const MoveSet* set = nullptr;  // null: none plays
    const Move* move = nullptr;
    BTLUNIT* unit = nullptr;
    Phase phase = PHASE_WALK;
    f32 time = 0.0f;  // in this phase
    math::Vec3 home, stand;
    std::vector<Target> targets;
    s32 rank = 0;
    s32 level = 0;
    s32 hits = 0;
    s32 dealt = 0;
    bool hasCommand = false;
    bool isOut = false;  // countered: his damage event has him now
    bool hasPressed = false;  // for the Stylish move
    bool isMissed = false;  // the last target dodged
    WEAPON hit;
};
Play s_Play;

bool HasStatus(BTLUNIT* unit, s32 status) {
    s32 turn, power;
    unit->getStatus(status, &turn, &power);
    return turn != 0;
}

bool HasDamage(const Move& move) { return move.power[0][1] != 0 || move.power[2][1] != 0; }
/** He hits from where he stands. */
bool Stays(const Move& move) { return move.way == WAY_STAND || move.way == WAY_NEAR; }
/** He goes up to the enemy before the command. */
bool Walks(const Move& move) { return move.way != WAY_STAND && move.way != WAY_SLIDE; }
bool IsForFriends(const Move& move) { return move.reach == REACH_HERO || move.reach == REACH_FRIEND; }
bool IsSingle(const Move& move) { return move.reach == REACH_LOW || move.reach == REACH_ANY || IsForFriends(move); }

s32 GetRank(const MoveSet& set) {
    // Mario's go by his hammer.
    const s32 rank = set.party >= 0 ? pouch::g_PouchData->party[set.party].lv : pouch::g_PouchData->hammerLv - 1;
    return std::min(std::max(rank, 0), 2);
}

bool IsFighter(const MoveSet& set, BTLUNIT* unit) {
    if (unit == nullptr || unit->m_Belong != unit::BTL_BELONG_PLAYER) {
        return false;
    }
    return set.party >= 0 ? unit->m_KindId == UNITKIND_PARTY && g_BattleWork->getPartyId(unit->m_Kind) == set.party
                          : unit->m_KindId == UNITKIND_MARIO && pouch::g_PouchData->hammerLv > 0;
}

/** The set whose moves `unit` has in the list `kind` now, or null. */
MoveSet* FindSet(BTLUNIT* unit, s32 kind) {
    const u32 lectures = BATTLEFLAG_BADGE_SWITCH | BATTLEFLAG_LECTURE_JUMP | BATTLEFLAG_LECTURE_HAMMER | BATTLEFLAG_LECTURE_FREE;
    if ((g_BattleWork->m_BattleFlags & lectures) != 0) {
        return nullptr;
    }
    for (MoveSet* set : GetSets()) {
        if (set->kind == kind && IsFighter(*set, unit) && set->isOn()) {
            // What confusion and shocks do to an attack is part of the scripts' way: with them he has the game's moves.
            return HasStatus(unit, STATUS_CONFUSION) || HasStatus(unit, STATUS_BIRIBIRI) ? nullptr : set;
        }
    }
    return nullptr;
}

/** The weapon that stands for a move in the lists. */
bool MakeListWeapon(const MoveSet& set, s32 index) {
    const Move& move = set.moves[index];
    const WEAPON* base = data::GetWeapon(set.hitBase);
    const WEAPON* row = data::GetWeapon(move.row);
    if (base == nullptr || row == nullptr) {
        return false;
    }
    WEAPON& weapon = set.weapons[index];
    weapon = *base;
    // (none of its statuses either, which the options that explain a move would tell of)
    memset(&weapon.m_SleepRate, 0, offsetof(WEAPON, m_WakeupRate) - offsetof(WEAPON, m_SleepRate));
    weapon.m_Name = move.name;
    weapon.m_MsgName = move.name;
    weapon.m_MsgExplain = move.about;
    weapon.m_MsgAc = move.help;
    weapon.m_Icon = move.icon != nullptr ? move.icon : row->m_Icon;
    weapon.m_ItemId = "ITEM_NULL";
    weapon.m_ItemValue = move.fp;
    weapon.m_SpCost = move.stars;
    weapon.m_AttackEvent = "own_move";  // no script has it: pce_PlayOwnMove comes before
    weapon.m_SubScript = nullptr;
    weapon.m_SubScriptFunc = nullptr;
    weapon.m_TargetFlags = data::WEAPON_TARGET_FLAG_NO_SELF | (IsSingle(move) ? data::WEAPON_TARGET_FLAG_SINGLE : data::WEAPON_TARGET_FLAG_MULTIPLE);
    weapon.m_AttackFlags = 0;
    if (IsForFriends(move)) {
        weapon.m_TargetFlags |= data::WEAPON_TARGET_FLAG_SIDE_OWN | data::WEAPON_TARGET_FLAG_ONLY_BODY;
        if (move.reach == REACH_HERO) {
            weapon.m_TargetFlags |= data::WEAPON_TARGET_FLAG_ONLY_MARIO;
        }
        if (move.reach == REACH_FRIEND || set.party < 0) {
            weapon.m_TargetFlags &= ~data::WEAPON_TARGET_FLAG_NO_SELF;  // Mario's own do him good, too
        }
    } else {
        weapon.m_TargetFlags |= data::WEAPON_TARGET_FLAG_SIDE_OTHER | data::WEAPON_TARGET_FLAG_NO_MAPOBJ;
        if (!IsSingle(move)) {
            weapon.m_TargetFlags |= data::WEAPON_TARGET_FLAG_ONLY_BODY;  // each enemy once
        }
        weapon.m_AttackFlags = data::WEAPON_ATTACK_FLAG_SELECT_OTHER_FIRST;
        if (move.reach == REACH_LOW || move.reach == REACH_GROUND) {
            weapon.m_AttackFlags |= data::WEAPON_ATTACK_FLAG_NO_CEIL;
        }
        if (move.reach == REACH_GROUND) {
            weapon.m_AttackFlags |= data::WEAPON_ATTACK_FLAG_NO_FLY;
        }
    }
    return true;
}

/** The weapon that hits. It keeps the name of the game's, by which reactions and records know it. */
WEAPON MakeHitWeapon(const MoveSet& set, const Move& move) {
    WEAPON hit = *data::GetWeapon(set.hitBase);
    // None of its own statuses and cures: they are all numbers that lie together.
    memset(&hit.m_SleepRate, 0, offsetof(WEAPON, m_WakeupRate) - offsetof(WEAPON, m_SleepRate));
    hit.m_Accuracy = 100;
    hit.m_DamageFunction = HasDamage(move) ? "weaponGetPowerDefault" : nullptr;
    hit.m_FPDamageFunction = nullptr;
    hit.m_DamagePattern = 0;
    hit.m_Element = move.element;
    hit.m_SpecialFlags = move.special | (HasDamage(move) ? data::WEAPON_SPECIAL_FLAG_BADGE_POWER | data::WEAPON_SPECIAL_FLAG_STATUS_POWER |
                                                               data::WEAPON_SPECIAL_FLAG_CHARGEABLE
                                                         : 0);
    hit.m_CounterResistFlags = move.resist;
    hit.m_MsgAc = move.help;
    return hit;
}

math::Vec3 Mix(const math::Vec3& from, const math::Vec3& to, f32 part, f32 height) {
    const f32 t = std::min(std::max(part, 0.0f), 1.0f);
    return math::Vec3(from.get_x() + (to.get_x() - from.get_x()) * t,
                      from.get_y() + (to.get_y() - from.get_y()) * t + 4.0f * height * t * (1.0f - t),
                      from.get_z() + (to.get_z() - from.get_z()) * t);
}

// --- The action command ---

bui::UIBase* GetDisplay(Command command) {
    bui::Manager* manager = g_BattleWork->m_UIManager;
    if (command == HOLD) {
        return manager->getUI<bui::UIKeepLeft>();
    }
    if (command == TIMED) {
        return manager->getUI<bui::UITimingA>();
    }
    return manager->getUI<bui::UIRepeatDlyLv>();
}

void SetHelp(const char* message, s32 state, bool isClosing) {
    g_ACHelpDisp.m_Message = message;
    if (g_ACHelpDisp.m_State != state) {
        g_ACHelpDisp.m_State = state;
        g_ACHelpDisp.m_Closing = isClosing;
        g_ACHelpDisp.m_Speed = 10.0f;
    }
}

/** As the scripts do it with btl::ac Setup, SetParam and Start. */
void StartCommand() {
    const s32 types[] = {ac::ACTYPE_STICK_KEEP_LEFT, ac::ACTYPE_TIMING_A, ac::ACTYPE_REPEATEDLY_LV};
    ACWork* work = g_BattleWork->m_AC;
    const Command command = s_Play.move->command;
    work->m_Unit = s_Play.unit;
    work->m_Flags = 0;
    work->m_Flag = 0;
    work->m_TimingFlags = 0;
    work->m_Step = AC_STEP_INIT;
    work->m_ResultCountAC = 0;
    work->m_Result = ac::ACSTATUS_WAIT;
    work->m_DispFlags = 0;
    work->m_Weapon = &s_Play.hit;
    work->m_Delay = 0;
    work->m_TargetPositionSet = false;
    work->m_ShortEndWait = true;
    work->m_DifficultyLv = s_Play.hit.m_ActionLv;
    work->m_Difficulty = std::min(std::max(s_Play.hit.m_ActionLv - s_Play.unit->m_BadgeAcEasy + s_Play.unit->m_BadgeAcDifficult, 0), DIFFICULTY_MAX);
    if (command == HOLD) {
        work->m_Params[ac::ACPARAM_STICKKEEPLEFT_COUNT_MAX] = HOLD_LIGHTS;
        work->m_Params[ac::ACPARAM_STICKKEEPLEFT_COUNT_INTERVAL] = HOLD_INTERVAL;
        work->m_Params[ac::ACPARAM_STICKKEEPLEFT_SUCCESS_FRAME] = HOLD_WINDOW - 2 * work->m_Difficulty;
    } else if (command == TIMED) {
        work->m_Params[0] = EARLY_FRAMES;
        work->m_Params[1] = EARLY_FRAMES;
    } else {
        const s32 params[] = {ac::ACBUTTONTYPE_A, MASH_FRAMES, MASH_LEVELS, MASH_RISE, MASH_FALL + 5 * work->m_Difficulty, MASH_LEVEL, MASH_LEVEL};
        std::copy(params, params + 7, work->m_Params);
    }
    for (ACEntry* entry = g_ACTable; entry->m_Type != ac::ACTYPE_NULL; entry++) {
        if (entry->m_Type == types[command]) {
            work->m_SetupFunc = entry->m_Setup;
            work->m_MainFunc = entry->m_Main;
            work->m_ResultFunc = entry->m_Result;
            work->m_DispFunc = entry->m_Disp;
            work->m_StopFunc = entry->m_Stop;
            if (entry->m_Setup != nullptr) {
                entry->m_Setup();
            }
            s_Play.hasCommand = true;
            return;
        }
    }
}

/** A good Stylish move: what the scripts' btl::audience::DeclareAcrobatSuccess does. */
void Cheer(BTLUNIT* unit, const WEAPON& weapon) {
    AudienceWork* const audience = g_BattleWork->m_Audience;
    AudienceApInfoReport& report = audience->m_ApInfoReport;
    report.m_AcrobatRate = weapon.m_AcrobatRate;
    report.m_AcrobatBonus = weapon.m_AcrobatBonus;
    report.m_Count = weapon.m_AcrobatCount;
    if (pouch::g_PouchData->audienceCount > 0) {
        audience->joy(0, 100, 0, 1);
        audience->soundCheer();
    }
    audience->m_ActReactionNum = std::min(audience->m_ActReactionNum + 1, 5);
    audience->m_BaseFlags |= audience::BATTLE_AUDIENCEBASE_FLAG_ACROBAT_GOOD;
    g_BattleWork->m_UIManager->getUI<bui::UIAC>()->showSuccess(
        BTL_PRIZELV_ACROBAT, std::min(unit->m_Position.get_x() + static_cast<f32>(unit->m_Width / 2), 150.0f),
        unit->m_Position.get_y() + static_cast<f32>(unit->m_Height), unit->m_Position.get_z());
}

/** Closes the command, which leaves its result. */
void StopCommand() {
    if (!s_Play.hasCommand) {
        return;
    }
    s_Play.hasCommand = false;
    ACWork* work = g_BattleWork->m_AC;
    if (work->m_StopFunc != nullptr && s_Play.move->command != MASH) {  // that one closes by itself
        work->m_StopFunc();
    }
    if (s_Play.move->command == MASH) {
        GetDisplay(MASH)->requestDelete();
    }
    SetHelp(g_ACHelpDisp.m_Message, ACHELP_STATE_STOPPED, false);
}

/** The level of a hold or a mash that is over; -1 while it goes on. */
s32 ReadCommand() {
    ACWork* work = g_BattleWork->m_AC;
    if ((work->m_Result & ac::ACSTATUS_WAIT) != 0) {
        return -1;
    }
    if (s_Play.move->command == HOLD) {
        return (work->m_Result & ac::ACSTATUS_SUCCESS) != 0 ? MASH_LEVELS : 0;
    }
    const s32 gauge = work->m_OutputParams[ac::ACOUTPUTPARAM_REPEATEDLY_LV_GAUGE_RATE];
    return gauge >= 100 ? MASH_LEVELS : std::min(gauge / MASH_LEVEL, MASH_LEVELS - 1);
}

// --- The attack ---

void Look(s32 step) {
    if (s_Play.set->look != nullptr) {
        s_Play.set->look(s_Play.unit, *s_Play.move, step);
    }
}

void SetPhase(Phase phase) {
    s_Play.phase = phase;
    s_Play.time = 0.0f;
}

void Begin(MoveSet* set, const Move& move, BTLUNIT* unit) {
    s_Play = Play();
    s_Play.set = set;
    s_Play.move = &move;
    s_Play.unit = unit;
    s_Play.rank = GetRank(*set);
    s_Play.hit = MakeHitWeapon(*set, move);
    s_Play.home = unit->m_HomePosition;
    s_Play.stand = s_Play.home;
    const WeaponTargetWork& work = g_WeaponTargetWork;
    for (s32 i = 0; i < work.m_TargetCount; i++) {
        if (IsSingle(move) && i != work.m_Current) {
            continue;
        }
        const WeaponTarget& aim = work.m_Targets[work.m_Order[i]];
        BTLUNIT* target = g_BattleWork->getUnit(aim.m_UnitId);
        if (target != nullptr) {
            s_Play.targets.push_back(
                {aim.m_UnitId, aim.m_PartsId, target, math::Vec3(aim.m_Position[0], aim.m_Position[1], aim.m_Position[2]), false});
        }
    }
    std::sort(s_Play.targets.begin(), s_Play.targets.end(),
              [](const Target& a, const Target& b) { return a.place.get_x() < b.place.get_x(); });
    if (!s_Play.targets.empty() && Walks(move)) {
        const math::Vec3& aim = s_Play.targets[0].place;
        s_Play.stand = math::Vec3(aim.get_x() - (move.way == WAY_LEAP ? LEAP_AWAY : AWAY), s_Play.home.get_y(), aim.get_z());
    }
    unit->payWeaponCost(&set->weapons[&move - set->moves]);
    unit->m_AttackCount++;
    if (unit->m_WaitEventContext.get() != nullptr) {
        as::g_Manager->stopContext(unit->m_WaitEventContext, true);
        unit->m_WaitEventContext = as::ContextHandle();
    }
    if (!IsForFriends(move)) {
        BattleAttackDeclareAll(unit->m_Id);  // some bosses count on it for the scene of their defeat
    }
    if (Walks(move)) {
        unit->changePoseType(POSETYPE_RUN);
    } else {
        SetPhase(PHASE_LOAD);
    }
    if (move.command != SURE) {
        bui::UIBase* display = GetDisplay(move.command);
        if (!display->isEntried()) {
            display->entry();
        }
        SetHelp(move.help, ACHELP_STATE_SHOWN, false);
    } else {
        SetHelp(nullptr, ACHELP_STATE_HIDDEN, true);  // nothing is to be pressed
    }
    g_BattleWork->m_UIManager->getUI<bui::UIAC>()->m_AddAudience = true;
    g_BattleWork->m_StatusWindowSystem = false;
    g_BattleWork->updateStatusWindow();
    fprintf(stderr, "[own move] %s, rank %d, targets %d\n", move.name, s_Play.rank, static_cast<int>(s_Play.targets.size()));
}

/** Hits one target. `isLast`: he won't be hit again by this move. */
void Hit(Target& target, bool isLast) {
    target.isHit = true;
    if (g_BattleWork->m_Units[target.unitId] != target.unit || s_Play.isOut) {
        return;
    }
    WEAPON& hit = s_Play.hit;
    const Move& move = *s_Play.move;
    unit::UNITPARTS* parts = nullptr;
    for (unit::UNITPARTS* part = target.unit->m_Parts; part != nullptr; part = part->m_Next) {
        if (part->m_Data->m_Id == target.partsId) {
            parts = part;
        }
    }
    if (parts == nullptr) {
        return;
    }
    const u32 flags = (isLast ? BTL_CODE_FLAG_LASTATTACK : 0) | (s_Play.level > 0 ? BTL_CODE_FLAG_ATTACK_AC_SUCCESS : 0);
    // Whether it can miss is asked once, as the game's scripts do: a target whose HP an earlier hit has taken falls with the
    // last one, so that one must not miss.
    const s32 check = s_Play.hits <= 1 ? BattlePreCheckDamage(s_Play.unit, target.unit, parts, &hit, flags) : BTL_CODE_PROPHECY_HIT;
    if (check == BTL_CODE_PROPHECY_HIT || check == BTL_CODE_PROPHECY_COUNTER_THORN_FRONT) {
        if (move.effect != nullptr) {
            effect::Entry(g_BattleWork->m_EffectManager, "", move.effect, target.place * bui::g_DispScale, 1.0f, math::Vec3(0.0f, 0.0f, 0.0f));
        }
        const s32 before = target.unit->m_Hp;
        const s32 result = BattleCheckDamage(s_Play.unit, target.unit, parts, &hit, flags);
        s_Play.dealt += std::max(before - target.unit->m_Hp, 0);
        s_Play.isOut = result < 0;
        fprintf(stderr, "[own move] hit %d: power %d, level %d, answer %d\n", target.unitId, static_cast<int>(hit.m_RawPower[0]), s_Play.level, result);
        return;
    }
    // Dodged, lucky or out of reach: the target plays its dodge, as after a script's attack, and that ends the move.
    s_Play.isMissed = true;
    target.unit->m_DamagePattern = 0;
    if (target.unit->m_DamageEvent.m_Func.getInt() != 0) {
        unit::UnitWork event(target.unit->m_DamageEvent.m_Func);
        target.unit->runDamageEvent(flags | BTL_CODE_FLAG_LASTATTACK | BTL_CODE_AVOID_DODGE, event);
    }
    fprintf(stderr, "[own move] a miss: %d\n", check);
}

/** The moment of a hit, or of the first of several targets: judges a timed command and readies the weapon. */
void Judge() {
    const Move& move = *s_Play.move;
    if (move.command == TIMED) {
        ACWork* work = g_BattleWork->m_AC;
        const bool isGood = s_Play.hasCommand && work->m_ResultFunc != nullptr && (work->m_ResultFunc() & ac::ACSTATUS_SUCCESS) != 0;
        s_Play.level = isGood ? MASH_LEVELS : 0;
    }
    s_Play.hit.m_RawPower[0] = move.power[s_Play.rank][s_Play.level > 0];
    if (move.prepare != nullptr) {
        move.prepare(&s_Play.hit, s_Play.unit, s_Play.rank, s_Play.level);
    }
    if (s_Play.level > 0 && !s_Play.targets.empty() && move.command != SURE) {
        const Target& target = s_Play.targets[0];
        g_BattleWork->m_UIManager->getUI<bui::UIAC>()->showSuccess(
            s_Play.level >= MASH_LEVELS ? BTL_PRIZELV_GOOD : BTL_PRIZELV_NICE, target.place.get_x(),
            target.unit->m_Position.get_y() + target.unit->m_Height, target.place.get_z());
    }
}

/** One frame of the attack; true when it is over. */
bool Attack() {
    Play& play = s_Play;
    const Move& move = *play.move;
    if (play.isOut || play.targets.empty()) {
        return true;
    }
    if (move.way == WAY_SLIDE) {
        const math::Vec3 end(play.targets.back().place.get_x() + PAST, play.home.get_y(), play.home.get_z());
        const math::Vec3 at = Mix(play.home, end, play.time / SLIDE_FRAMES, 0.0f);
        play.unit->m_Position = at;
        for (Target& target : play.targets) {
            if (!target.isHit && !play.isOut && at.get_x() >= target.place.get_x() - TOUCH) {
                Hit(target, true);
            }
        }
        return play.time >= SLIDE_FRAMES;
    }
    const bool isFirst = play.hits == 0;
    const f32 frames = Stays(move) ? STAND_FRAMES
                       : !isFirst            ? AGAIN_FRAMES
                       : move.way == WAY_RAM  ? RAM_FRAMES
                       : move.way == WAY_LEAP ? LEAP_FRAMES
                                              : DROP_FRAMES;
    if (!Stays(move)) {
        const math::Vec3& aim = play.targets[0].place;
        const bool isRam = move.way == WAY_RAM;
        // A ram goes for the feet, unless the enemy is out of reach there.
        const bool isHigh = !isRam || (move.reach == REACH_ANY && aim.get_y() > play.home.get_y() + 2.0f * TOUCH);
        const math::Vec3 place(aim.get_x() - (isRam ? TOUCH : 0.0f), isHigh ? aim.get_y() : play.home.get_y(), aim.get_z());
        const f32 height = move.way == WAY_DROP ? DROP_HEIGHT : isRam ? 0.0f : LEAP_HEIGHT;
        const f32 part = play.time / frames;
        if (isFirst) {
            play.unit->m_Position = Mix(play.stand, place, part, height);
        } else if (isRam) {
            // Off the enemy and back.
            const math::Vec3 aside(place.get_x() - 2.0f * TOUCH, place.get_y(), place.get_z());
            play.unit->m_Position = Mix(place, aside, part < 0.5f ? 2.0f * part : 2.0f - 2.0f * part, 0.0f);
        } else {
            play.unit->m_Position = Mix(place, place, part, AGAIN_HEIGHT);
        }
    }
    if (play.time < frames) {
        return false;
    }
    play.hits++;
    if (!Stays(move) || move.command == TIMED) {
        Judge();
    }
    if (IsForFriends(move)) {
        return true;  // `finish` does it
    }
    Look(STEP_HIT);
    const bool isAgain = move.command == TIMED && play.level > 0 && play.hits < move.hits[play.rank] && play.targets[0].unit->m_Hp > 0;
    for (Target& target : play.targets) {
        Hit(target, !isAgain);
    }
    play.time = 0.0f;
    return !isAgain || play.isOut || play.isMissed;
}

void End() {
    BTLUNIT* unit = s_Play.unit;
    Look(STEP_END);
    StopCommand();
    SetHelp(nullptr, ACHELP_STATE_HIDDEN, true);
    if (!s_Play.isOut) {
        unit->m_Position = unit->m_HomePosition;
        unit::ChangeStayPose(unit->m_Id);
        if (unit->m_WaitEvent.m_Func.m_Type == unit::UNITWORK_STRING) {
            unit->startWaitEvent();
        }
        // What the badges that drain HP and FP give back.
        const s32 hp = std::min(unit->m_HeartSuitoruPoint, unit->m_SuitoruPoint);
        const s32 fp = std::min(unit->m_FlowerSuitoruPoint, unit->m_SuitoruPoint);
        if (hp > 0) {
            unit::RunRecoverHpEvent(unit, hp);
        }
        if (fp > 0) {
            unit::RunRecoverFpEvent(unit, fp);
        }
    }  // else his damage event brings him home, or to the ground
    if (!IsForFriends(*s_Play.move)) {
        BattleAttackEndAll(unit->m_Id);
    }
    if (s_Play.move->command != SURE) {
        BattleActionCommandDeclareACResult(g_BattleWork->m_AC, &s_Play.hit, s_Play.level > 0 ? (s_Play.level >= MASH_LEVELS ? 2 : 1) : -1);
    }
    // The star power for it, as btl::InviteApInfoReport does. The report names our weapon, so it is cleared here too.
    AudienceWork* audience = g_BattleWork->m_Audience;
    audience->inviteApInfoReport(&audience->m_ApInfoReport);
    audience->m_ApInfoReport = AudienceApInfoReport();
    s_Play.set = nullptr;
    // On with the turn where it waits for the end of an attack.
    g_BattleWork->m_Command->m_ActWaitTime = 4.0f;
    g_BattleWork->m_SeqAct = BTLSEQ_ACT_ATTACK_WAIT;
}

void Run() {
    Play& play = s_Play;
    const Move& move = *play.move;
    play.time += pouch::g_PouchData->fieldTimeStep;
    switch (play.phase) {
    case PHASE_WALK:
        play.unit->m_Position = Mix(play.home, play.stand, play.time / WALK_FRAMES, 0.0f);
        if (play.time >= WALK_FRAMES) {
            unit::ChangeStayPose(play.unit->m_Id);
            SetPhase(PHASE_LOAD);
        }
        return;
    case PHASE_LOAD:
        if (move.command == SURE) {
            play.level = MASH_LEVELS;
            Look(STEP_COMMAND);
            SetPhase(PHASE_LEAD);
            return;
        }
        if (!GetDisplay(move.command)->isEntried()) {
            GetDisplay(move.command)->entry();  // it was still closing from the last time as the move began
        }
        if (GetDisplay(move.command)->isReady()) {
            StartCommand();
            Look(STEP_COMMAND);
            SetPhase(PHASE_COMMAND);
        } else if (play.time >= READY_FRAMES) {
            fprintf(stderr, "[own move] no display for the command\n");
            SetPhase(PHASE_LEAD);
        }
        return;
    case PHASE_COMMAND: {
        ACWork* work = g_BattleWork->m_AC;
        if (work->m_Step == AC_STEP_INIT) {
            return;  // its first frame comes after ours
        }
        if (work->m_Step == AC_STEP_READY) {
            work->m_Step = AC_STEP_START;
            if (move.command == TIMED) {
                SetPhase(PHASE_LEAD);
            }
            return;
        }
        const s32 level = ReadCommand();
        if (level < 0 && play.time < COMMAND_FRAMES) {
            return;
        }
        play.level = std::max(level, 0);
        StopCommand();
        SetPhase(PHASE_LEAD);
        return;
    }
    case PHASE_LEAD:
        if (play.time >= LEAD_FRAMES + move.lead) {
            if (move.command != TIMED && (Stays(move) || move.way == WAY_SLIDE)) {
                Judge();
            }
            if (!Stays(move)) {
                play.unit->changePoseType(move.way == WAY_RAM || move.way == WAY_SLIDE ? POSETYPE_RUN : POSETYPE_JUMP);
            }
            Look(STEP_ATTACK);
            SetPhase(PHASE_ATTACK);
        }
        return;
    case PHASE_ATTACK:
        if (Attack()) {
            StopCommand();
            if (move.finish != nullptr && !play.isOut) {
                move.finish(play.unit, play.rank, play.level, play.dealt);
            }
            play.stand = play.unit->m_Position;
            SetPhase(PHASE_REST);
        }
        return;
    case PHASE_REST:
        if (move.stylish > 0 && !play.isOut && !play.hasPressed && (hid::g_Manager->m_PadTrigger & hid::PAD_A) != 0) {
            // One press counts: too early or too late is none, as in the game.
            play.hasPressed = true;
            if (play.time < static_cast<f32>(move.stylish)) {
                Cheer(play.unit, play.hit);
                Look(STEP_STYLISH);
            }
        }
        if (play.time >= REST_FRAMES + move.rest || !Stays(move)) {
            SetPhase(PHASE_BACK);
            if (!play.isOut && move.way != WAY_STAND) {
                play.unit->changePoseType(POSETYPE_JUMP);
            }
        }
        return;
    case PHASE_BACK:
        if (move.way != WAY_STAND && !play.isOut) {
            play.unit->m_Position = Mix(play.stand, play.home, play.time / BACK_FRAMES, LEAP_HEIGHT);
            if (play.time < BACK_FRAMES) {
                return;
            }
        }
        End();
        return;
    }
}

/** A battle that ends in the middle of a move, as by its clock, leaves no sound or flame behind. */
pce::features::EachFrame s_Frame([] {
    if (s_Play.set != nullptr && (!g_BattleWork->m_Active || g_BattleWork->m_SeqStage == BATTLE_STAGE_END)) {
        Look(STEP_END);
        s_Play.set = nullptr;
    }
});

}  // namespace

MoveSet::MoveSet(s32 kind, s32 party, bool (*isOn)(), const char* hitBase, const Move* moves, s32 count)
    : kind(kind), party(party), isOn(isOn), hitBase(hitBase), moves(moves), count(count), weapons(new WEAPON[count]()) {
    GetSets().push_back(this);
}

bool IsPlaying() { return s_Play.set != nullptr; }

s32 GetPlayedStars() { return s_Play.set != nullptr && s_Play.move != nullptr ? s_Play.move->stars : 0; }

BTLUNIT* GetAim() {
    if (s_Play.set == nullptr || s_Play.targets.empty()) {
        return nullptr;
    }
    const Target& target = s_Play.targets[0];
    return g_BattleWork->m_Units[target.unitId] == target.unit ? target.unit : nullptr;
}

BTLUNIT* GetHero() {
    BTLUNIT* mario = g_BattleWork->getMario();
    return mario != nullptr && mario->m_Hp > 0 ? mario : nullptr;
}

}  // namespace own_moves
}  // namespace pce

using namespace wld::btl;
using namespace pce::own_moves;

void pce_OwnMovesUnitMoves(BTLUNIT* unit) {
    s_Play.set = nullptr;
    // With one hammer only, the game takes it at once: with a move beside it there is a list.
    if (unit != nullptr && FindSet(unit, seq::ACTCLASS_HAMMER) != nullptr) {
        g_BattleWork->m_BattleFlags &= ~BATTLEFLAG_COMMAND_SHORTCUT_HAMMER;
    }
}

s32 pce_AddOwnMoves(CommandWork* command, BTLUNIT* unit, s32 kind, s32 count) {
    MoveSet* set = FindSet(unit, kind);
    if (set == nullptr) {
        return count;
    }
    const s32 rank = GetRank(*set);
    s32 first = count;
    if (set->party >= 0) {
        // They take the place of his host's moves. Only the Tattle stays: the log and the HP bars hang on it.
        CommandWeapon kept[2];
        s32 keptCount = 0;
        for (s32 i = 0; i < count && keptCount < 2; i++) {
            if ((command->m_Weapons[i].m_Weapon->m_AttackFlags & data::WEAPON_ATTACK_FLAG_TATTLE) != 0) {
                kept[keptCount++] = command->m_Weapons[i];
            }
        }
        for (s32 i = 0; i < keptCount; i++) {
            command->m_Weapons[i] = kept[i];
        }
        first = keptCount;
    }
    const s32 room = sizeof(command->m_Weapons) / sizeof(command->m_Weapons[0]);
    s32 now = first;
    for (s32 i = 0; i < set->count && now < room; i++) {
        const Move& move = set->moves[i];
        if (move.rank > rank || !MakeListWeapon(*set, i)) {
            continue;
        }
        CommandWeapon& entry = command->m_Weapons[now++];
        entry.m_Weapon = &set->weapons[i];
        entry.m_ItemIndex = -1;
        strcpy(entry.m_ItemId, "ITEM_NULL");
        strcpy(entry.m_Name, move.name);
        entry.m_Icon = set->weapons[i].m_Icon;
        entry.m_Enable = false;
        entry.m_Disable = 0;
    }
    if (now == first) {
        return count;
    }
    if (set->party >= 0) {
        // His own come first, as the plain attack does in every list.
        std::rotate(command->m_Weapons, command->m_Weapons + first, command->m_Weapons + now);
    } else if (set->sort != nullptr) {
        set->sort(command, first, now);
    }
    return now;
}

bool pce_PlayOwnMove(BTLUNIT* unit) {
    if (s_Play.set == nullptr) {
        CommandWork* command = g_BattleWork->m_Command;
        const WEAPON* weapon = g_WeaponTargetWork.m_Weapon;
        // A mode of its own means that no command was chosen (he sleeps, gets up or comes out of hiding): the chosen weapon
        // is then still the one of his last turn.
        if (weapon == nullptr || unit == nullptr || unit->m_AttackEventMode != 0 || command->m_EventEnded || unit->m_Belong != unit::BTL_BELONG_PLAYER ||
            g_WeaponTargetWork.m_AttackUnitId != unit->m_Id || g_WeaponTargetWork.m_TargetCount <= 0) {
            return false;
        }
        for (MoveSet* set : GetSets()) {
            if (weapon >= set->weapons && weapon < set->weapons + set->count && command->m_ActKind == set->kind && IsFighter(*set, unit)) {
                Begin(set, set->moves[weapon - set->weapons], unit);
                break;
            }
        }
        if (s_Play.set == nullptr) {
            return false;
        }
    }
    Run();
    return true;
}

const WEAPON* pce_GetShownMove(const WEAPON* weapon) {
    if (weapon == nullptr || weapon->m_Name == nullptr) {
        return weapon;
    }
    for (MoveSet* set : GetSets()) {
        if (set->party < 0 || !set->isOn()) {
            continue;
        }
        for (s32 i = 0; i < set->count; i++) {
            if (strcmp(set->moves[i].row, weapon->m_Name) == 0 && MakeListWeapon(*set, i)) {
                return &set->weapons[i];
            }
        }
    }
    return weapon;
}
