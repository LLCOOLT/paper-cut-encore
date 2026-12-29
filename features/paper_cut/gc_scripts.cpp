// This game's half of features/gc_scripts/gc.h: what the scripts of Paper Cut's own moves see of a battle here, their weapons in this game's
// table, and the contexts in which gc_scripts.as steps them.
#include "port/superluigi.h"
#include "gc_scripts.h"
#include "linked_members.h"

#include <stdio.h>
#include <string.h>

#include <map>
#include <memory>
#include <string>
#include <utility>

#include "../gc_scripts/gc.h"
#include "../gc_scripts/luigi_moves.h"
#include "../gc_scripts/pm64_host.h"
#include "../gc_scripts/team_host.h"
#include "as/context.h"
#include "as/manager.h"
#include "as/register.h"
#include "as/string.h"
#include "encore/script_moves.h"
#include "framework/kit.h"
#include "framework/package.h"
#include "framework/scripts.h"
#include "pouch/pouch.h"
#include "wld/btl/ac.h"
#include "wld/btl/battle.h"
#include "wld/btl/command.h"
#include "wld/btl/constants.h"
#include "wld/btl/data/unit_data.h"
#include "wld/btl/seq_command.h"
#include "wld/btl/target.h"
#include "wld/btl/unit/btlunit.h"
#include "wld/btl/unit/constants.h"

using namespace wld::btl;
using wld::btl::unit::BTLUNIT;
using wld::btl::unit::UNITPARTS;

