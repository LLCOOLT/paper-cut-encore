#include "look_ahead.h"

#include <string.h>

#include <algorithm>
#include <functional>
#include <map>
#include <random>
#include <set>
#include <thread>
#include <unordered_map>

#include "as/context.h"
#include "as/manager.h"
#include "as/script.h"
#include "as/string.h"
#include "encore/script_calls.h"
#include "math/random.h"
#include "wld/btl/battle.h"
#include "wld/btl/data/unit_data.h"
#include "wld/btl/target.h"
#include "wld/btl/unit/btlunit.h"
#include "wld/btl/unit/parts.h"

namespace look_ahead {
namespace {

using namespace wld::btl;
using unit::BTLUNIT;

const int RUNS = 40;
const int CALLS_MAX = 4000;  // a script that waits for something that never happens here

/** What a function of the game means to the look ahead. */
enum Kind {
    KIND_OTHER,     // does something to the battle
    KIND_QUESTION,  // only answers
    KIND_NOTE,      // the unit's own notes, which are put back afterwards
    KIND_CHANCE,
    KIND_SAMPLE,    // makes the list of a weapon's targets
    KIND_CHOICE,    // takes one of them
    KIND_DECLARE,   // the attack begins
    KIND_STRIKE,    // a weapon is used
    KIND_CALL,      // another unit comes
    KIND_MOVE,      // the unit goes somewhere, and the call takes until it is there
    KIND_WAIT,
};

bool IsOneOf(const char* name, std::initializer_list<const char*> names) {
    return std::any_of(names.begin(), names.end(), [name](const char* other) { return strcmp(name, other) == 0; });
}

bool BeginsWith(const char* text, const char* begin) { return strncmp(text, begin, strlen(begin)) == 0; }

Kind GetMethodKind(asIScriptFunction* function) {
    const char* space = function->GetObjectType()->GetNamespace();
    const char* name = function->GetName();
    // Strings, vectors and arrays belong to the script alone; of the game's objects only what can't change them.
    const bool isPlain = *space == '\0' || strcmp(space, "math") == 0 || strcmp(space, "as") == 0;
    return isPlain || function->IsReadOnly() || BeginsWith(name, "$beh") || BeginsWith(name, "_beh") || BeginsWith(name, "op")
               ? KIND_QUESTION
               : KIND_OTHER;
}

Kind GetFunctionKind(asIScriptFunction* function) {
    if (function->GetObjectType() != nullptr) {
        return GetMethodKind(function);
    }
    const char* space = function->GetNamespace();
    const char* name = function->GetName();
    if (IsOneOf(name, {"Randi", "Randf", "Rnd", "DrawLots", "EnemyItemUseCheck"})) {
        return KIND_CHANCE;
    }
    if (strcmp(space, "math") == 0 || strcmp(space, "util") == 0) {
        return strcmp(name, "Seed") == 0 ? KIND_OTHER : KIND_QUESTION;
    }
    if (IsOneOf(name, {"wait_frame", "wait_msec"})) {
        return KIND_WAIT;
    }
    if (!BeginsWith(space, "btl")) {
        return IsOneOf(name, {"busy", "format"}) || BeginsWith(name, "Get") || BeginsWith(name, "Is") ? KIND_QUESTION : KIND_OTHER;
    }
    if (strcmp(name, "SamplingEnemy") == 0) {
        return KIND_SAMPLE;
    }
    if (strcmp(name, "ChoiceSamplingEnemy") == 0) {
        return KIND_CHOICE;
    }
    if (IsOneOf(name, {"AttackDeclare", "AttackDeclareAll"})) {
        return KIND_DECLARE;
    }
    if (IsOneOf(name, {"PreCheckDamage", "CheckDamage", "EnemyItemUse", "PayWeaponCost"})) {
        return KIND_STRIKE;
    }
    if (strcmp(name, "SpawnUnit") == 0) {
        return KIND_CALL;
    }
    if (IsOneOf(name, {"MovePosition", "JumpPosition", "DivePosition", "FallPosition", "EllipseMovePosition"})) {
        return KIND_MOVE;
    }
    if (IsOneOf(name, {"SetUnitWork", "SetUnitWorkFloat", "AddUnitWork", "AddUnitWorkFloat", "SetPartsWork", "SetPartsWorkFloat",
                       "AddPartsWork", "AddPartsWorkFloat"})) {
        return KIND_NOTE;
    }
    // Named like questions, but they do something.
    if (IsOneOf(name, {"GetAndRunConfuseActEvent", "GetItem", "GetBackItem", "CheckDamageTeresaTrans"})) {
        return KIND_OTHER;
    }
    const bool isAsking = BeginsWith(name, "Get") || BeginsWith(name, "Is") || BeginsWith(name, "Check") || BeginsWith(name, "Has") ||
                          BeginsWith(name, "get_") || strstr(name, "_get") != nullptr ||
                          IsOneOf(name, {"AnimeGetNameCurrent", "AnimeCmpNameCurrent", "FtoF", "FtoMsec", "FrameToMsec", "MsecToFrame",
                                         "yoshi_exist", "CalculateFaceDirection"});
    return isAsking ? KIND_QUESTION : KIND_OTHER;
}

/**
 * Whether a question's answer is the same when the unit's turn comes as it is now, whatever happens until then. The others
 * (its HP, its notes, statuses, the number of the turn, the story) may choose another move by then.
 */
bool IsLasting(asIScriptFunction* function) {
    const char* space = function->GetNamespace();
    if (function->GetObjectType() != nullptr) {
        return strncmp(function->GetObjectType()->GetNamespace(), "sw", 2) != 0;
    }
    return !BeginsWith(space, "btl") ||
           IsOneOf(function->GetName(),
                   {"GetEnemyBelong", "GetFriendBelong", "GetFirstAttackTarget", "GetOverTurnCount", "GetPosition", "GetHomePosition", "GetHitPosition",
                    "GetPartsPosition", "GetFaceDirection", "CalculateFaceDirection", "GetHeight", "GetWidth", "GetScale", "GetRotate", "GetPartsRotate",
                    "GetStatusMg", "GetBodyId", "GetUnitId", "GetUnitKind", "GetUnitKindId", "GetUnitKindBase", "GetChrHandle", "GetLocatorWorldPos",
                    "GetParameterInt", "GetParameterFloat", "GetGameSpeed", "CheckToken", "CheckBattleFlag", "IsFirstAttack", "GetMoveFrame",
                    "FtoF", "FtoMsec", "FrameToMsec", "MsecToFrame", "yoshi_exist", "AnimeGetNameCurrent", "AnimeCmpNameCurrent"});
}

Kind GetKind(asIScriptFunction* function) {
    static std::unordered_map<int, Kind> s_Kinds;
    const auto known = s_Kinds.find(function->GetId());
    if (known != s_Kinds.end()) {
        return known->second;
    }
    const Kind kind = GetFunctionKind(function);
    s_Kinds[function->GetId()] = kind;
    return kind;
}

/** Where the argument `index` lies: a number takes one entry, one of eight bytes or a pointer two. */
u32* GetArgument(asIScriptFunction* function, u32* args, asUINT index) {
    for (asUINT i = 0; i < index; i++) {
        int type = 0;
        asDWORD flags = 0;
        function->GetParam(i, &type, &flags);
        const bool isPointer = (flags & asTM_INOUTREF) != 0 || (type & asTYPEID_MASK_OBJECT) != 0;
        args += isPointer || type == asTYPEID_INT64 || type == asTYPEID_UINT64 || type == asTYPEID_DOUBLE ? 2 : 1;
    }
    return args;
}

template <class T>
T* GetPointer(asIScriptFunction* function, u32* args, asUINT index) {
    T* pointer = nullptr;
    memcpy(&pointer, GetArgument(function, args, index), sizeof(pointer));
    return pointer;
}

/** The weapon among the arguments, by its name, or null. */
data::WEAPON* GetWeaponArgument(asIScriptFunction* function, u32* args) {
    static const int s_StringType = as::g_Engine->GetTypeIdByDecl("string");
    for (asUINT i = 0; i < function->GetParamCount(); i++) {
        int type = 0;
        function->GetParam(i, &type);
        if ((type & asTYPEID_MASK_SEQNBR) == (s_StringType & asTYPEID_MASK_SEQNBR) && (type & asTYPEID_MASK_OBJECT) != 0) {
            const as::string* name = GetPointer<const as::string>(function, args, i);
            return name != nullptr ? data::GetWeapon(name->c_str()) : nullptr;
        }
    }
    return nullptr;
}

u32 GetDice(u32 first, size_t count) { return first + 0x9e3779b9u * static_cast<u32>(count + 1); }

void ReadTargets(Move* move) {
    const WeaponTargetWork& work = g_WeaponTargetWork;
    move->targets.clear();
    for (s32 i = 0; i < work.m_TargetCount; i++) {
        const WeaponTarget& entry = work.m_Targets[work.m_Order[i]];
        const bool isKnown = std::any_of(move->targets.begin(), move->targets.end(),
                                         [&entry](const Target& target) { return target.unit == entry.m_UnitId; });
        if (!isKnown) {
            Target target;
            target.unit = entry.m_UnitId;
            target.parts = entry.m_PartsId;
            target.place = math::Vec3(entry.m_Position[0], entry.m_Position[1], entry.m_Position[2]);
            move->targets.push_back(target);
        }
    }
}

// ---------------------------------------------------------------------------------------------------------------------
// The look ahead
// ---------------------------------------------------------------------------------------------------------------------

std::thread::id s_Thread;  // the one that looks ahead and steers; other threads run scripts of the field

struct Look {
    asIScriptContext* context = nullptr;
    Move move;
    data::WEAPON* weapon = nullptr;  // the last one a target was looked for with
    bool isMove = false;             // the run came as far as an attack
    bool isOpen = false;             // chance or the state of the battle had a part in it
    bool holdsItem = false;
    int calls = 0;
};
Look s_Look;

/** `function` leaves open what the unit will do in its next turn. */
void Open(const asIScriptFunction* function) {
    static const bool s_IsLogged = getenv("PCE_FOES_LOG") != nullptr;
    if (s_IsLogged && !s_Look.isOpen) {
        fprintf(stderr, "[look] open by %s::%s\n", function->GetNamespace(), function->GetName());
    }
    s_Look.isOpen = true;
}

pce_CallAnswer WatchLook(asIScriptContext* context, asIScriptFunction* function, u32* args) {
    if (std::this_thread::get_id() != s_Thread || context != s_Look.context) {
        return PCE_CALL_RUN;
    }
    if (++s_Look.calls > CALLS_MAX) {
        return PCE_CALL_STOP;
    }
    static const bool s_IsTraced = getenv("PCE_LOOK_TRACE") != nullptr;
    if (s_IsTraced) {
        fprintf(stderr, "[look] %d: %s::%s, kind %d\n", s_Look.calls, function->GetNamespace(), function->GetName(), GetKind(function));
    }
    Move& move = s_Look.move;
    const auto end = [&move](data::WEAPON* weapon) {
        move.weapon = weapon;
        s_Look.isMove = true;
        return PCE_CALL_STOP;
    };
    switch (GetKind(function)) {
    case KIND_QUESTION:
        if (!IsLasting(function)) {
            Open(function);
        }
        return PCE_CALL_RUN;
    case KIND_NOTE:
        return PCE_CALL_RUN;
    case KIND_CHANCE:
        // (whoever holds nothing uses nothing)
        if (strcmp(function->GetName(), "EnemyItemUseCheck") != 0 || s_Look.holdsItem) {
            Open(function);
        }
        math::g_RandomEngine.seed(GetDice(move.dice, move.chances.size()));
        move.chances.push_back(function->GetId());
        return PCE_CALL_RUN;
    case KIND_SAMPLE:
        move.targets.clear();
        move.chosen = Target();
        s_Look.weapon = GetWeaponArgument(function, args);
        return s_Look.weapon != nullptr ? PCE_CALL_RUN : PCE_CALL_STOP;
    case KIND_CHOICE: {
        data::WEAPON* weapon = GetWeaponArgument(function, args);
        if (weapon == nullptr) {
            return PCE_CALL_STOP;
        }
        s_Look.weapon = weapon;
        ReadTargets(&move);
        // The game's own choice, made here so that its result is known.
        math::g_RandomEngine.seed(GetDice(move.dice, move.chances.size()));
        move.chances.push_back(function->GetId());
        wld::btl::ChoiceSamplingEnemy(&g_WeaponTargetWork, weapon->m_ChoiceFlags, &move.chosen.unit, &move.chosen.parts);
        *GetPointer<s32>(function, args, 1) = move.chosen.unit;
        *GetPointer<s32>(function, args, 2) = move.chosen.parts;
        return PCE_CALL_LEAVE_OUT;
    }
    case KIND_DECLARE:
        return s_Look.weapon != nullptr ? end(s_Look.weapon) : PCE_CALL_LEAVE_OUT;
    case KIND_STRIKE: {
        data::WEAPON* weapon = GetWeaponArgument(function, args);
        weapon = weapon != nullptr ? weapon : s_Look.weapon;
        return weapon != nullptr ? end(weapon) : PCE_CALL_STOP;
    }
    case KIND_CALL:
        return end(nullptr);
    default: {
        static const bool s_IsLogged = getenv("PCE_FOES_LOG") != nullptr;
        static std::set<int> s_LeftOut;
        if (s_IsLogged && s_LeftOut.insert(function->GetId()).second) {
            fprintf(stderr, "[look] leaves out %s\n", function->GetDeclaration(true, true));
        }
        // A reference to nothing can't be read: what comes after such a call is not known.
        asDWORD flags = 0;
        function->GetReturnTypeId(&flags);
        return (flags & asTM_INOUTREF) != 0 ? PCE_CALL_STOP : PCE_CALL_LEAVE_OUT;
    }
    }
}

/** All that a script may change in the look ahead: the units' notes, the script's variables, the targets, the dice. */
class Notes {
public:
    explicit Notes(as::Script* script) : m_Script(script), m_Targets(g_WeaponTargetWork), m_Dice(math::g_RandomEngine) {
        for (BTLUNIT* unit : g_BattleWork->m_Units) {
            if (unit == nullptr) {
                continue;
            }
            m_Works.emplace_back(unit->m_UnitWork, std::vector<unit::UnitWork>(std::begin(unit->m_UnitWork), std::end(unit->m_UnitWork)));
            for (unit::UNITPARTS* parts = unit->m_Parts; parts != nullptr; parts = parts->m_Next) {
                m_Works.emplace_back(parts->m_PartsWork,
                                     std::vector<unit::UnitWork>(std::begin(parts->m_PartsWork), std::end(parts->m_PartsWork)));
            }
        }
        for (s32 i = 0; i < as::SHARED_WORK_COUNT; i++) {
            m_Shared[i].setVariable(m_Script->m_SharedWork[i]);
        }
        asIScriptModule* module = m_Script->m_Module;
        for (asUINT i = 0; module != nullptr && i < module->GetGlobalVarCount(); i++) {
            int type = 0;
            bool isConst = false;
            module->GetGlobalVar(i, nullptr, nullptr, &type, &isConst);
            const int size = (type & asTYPEID_MASK_OBJECT) == 0 ? as::g_Engine->GetSizeOfPrimitiveType(type) : 0;
            u8* place = static_cast<u8*>(module->GetAddressOfGlobalVar(i));
            if (size > 0 && !isConst && place != nullptr) {
                m_Globals.emplace_back(place, std::vector<u8>(place, place + size));
            }
        }
    }

