// Leaves out the lessons: the script functions that hold one, and nothing else, return at once. The scene around it,
// which gives the partner, the boots or the curse and puts everybody back in place, goes on as after the lesson.
//
// In the fight with Lord Crump in Rogueport Goombella explains things in four places. They go without the setting too when the
// fight comes again after the story's own, in a mode or a rematch, as in Paper Cut.

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <map>

#include "angelscript.h"
#include "as/context.h"
#include "as/manager.h"
#include "as/script.h"
#include "framework/kit.h"
#include "paper_cut/comfort_setting.h"
#include "framework/mode.h"
#include "port/statesync.h"
#include "pouch/pouch.h"
#include "pouch/switch.h"
#include "story_events/story_events.h"
#include "wld/btl/battle.h"
#include "wld/btl/constants.h"
#include "wld/btl/unit/btlunit.h"

static const pce::paper_cut::Setting s_TutorialsSetting("skip_tutorials");

namespace {

// All of them return nothing and take nothing.
const char* const LESSONS[] = {
    "christine_lecture",           "nokotaro_lecture",            "clouda_lecture",
    "yoshi_lecture",               "vivian_lecture",              "sanders_lecture",
    "chuchurina_lecture",          "boots_lv2_juyoitem_lecture",  "boots_lv3_juyoitem_lecture",
    "hammer_lv2_juyoitem_lecture", "hammer_lv3_juyoitem_lecture", "plane_majin_lecture",
    "slit_majin_lecture",          "roll_majin_lecture",          "ship_majin_lecture",
    // Verified in tests/story/67_black_chest.txt (boat curse tutorial steps in namespace lecture).
    "lesson_transform",            "lesson_move",                 "lesson_docking",
};

bool IsLesson(const asIScriptFunction* function) {
    const char* ns = function->GetNamespace();
    const char* name = function->GetName();
    if (ns == nullptr || name == nullptr || strcmp(ns, "lecture") != 0 || function->GetParamCount() != 0 ||
        function->GetReturnTypeId() != asTYPEID_VOID) {
        return false;
    }
    for (const char* entry : LESSONS) {
        if (strcmp(name, entry) == 0) {
            return true;
        }
    }
    return false;
}

// The first instruction of each function that returns at once.
std::map<const asIScriptFunction*, asDWORD> s_FirstWords;

void SetLeftOut(asIScriptFunction* function, bool isLeftOut) {
    asUINT length = 0;
    asDWORD* code = function->GetByteCode(&length);
    if (code == nullptr || length < 2) {
        return;
    }
    // A function ends with its return, one word long.
    const asDWORD end = code[length - 1];
    if ((end & 0xff) != asBC_RET) {
        return;
    }
    if (isLeftOut && code[0] != end) {
        s_FirstWords[function] = code[0];
        code[0] = end;
        fprintf(stderr, "[skip_scenes] tutorial skipped: %s::%s\n", function->GetNamespace(), function->GetName());
    } else if (!isLeftOut && code[0] == end) {
        const auto found = s_FirstWords.find(function);
        if (found != s_FirstWords.end()) {
            code[0] = found->second;
            s_FirstWords.erase(found);
        }
    }
}

bool IsLeftOut() { return s_TutorialsSetting.IsOn() && !portStateSyncOn(); }

bool HasNoCrumpLessons() { return IsLeftOut() || pce::features::IsModeOn() || story_events::IsAtOrPast("STG0_06"); }

// What Lord Crump's script counts of her remarks in his numbers: after a good and a missed action command, and at half his HP.
const s32 REMARKS[] = {1, 2, 3};

/** The remarks were all made, and the first turn, which she begins with one, is no longer looked for. */
void LeaveOutCrumpLessons() {
    static asDWORD* s_FirstTurn = nullptr;  // the number that his script compares the turn with
    static const as::Script* s_Script = nullptr;
    const as::Script* found = nullptr;
    for (as::Script* script = as::g_Manager->m_Scripts; script != nullptr; script = script->m_Next) {
        if (script->m_Built && script->m_Module != nullptr && script->m_Name != nullptr &&
            strstr(script->m_Name, "btl_unit_boss_kanbu1") != nullptr) {
            found = script;
            if (script == s_Script) {
                break;
            }
            s_Script = script;
            s_FirstTurn = nullptr;
            asIScriptFunction* phase = script->m_Module->GetFunctionByName("bossKanbu1_phase_event");
            asUINT length = 0;
            asDWORD* code = phase != nullptr ? phase->GetByteCode(&length) : nullptr;
            for (asUINT i = 0; code != nullptr && i + 1 < length; i += std::max(1, asBCTypeSize[asBCInfo[code[i] & 0xff].type])) {
                if ((code[i] & 0xff) == asBC_CMPIi) {
                    s_FirstTurn = code[i + 1] == 1 ? &code[i + 1] : nullptr;  // the first comparison is that of the turn
                    break;
                }
            }
            break;
        }
    }
    if (found == nullptr) {
        s_Script = nullptr;
        s_FirstTurn = nullptr;
        return;
    }
    const bool isLeftOut = HasNoCrumpLessons();
    if (s_FirstTurn != nullptr) {
        *s_FirstTurn = isLeftOut ? 0 : 1;  // no turn has the number 0
    }
    if (!isLeftOut || wld::btl::g_BattleWork == nullptr) {
        return;
    }
    for (wld::btl::unit::BTLUNIT* unit : wld::btl::g_BattleWork->m_Units) {
        if (unit != nullptr && unit->m_Kind == "UNITKIND_ENEMY_KANBU1") {
            for (const s32 remark : REMARKS) {
                unit->m_UnitWork[remark].m_Type = wld::btl::unit::UNITWORK_INT;
                unit->m_UnitWork[remark].m_Value.i = 1;
            }
        }
    }
}

pce::features::EachFrame s_Frame([] {
    const bool isOn = IsLeftOut();
    if (as::g_Manager != nullptr && !as::g_Manager->m_Building) {
        LeaveOutCrumpLessons();
    }
    if ((!isOn && s_FirstWords.empty()) || as::g_Manager == nullptr || as::g_Manager->m_Building) {
        return;
    }
    // The scripts of the lessons come and go with the rooms.
    for (as::Script* script = as::g_Manager->m_Scripts; script != nullptr; script = script->m_Next) {
        if (!script->m_Built || script->m_Module == nullptr || script->m_Name == nullptr ||
            strstr(script->m_Name, "evt_lecture") == nullptr) {
            continue;
        }
        for (asUINT i = 0; i < script->m_Module->GetFunctionCount(); i++) {
            asIScriptFunction* function = script->m_Module->GetFunctionByIndex(i);
            if (function != nullptr && IsLesson(function)) {
                SetLeftOut(function, isOn);
            }
        }
    }
    if (!isOn) {
        s_FirstWords.clear();
    }
});

}  // namespace

/** For the end of a won battle: whether Goombella's talk about Star Points stays away. It would also have noted the fight as won. */
bool pce_SkipsStarPointLesson() {
    if (!HasNoCrumpLessons()) {
        return false;
    }
    if (pouch::g_Switch != nullptr) {
        pouch::g_Switch->setGsw("GSW_BTL_PROGRESS_BOSS_KANBU_STG0", -1);
    }
    return true;
}