namespace gc_scripts {
namespace {

const char* const SCRIPT = "paper_cut/gc_scripts.as";
const char* const MAIN = "gcevt::main";
const int UNITS = 64;  // as many as the scripts know

as::ScriptHandle s_Script;
std::map<const as::Context*, int> s_Started;  // contexts made here that haven't begun: the event of each

// The attack that a script plays.
int s_Attack = 0, s_AttackUnit = -1;
double s_Time = 0.0;

as::ScriptHandle& GetScript() {
    if (s_Script.get() == nullptr) {
        s_Script = pce::features::LoadScript(SCRIPT);
    }
    return s_Script;
}

BTLUNIT* FindUnit(int index) { return g_BattleWork != nullptr && g_BattleWork->m_Active && index >= 0 && index < UNITS ? g_BattleWork->getUnit(index) : nullptr; }

// ---------------------------------------------------------------- the weapons

struct Own {
    data::WEAPON weapon;
    std::string name, title, about, help;
    data::WeaponAC windows[11];
    std::string windowNames[11];
};
std::map<const void*, std::unique_ptr<Own>>& GetOwns() {
    static auto& s_Owns = *new std::map<const void*, std::unique_ptr<Own>>();
    return s_Owns;
}

const char* Keep(std::string* text, const char* value) {
    *text = value != nullptr ? value : "";
    return text->empty() ? nullptr : text->c_str();
}

/** The game makes its tables as long as its own data: room for `count` more. */
template <class T>
void MakeRoom(snd::fnd::StringFind<T>* table, s32 count) {
    if (table->m_Count + count <= table->m_Capacity) {
        return;
    }
    const s32 capacity = table->m_Count + count + 256;
    snd::fnd::StringFind<T> longer(capacity);
    for (s32 i = 0; i < table->m_Count; i++) {
        longer.m_SearchData[i] = table->m_SearchData[i];
        longer.m_Sorted[i] = &longer.m_SearchData[table->m_Sorted[i] - table->m_SearchData];
    }
    std::swap(table->m_SearchData, longer.m_SearchData);
    std::swap(table->m_Sorted, longer.m_Sorted);
    table->m_Capacity = capacity;
}

/** The weapon as it is now: the scripts change some of theirs for a single hit. */
Own* Convert(const void* source) {
    if (source == nullptr) {
        return nullptr;
    }
    std::unique_ptr<Own>& own = GetOwns()[source];
    if (own == nullptr) {
        own = std::make_unique<Own>();
    }
    GcWeapon from;
    gcGetWeapon(source, &from);
    if (own->name.empty()) {
        own->name = "GC_MOVE_" + std::to_string(GetOwns().size()) + ":" + (from.name != nullptr ? from.name : "");
    }
    const data::WEAPON* const plain = data::GetWeapon("PARTY_WEAPON_PBM_NORMAL");
    if (plain == nullptr) {
        return nullptr;
    }
    data::WEAPON& w = own->weapon;
    w = *plain;
    w.m_Name = own->name.c_str();
    w.m_MsgName = Keep(&own->title, from.name);
    w.m_MsgExplain = Keep(&own->about, from.description);
    w.m_MsgAc = Keep(&own->help, from.help);
    w.m_MsgNote = nullptr;
    w.m_ItemId = "ITEM_NULL";
    w.m_Accuracy = from.accuracy;
    w.m_ItemValue = from.fp;
    w.m_SpCost = from.sp;
    w.m_BingoRate = from.bingo;
    w.m_DamageFunction = !from.hasPower ? nullptr : from.isPartyPower ? "weaponGetPowerFromPartyAttackLv" : "weaponGetPowerDefault";
    for (int i = 0; i < 8; i++) {
        w.m_RawPower[i] = from.power[i];
    }
    w.m_FPDamageFunction = from.hasFpPower ? "weaponGetFPPowerDefault" : nullptr;
    w.m_FPRawPower = from.fpPower[0];
    w.m_TargetFlags = from.targets;
    w.m_AttackFlags = from.reach;
    w.m_Element = from.element;
    w.m_DamagePattern = from.pattern;
    w.m_CounterAllowed = from.superguards;
    w.m_SpecialFlags = from.special;
    w.m_CounterResistFlags = from.resists;
    w.m_ChoiceFlags = from.choice;
    w.m_ActionLv = from.level;
    w.m_AttackEvent = MAIN;
    for (int i = 0; i < 4; i++) {
        w.m_StageEffectRates[i] = from.stage[i];
    }
    w.m_FallFrameRate = from.stage[7];
    w.m_ObjectFallRate = from.stage[8];
    w.m_SubScript = nullptr;
    w.m_SubScriptFunc = nullptr;
    // The statuses and the cures are all numbers that lie together.
    memset(&w.m_SleepRate, 0, offsetof(data::WEAPON, m_WakeupRate) - offsetof(data::WEAPON, m_SleepRate));
    w.m_SleepRate = from.sleep[0], w.m_SleepTurn = from.sleep[1];
    w.m_StopRate = from.stop[0], w.m_StopTurn = from.stop[1];
    w.m_GuruguruRate = from.dizzy[0], w.m_GuruguruTurn = from.dizzy[1];
    w.m_PoisonRate = from.poison[0], w.m_PoisonTurnMin = w.m_PoisonTurn = from.poison[1], w.m_PoisonStrength = from.poison[2];
    w.m_KonranRate = from.confuse[0], w.m_KonranTurn = from.confuse[1];
    w.m_BiribiriRate = from.electric[0], w.m_BiribiriTurn = from.electric[1];
    w.m_YokeyokeRate = from.dodgy[0], w.m_YokeyokeTurn = from.dodgy[1];
    w.m_FireRate = from.burn[0], w.m_FireTurn = from.burn[1];
    w.m_FreezeRate = from.freeze[0], w.m_FreezeTurn = from.freeze[1];
    w.m_SizeChangeRate = from.size[0], w.m_SizeChangeTurn = from.size[1], w.m_SizeChangeStrength = from.size[2];
    w.m_AttackChangeRate = from.attack[0], w.m_AttackChangeTurn = from.attack[1], w.m_AttackChangeStrength = from.attack[2];
    w.m_DefenceChangeRate = from.defense[0], w.m_DefenceChangeTurn = from.defense[1], w.m_DefenceChangeStrength = from.defense[2];
    w.m_AllergyRate = from.allergic[0], w.m_AllergyTurn = from.allergic[1];
    w.m_KillRate = from.ohko, w.m_ChargeTurn = from.charge;
    w.m_QuickRate = from.fast[0], w.m_QuickTurn = from.fast[1];
    w.m_SlowRate = from.slow[0], w.m_SlowTurn = from.slow[1];
    w.m_BikkuriRate = from.fright, w.m_BlowRate = from.gale;
    w.m_CounterTurn = from.payback, w.m_BombCounterTurn = from.holdFast;
    w.m_TransRate = from.invisible[0], w.m_TransTurn = from.invisible[1];
    w.m_RegenerationHpTurn = from.hpRegen[0], w.m_RegenerationHpStrength = from.hpRegen[1];
    w.m_RegenerationFpTurn = from.fpRegen[0], w.m_RegenerationFpStrength = from.fpRegen[1];
    if (data::GetWeapon(w.m_Name) != &w) {
        MakeRoom(&data::g_WeaponTable, 1);
        MakeRoom(&data::g_WeaponACTable, 11);
        data::AddWeapon(w.m_Name, &w);
        // The time in which a timed press counts, by the difficulty and the presses before it: as for the Headbonk.
        for (int i = 0; i < 11; i++) {
            const data::WeaponAC* const like = data::g_WeaponACTable.Get(("PARTY_WEAPON_PKR_NORMAL_JUMP_" + std::to_string(i)).c_str());
            if (like != nullptr) {
                own->windows[i] = *like;
                own->windowNames[i] = own->name + "_" + std::to_string(i);
                data::AddWeaponAC(own->windowNames[i].c_str(), &own->windows[i]);
            }
        }
    }
    return own.get();
}

/** The scripts' weapon whose copy this is, or null. */
const void* FindSource(const data::WEAPON* weapon) {
    for (const auto& [source, own] : GetOwns()) {
        if (&own->weapon == weapon) {
            return source;
        }
    }
    return nullptr;
}

// ---------------------------------------------------------------- what gc_scripts.as asks

/** Which event this context steps: the attack of the unit it runs for, or one that a script started. */
int Take() {
    as::Context* const context = as::Context::current();
    int id = 0;
    const auto found = s_Started.find(context);
    if (found != s_Started.end()) {
        id = found->second;
        s_Started.erase(found);
    } else if (BTLUNIT* const unit = FindUnit(static_cast<int>(context->m_BattleUnitId))) {
        const void* const source = FindSource(g_WeaponTargetWork.m_Weapon);
        GcWeapon weapon = {};
        if (source != nullptr) {
            gcGetWeapon(source, &weapon);
        }
        if (weapon.script != nullptr) {
            if (s_Attack != 0) {
                gcEventStop(s_Attack);
            }
            id = gcEventStart(weapon.script, unit->m_Id, 1);
            s_Attack = id;
            s_AttackUnit = unit->m_Id;
            fprintf(stderr, "[scripts] unit %d plays %s\n", unit->m_Id, weapon.name != nullptr ? weapon.name : "?");
        }
    }
    context->done();
    return id;
}
int Step(int id) {
    const int step = id != 0 ? gcEventStep(id) : GC_STEP_END;
    if (step == GC_STEP_END && id == s_Attack) {
        luigiHostPose(nullptr);
        s_Attack = 0;
    }
    as::Context::current()->done();
    return step;
}
int GetInt(int id, int index) {
    const int value = gcArgInt(id, index);
    as::Context::current()->done();
    return value;
}
f32 GetFloat(int id, int index) {
    const f32 value = gcArgFloat(id, index);
    as::Context::current()->done();
    return value;
}
void SetInt(int id, int index, int value) {
    gcArgSetInt(id, index, value);
    as::Context::current()->done();
}
void SetFloat(int id, int index, f32 value) {
    gcArgSetFloat(id, index, value);
    as::Context::current()->done();
}
/** A unit that the script names: its own by its number, since the context may run for another. */
int GetUnitArg(int id, int index) {
    int unit = gcArgInt(id, index);
    if (unit == unit::BTLID_SELF) {
        unit = gcEventGetUnit(id);
    }
    as::Context::current()->done();
    return unit;
}
/** Whether the unit is still in the fight. (The game's own questions about a hit don't ask.) */
bool IsThere(int unit) {
    as::Context::current()->done();
    return FindUnit(unit) != nullptr;
}
as::string GetText(int id, int index) {
    const char* const text = static_cast<const char*>(gcArgPointer(id, index));
    as::Context::current()->done();
    return as::string(text != nullptr ? text : "");
}
as::string GetWeaponArg(int id, int index) {
    Own* const own = Convert(gcArgPointer(id, index));
    as::Context::current()->done();
    return as::string(own != nullptr ? own->name.c_str() : "");
}
/** The weapon chosen in the menu, as the script knows it. */
void SetChosenWeapon(int id, int index) {
    gcArgSetPointer(id, index, FindSource(g_WeaponTargetWork.m_Weapon));
    as::Context::current()->done();
}
void DrainBadges(int id) {
    if (BTLUNIT* const unit = FindUnit(gcEventGetUnit(id))) {
        const s32 hp = std::min(unit->m_HeartSuitoruPoint, unit->m_SuitoruPoint), fp = std::min(unit->m_FlowerSuitoruPoint, unit->m_SuitoruPoint);
        if (hp > 0) {
            unit::RunRecoverHpEvent(unit, hp);
        }
        if (fp > 0) {
            unit::RunRecoverFpEvent(unit, fp);
        }
    }
    as::Context::current()->done();
}

/** A sound by the script's name for it. */
void Sound(int id, int index) {
    pm64HostSound(static_cast<const char*>(gcArgPointer(id, index)));
    as::Context::current()->done();
}
/** A Bros. Attack or a duo move plays: its poses are of those who are seen. */
bool IsTeam() {
    as::Context::current()->done();
    return teamMoveNow() >= 0;
}
/** One of Luigi's partners plays: the kind of the pose that his script names, by this game's number; else 0. */
int GetNamedPose(int id, int index) {
    as::Context::current()->done();
    const BTLUNIT* const unit = FindUnit(gcArgInt(id, 0) == unit::BTLID_SELF ? gcEventGetUnit(id) : gcArgInt(id, 0));
    const int luigis = unit != nullptr && unit->m_KindId == UNITKIND_PARTY ? linked::GetWornLuigi(g_BattleWork->getPartyId(unit->m_Kind)) : 0;
    if (luigis == 0) {
        return 0;
    }
    const char* const name = static_cast<const char*>(gcArgPointer(id, index));
    const int kind = luigiPoseKind(luigis, name);
    if (luigis == PORT_SL_FRIEND_PATTY) {
        luigiHostPose(name);
    }
    return kind == -1 ? POSETYPE_ATTACK : kind == -2 ? POSETYPE_APPEAL : kind >= 28 ? kind + 5 : kind;
}
/** A pose of a kind comes now: the one by name is over. */
void EndNamedPose() {
    luigiHostPose(nullptr);
    as::Context::current()->done();
}
/** The rank of the partner that the script runs for. */
int GetRank(int id) {
    const BTLUNIT* const unit = FindUnit(gcEventGetUnit(id));
    as::Context::current()->done();
    return unit != nullptr ? pm64HostRank(g_BattleWork->getPartyId(unit->m_Kind)) : 0;
}
/** How full the gauge of the command is that fills once: 0 to 100. */
int GetGauge() {
    as::Context::current()->done();
    return g_BattleWork != nullptr && g_BattleWork->m_AC != nullptr ? static_cast<int>(g_BattleWork->m_AC->m_PowerGauge) : 0;
}

as::RegisterNamespace s_Namespace("gc");
as::RegisterGlobalFunction s_Take("gc", asFUNCTION(Take), "int Take()");
as::RegisterGlobalFunction s_Step("gc", asFUNCTION(Step), "int Step(int id)");
as::RegisterGlobalFunction s_GetInt("gc", asFUNCTION(GetInt), "int I(int id, int index)");
as::RegisterGlobalFunction s_GetFloat("gc", asFUNCTION(GetFloat), "float F(int id, int index)");
as::RegisterGlobalFunction s_SetInt("gc", asFUNCTION(SetInt), "void SetI(int id, int index, int value)");
as::RegisterGlobalFunction s_SetFloat("gc", asFUNCTION(SetFloat), "void SetF(int id, int index, float value)");
as::RegisterGlobalFunction s_FindUnit("gc", asFUNCTION(GetUnitArg), "int U(int id, int index)");
as::RegisterGlobalFunction s_IsThere("gc", asFUNCTION(IsThere), "bool IsThere(int unit)");
as::RegisterGlobalFunction s_GetText("gc", asFUNCTION(GetText), "string S(int id, int index)");
as::RegisterGlobalFunction s_GetWeapon("gc", asFUNCTION(GetWeaponArg), "string W(int id, int index)");
as::RegisterGlobalFunction s_SetWeapon("gc", asFUNCTION(SetChosenWeapon), "void SetChosenWeapon(int id, int index)");
as::RegisterGlobalFunction s_Sound("gc", asFUNCTION(Sound), "void Sound(int id, int index)");
as::RegisterGlobalFunction s_GetRank("gc", asFUNCTION(GetRank), "int GetRank(int id)");
as::RegisterGlobalFunction s_GetGauge("gc", asFUNCTION(GetGauge), "int GetGauge()");
as::RegisterGlobalFunction s_IsTeam("gc", asFUNCTION(IsTeam), "bool IsTeam()");
as::RegisterGlobalFunction s_NamedPose("gc", asFUNCTION(GetNamedPose), "int GetNamedPose(int id, int index)");
as::RegisterGlobalFunction s_EndNamedPose("gc", asFUNCTION(EndNamedPose), "void EndNamedPose()");
as::RegisterGlobalFunction s_Drain("gc", asFUNCTION(DrainBadges), "void DrainBadges(int id)");

/** The attack was cut short: by a counter, or by the battle's end. */
void Watch() {
    s_Time += pouch::g_PouchData != nullptr ? pouch::g_PouchData->fieldTimeStep : 0.0f;
    if (g_BattleWork == nullptr || !g_BattleWork->m_Active) {
        if (s_AttackUnit >= 0) {
            gcEventStopAll();
            teamMoveCut(-1);
            s_Attack = 0;
            s_AttackUnit = -1;
            s_Started.clear();
        }
        return;
    }
    if (s_Attack != 0) {
        BTLUNIT* const unit = FindUnit(s_AttackUnit);
        if (unit == nullptr || !unit::IsEventRunning(unit->m_AttackEventContext)) {
            fprintf(stderr, "[scripts] cut short\n");
            luigiHostPose(nullptr);
            luigiHostRing(-2, nullptr);
            gcEventStop(s_Attack);
            s_Attack = 0;
            gcMoveCut(s_AttackUnit);
        }
    }
}
pce::features::EachFrame s_Watch(Watch);

}  // namespace

const data::WEAPON* GetWeapon(const void* weapon) {
    Own* const own = Convert(weapon);
    return own != nullptr ? &own->weapon : nullptr;
}

}  // namespace gc_scripts