    void putBack() {
        for (auto& work : m_Works) {
            for (size_t i = 0; i < work.second.size(); i++) {
                work.first[i].m_Type = work.second[i].m_Type;
                work.first[i].m_Value = work.second[i].m_Value;
            }
        }
        for (s32 i = 0; i < as::SHARED_WORK_COUNT; i++) {
            m_Script->m_SharedWork[i].setVariable(m_Shared[i]);
        }
        for (const auto& global : m_Globals) {
            memcpy(global.first, global.second.data(), global.second.size());
        }
        g_WeaponTargetWork = m_Targets;
        math::g_RandomEngine = m_Dice;
    }

private:
    as::Script* m_Script;
    std::vector<std::pair<unit::UnitWork*, std::vector<unit::UnitWork>>> m_Works;
    std::vector<std::pair<u8*, std::vector<u8>>> m_Globals;
    as::Variable m_Shared[as::SHARED_WORK_COUNT];
    WeaponTargetWork m_Targets;
    std::mt19937 m_Dice;
};

/** Runs the unit's attack event once with the dice `dice`; the result is in s_Look. */
void RunOnce(BTLUNIT* unit, u32 dice, std::unique_ptr<Notes>* notes) {
    as::ContextHandle handle = unit::RunUnitEvent(unit->m_ScriptRes, unit->m_UnitData->m_ScriptName, unit->m_Id, "look_ahead",
                                                  unit->m_AttackEvent.m_Func.m_Value.str, 0);
    s_Look = Look();
    s_Look.move.dice = dice;
    s_Look.holdsItem = strcmp(unit->m_PossessionItem.c_str(), "ITEM_NULL") != 0 && *unit->m_PossessionItem.c_str() != '\0';
    as::Context* context = handle.get();
    if (context == nullptr) {
        return;
    }
    context->m_BattleUnitId = unit->m_Id;
    if (*notes == nullptr && context->m_Script.get() != nullptr) {
        notes->reset(new Notes(context->m_Script.get()));
    }
    if (*notes != nullptr) {
        s_Look.context = context->m_ScriptContext;
        as::g_Manager->executeContext(context, true, std::function<void(as::Context*)>(), false);
        s_Look.context = nullptr;
        (*notes)->putBack();
    }
    as::g_Manager->stopContext(handle, false);
}

// ---------------------------------------------------------------------------------------------------------------------
// Steering
// ---------------------------------------------------------------------------------------------------------------------

struct Course {
    BTLUNIT* unit = nullptr;
    s32 unitId = -1;
    Move move;
    bool hasTarget = false;
    Target target;
    bool (*holds)() = nullptr;
    size_t chances = 0;     // thrown so far
    bool isDecided = false;  // the attack has begun: the dice are free again
    bool isReady = false;    // the unit has gone up to its target since
    bool isHeld = false;
};
Course s_Course;

pce_CallAnswer WatchCourse(asIScriptContext* context, asIScriptFunction* function, u32* args) {
    if (std::this_thread::get_id() != s_Thread) {
        return PCE_CALL_RUN;
    }
    Course& course = s_Course;
    // The unit may be gone, or the whole battle with it, before anybody calls Stop.
    if (course.unit == nullptr || g_BattleWork == nullptr || !g_BattleWork->m_Active ||
        g_BattleWork->m_Units[course.unitId] != course.unit) {
        return PCE_CALL_RUN;
    }
    as::Context* attack = course.unit->m_AttackEventContext.get();
    if (attack == nullptr || attack->m_ScriptContext != context) {
        return PCE_CALL_RUN;
    }
    const Kind kind = GetKind(function);
    if (!course.isDecided && (kind == KIND_CHANCE || kind == KIND_CHOICE)) {
        if (course.chances >= course.move.chances.size() || course.move.chances[course.chances] != function->GetId()) {
            course.isDecided = true;  // it went another way than in the look ahead: the rest is its own
            return PCE_CALL_RUN;
        }
        const bool isMoves = kind == KIND_CHOICE && GetWeaponArgument(function, args) == course.move.weapon;
        math::g_RandomEngine.seed(GetDice(course.move.dice, course.chances++));
        if (isMoves && course.hasTarget) {
            const BTLUNIT* target = g_BattleWork->getUnit(course.target.unit);
            if (target != nullptr && target->m_Hp > 0) {
                *GetPointer<s32>(function, args, 1) = course.target.unit;
                *GetPointer<s32>(function, args, 2) = course.target.parts;
                return PCE_CALL_LEAVE_OUT;
            }
        }
        return PCE_CALL_RUN;
    }
    switch (kind) {
    case KIND_DECLARE:
    case KIND_CALL:
        course.isDecided = true;
        break;
    case KIND_STRIKE:
        course.isDecided = true;
        course.holds = nullptr;  // from here on the blow goes at the game's own speed
        break;
    case KIND_MOVE:
        course.isReady = course.isDecided;
        break;
    case KIND_WAIT:
        if (course.isReady && course.holds != nullptr) {
            if (course.holds()) {
                course.isHeld = true;
                return PCE_CALL_WAIT;
            }
            course.holds = nullptr;
            if (course.isHeld) {
                context->SetCustomFlag(true);  // for the wait itself this is the first call
            }
        }
        break;
    default:
        break;
    }
    return PCE_CALL_RUN;
}

}  // namespace

bool IsLooking() { return s_Look.context != nullptr && std::this_thread::get_id() == s_Thread; }

std::vector<Move> Find(BTLUNIT* unit, bool* hasChance) {
    std::vector<Move> moves;
    *hasChance = false;
    if (unit->m_AttackEvent.m_Func.m_Type != unit::UNITWORK_STRING || unit->m_AttackEvent.m_Func.m_Value.str == nullptr) {
        return moves;
    }
    const u32 first = math::g_RandomEngine();
    std::unique_ptr<Notes> notes;
    s_Thread = std::this_thread::get_id();
    const pce_CallWatcher before = pce_WatchCalls;
    pce_WatchCalls = WatchLook;
    int runs = 0;
    std::vector<int> counts;
    while (runs < RUNS) {
        RunOnce(unit, first + runs, &notes);
        runs++;
        const bool isDecided = s_Look.move.chances.empty() ||
                               (s_Look.move.chances.size() == 1 && !s_Look.move.targets.empty());
        *hasChance = *hasChance || !isDecided;
        if (s_Look.isMove) {
            const auto known = std::find_if(moves.begin(), moves.end(), [](const Move& move) { return move.weapon == s_Look.move.weapon; });
            if (known == moves.end()) {
                moves.push_back(s_Look.move);
                counts.push_back(1);
            } else {
                counts[known - moves.begin()]++;
            }
        }
        if (!*hasChance) {
            break;  // it would do the same each time
        }
    }
    pce_WatchCalls = before;
    for (size_t i = 0; i < moves.size(); i++) {
        moves[i].percent = counts[i] * 100 / runs;
    }
    std::stable_sort(moves.begin(), moves.end(), [](const Move& a, const Move& b) { return a.percent > b.percent; });
    return moves;
}

data::WEAPON* Foresee(BTLUNIT* unit) {
    if (unit->m_AttackEvent.m_Func.m_Type != unit::UNITWORK_STRING || unit->m_AttackEvent.m_Func.m_Value.str == nullptr) {
        return nullptr;
    }
    std::unique_ptr<Notes> notes;
    s_Thread = std::this_thread::get_id();
    const pce_CallWatcher before = pce_WatchCalls;
    pce_WatchCalls = WatchLook;
    RunOnce(unit, 1, &notes);
    pce_WatchCalls = before;
    return s_Look.isMove && !s_Look.isOpen ? s_Look.move.weapon : nullptr;
}

void Steer(BTLUNIT* unit, const Move& move, const Target* target, bool (*holds)()) {
    s_Course = Course();
    s_Course.unit = unit;
    s_Course.unitId = unit->m_Id;
    s_Course.move = move;
    s_Course.holds = holds;
    if (target != nullptr) {
        s_Course.hasTarget = true;
        s_Course.target = *target;
    }
    s_Thread = std::this_thread::get_id();
    pce_WatchCalls = WatchCourse;
}

void Stop() {
    s_Course = Course();
    pce_WatchCalls = nullptr;
}

}  // namespace look_ahead