using namespace gc_scripts;

const as::ScriptHandle* pce_GetMoveScript(const char* function) {
    if (function == nullptr || strcmp(function, MAIN) != 0) {
        return nullptr;
    }
    return GetScript().get() != nullptr ? &s_Script : nullptr;
}

extern "C" {

void gcHostRun(int id) {
    if (GetScript().get() == nullptr) {
        gcEventStop(id);
        return;
    }
    const as::ContextHandle context = as::g_Manager->createContext("gcevt", s_Script, "void gcevt::main()", 0, 0, as::CONTEXT_MAIN_THREAD);
    if (context.get() == nullptr) {
        gcEventStop(id);
        return;
    }
    context->m_BattleUnitId = gcEventGetUnit(id);
    s_Started[context.get()] = id;
}
void teamHostWaitFor(int index, int id) {
    BTLUNIT* const unit = FindUnit(index);
    for (const auto& [context, event] : s_Started) {
        if (event == id && unit != nullptr) {
            unit->m_AttackEventContext = as::ContextHandle(const_cast<as::Context*>(context));
        }
    }
}
double gcHostTime(void) { return s_Time; }
int gcHostIsInBattle(void) { return g_BattleWork != nullptr && g_BattleWork->m_Active; }

void gcHostGetCommand(GcCommand* command) {
    *command = {};
    if (!gcHostIsInBattle() || g_BattleWork->m_AC == nullptr) {
        return;
    }
    const auto& ac = *g_BattleWork->m_AC;
    command->isRunning = ac.m_MainFunc != nullptr && ac.m_Result == wld::btl::ac::ACSTATUS_WAIT;
    command->result = ac.m_Result == wld::btl::ac::ACSTATUS_SUCCESS ? 2 : 0;
    for (int i = 0; i < 8; ++i) {
        command->outputs[i] = ac.m_OutputParams[i];
    }
    command->lights = ac.m_SignalHits;
    command->fill = ac.m_RepeatLvGauge / 100.0f;
}

static void Put(float* to, const math::Vec3& from) { to[0] = from.get_x(), to[1] = from.get_y(), to[2] = from.get_z(); }

int gcHostGetUnit(int index, GcUnit* g) {
    BTLUNIT* const unit = FindUnit(index);
    if (unit == nullptr || unit->m_Parts == nullptr) {
        return 0;
    }
    memset(g, 0, sizeof(*g));
    g->id = index;
    g->kind = unit->m_KindId == UNITKIND_MARIO ? GC_UNIT_MARIO : unit->m_KindId == UNITKIND_PARTY ? GC_UNIT_PARTNER : unit->m_KindId == UNITKIND_ENEMY ? GC_UNIT_FOE : GC_UNIT_OTHER;
    g->party = g->kind == GC_UNIT_PARTNER ? g_BattleWork->getPartyId(unit->m_Kind) : 0;
    g->side = unit->m_Belong;
    g->hp = unit->m_Hp, g->maxHp = unit->m_MaxHp, g->fp = unit->getFp(), g->maxFp = unit->getMaxFp(), g->level = unit->m_Rank;
    Put(g->position, unit->m_Position);
    Put(g->home, unit->m_HomePosition);
    Put(g->displayOffset, unit->m_DispOffset);
    Put(g->rotation, unit->m_Rotate);
    Put(g->rotationOffset, unit->m_RotateOffset);
    Put(g->baseRotation, unit->m_BaseRotate);
    Put(g->scale, unit->m_Scale);
    Put(g->baseScale, unit->m_BaseScale);
    g->width = unit->m_Width, g->height = unit->m_Height;
    g->attributes = unit->m_Attribute, g->statusFlags = unit->m_StatusFlags, g->tokens = unit->m_Token;
    g->damagePattern = unit->m_DamagePattern, g->damageCode = static_cast<int>(unit->m_DamageCode);
    g->isDamageRunning = unit::IsEventRunning(unit->m_DamageEventContext);
    g->swallowRate = unit->m_SwallowParam;
    g->faceDirection = unit->m_FaceDirection;
    g->hpDamageTaken = unit->m_HpDamage, g->totalHpDamage = unit->m_TotalHpDamage;
    for (int i = 0; i < 16; ++i) {
        g->work[i] = unit->m_UnitWork[i].getInt();
    }
    g->moves = unit->m_MoveCount;
    Put(g->faceHit, unit->m_BintaHitOffset);
    for (UNITPARTS* parts = unit->m_Parts; parts != nullptr && g->partCount < 8; parts = parts->m_Next) {
        g->partIds[g->partCount] = parts->getId();
        g->partAttributes[g->partCount] = parts->m_Attribute;
        g->partDefence[g->partCount] = parts->m_Defence[0];
        g->partCounterAttributes[g->partCount++] = parts->m_CounterAttribute;
    }
    return 1;
}

void gcHostSetUnit(int index, const GcUnit* before, const GcUnit* after) {
    BTLUNIT* const unit = FindUnit(index);
    if (unit == nullptr) {
        return;
    }
    const auto put = [](math::Vec3* to, const float* was, const float* now) {
        if (memcmp(was, now, 3 * sizeof(float)) != 0) {
            to->set_x(now[0]), to->set_y(now[1]), to->set_z(now[2]);
        }
    };
    put(&unit->m_Position, before->position, after->position);
    put(&unit->m_HomePosition, before->home, after->home);
    put(&unit->m_DispOffset, before->displayOffset, after->displayOffset);
    put(&unit->m_Rotate, before->rotation, after->rotation);
    put(&unit->m_RotateOffset, before->rotationOffset, after->rotationOffset);
    put(&unit->m_Scale, before->scale, after->scale);
    put(&unit->m_BaseScale, before->baseScale, after->baseScale);
    unit->m_Attribute ^= before->attributes ^ after->attributes;
    unit->m_StatusFlags ^= before->statusFlags ^ after->statusFlags;
    unit->m_Token ^= before->tokens ^ after->tokens;
    int part = 0;
    for (UNITPARTS* parts = unit->m_Parts; parts != nullptr && part < after->partCount; parts = parts->m_Next, part++) {
        parts->m_CounterAttribute ^= before->partCounterAttributes[part] ^ after->partCounterAttributes[part];
    }
    if (before->faceDirection != after->faceDirection) {
        unit->m_FaceDirection = after->faceDirection;
    }
    if (before->moves != after->moves) {
        unit->m_MoveCount = after->moves;
    }
    if (before->hp != after->hp) {
        unit->setHp(static_cast<s16>(after->hp));
    }
    unit->m_DamagePattern = after->damagePattern;
    unit->m_DamageCode = static_cast<u32>(after->damageCode);
}
void gcHostStopDamageEvent(int index) {
    if (BTLUNIT* const unit = FindUnit(index)) {
        as::g_Manager->stopContext(unit->m_DamageEventContext, true);
    }
}
void gcHostGetStatus(int index, int status, int* turns, int* strength) {
    s32 turn = 0, power = 0;
    if (BTLUNIT* const unit = FindUnit(index)) {
        unit->getStatus(status, &turn, &power);
    }
    *turns = turn, *strength = power;
}
void gcHostSetStatus(int index, int status, int turns, int strength) {
    if (BTLUNIT* const unit = FindUnit(index)) {
        unit->setStatus(status, turns, strength);
    }
}
void gcHostDamageDirect(int attacker, int target, int part, int damage, int fpDamage, unsigned result) {
    BTLUNIT* const unit = FindUnit(target);
    UNITPARTS* const parts = unit != nullptr ? unit->getParts(part) : nullptr;
    if (parts != nullptr) {
        BattleDamageDirect(attacker, unit, parts, damage, fpDamage, 0, result, 0, 0, 0, false, -1, 0);
    }
}
int gcHostGetTargetNow(void) { return g_WeaponTargetWork.m_Current; }
void gcHostSetTargetNow(int number) { g_WeaponTargetWork.m_Current = number; }
int gcHostHasBlowEvent(int index) {
    BTLUNIT* const unit = FindUnit(index);
    return unit != nullptr && unit::FindUnitData(unit, BATTLEDATAINDEX_DMG_BLOW_DEAD_EVENT).m_Value.i != 0;
}
int gcHostGetTargets(int (*targets)[2], int room) {
    int count = 0;
    for (int i = 0; i < g_WeaponTargetWork.m_TargetCount && count < room; i++) {
        const WeaponTarget& target = g_WeaponTargetWork.m_Targets[g_WeaponTargetWork.m_Order[i]];
        targets[count][0] = target.m_UnitId;
        targets[count++][1] = target.m_PartsId;
    }
    return count;
}
}  // extern "C"
