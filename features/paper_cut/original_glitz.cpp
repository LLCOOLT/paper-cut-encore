// The original's conditions in the Glitz Pit: any of its list for every team, one after the other as the dice fall. Its list has
// no match without a condition, and none that asks for the partner's moves.
#include <iterator>

#include "as/string.h"
#include "encore/original_rules.h"
#include "math/random.h"
#include "original_calls.h"
#include "pouch/gsw_event.h"
#include "pouch/switch.h"
#include "script/tou_main.h"
#include "wld/btl/constants.h"

namespace {

using namespace wld::btl;
using pce::original::Call;
using pce::original::OnCall;

struct Condition {
    s32 rule, value;
    const char *minor, *major, *later;  // what is said as it is given; null where the league hasn't it
};
const Condition CONDITIONS[] = {
    {BATTLERULETYPE_ALL_GET_DAMAGE_COUNT, 3, "stg3_tou_107_01_minor", nullptr, nullptr},
    {BATTLERULETYPE_ALL_GET_DAMAGE_COUNT, 5, nullptr, "stg3_tou_107_01", "stg3_tou_re_362"},
    {BATTLERULETYPE_DONT_USE_JUMP, 1, "stg3_tou_107_02_minor", "stg3_tou_107_02", "stg3_tou_re_363"},
    {BATTLERULETYPE_DONT_USE_HAMMER, 1, "stg3_tou_107_03_minor", "stg3_tou_107_03", "stg3_tou_re_364"},
    {BATTLERULETYPE_ALL_DONT_USE_FP, 1, "stg3_tou_107_04_minor", "stg3_tou_107_04", "stg3_tou_re_365"},
    {BATTLERULETYPE_DONT_USE_SAC, 1, "stg3_tou_107_05_minor", "stg3_tou_107_05", "stg3_tou_re_366"},
    {BATTLERULETYPE_ALL_DONT_USE_ITEM, 1, "stg3_tou_107_06_minor", "stg3_tou_107_06", "stg3_tou_re_367"},
    {BATTLERULETYPE_ALL_DONT_CHANGE_PARTY, 1, "stg3_tou_107_07_minor", "stg3_tou_107_07", "stg3_tou_re_368"},
    {BATTLERULETYPE_WIN_AT_TURN, 5, "stg3_tou_107_08_minor", "stg3_tou_107_08", "stg3_tou_re_369"},
    {BATTLERULETYPE_USE_SAC, 1, "stg3_tou_107_12_minor", "stg3_tou_107_12", "stg3_tou_re_371"},
    {BATTLERULETYPE_ALL_APPEAL, 1, "stg3_tou_107_16_minor", nullptr, nullptr},
    {BATTLERULETYPE_ALL_DONT_GET_DAMAGE, 20, nullptr, "stg3_tou_107_13", "stg3_tou_re_372"},
    {BATTLERULETYPE_ALL_APPEAL, 3, nullptr, "stg3_tou_107_16", "stg3_tou_re_373"},
    {BATTLERULETYPE_ALL_DONT_ATTACK_AT_TURN, 3, nullptr, "stg3_tou_107_17", "stg3_tou_re_374"},
    {BATTLERULETYPE_PARTY_DONT_ATTACK_AT_TURN, 255, nullptr, "stg3_tou_107_19", "stg3_tou_re_375"},
    {BATTLERULETYPE_MARIO_DONT_ATTACK_AT_TURN, 255, nullptr, "stg3_tou_107_20", "stg3_tou_re_376"},
};

const s32 CHAMPION = 0, IRON_CLEFTS = 10;  // the teams' numbers

/** Rawk Hawk's match always asks for a Special Move, and the Iron Adonises' never for what only Yoshi's help makes possible. */
bool CanBe(s32 team, const Condition& condition) {
    if (team == CHAMPION) {
        return condition.rule == BATTLERULETYPE_USE_SAC;
    }
    return team != IRON_CLEFTS || (condition.rule != BATTLERULETYPE_ALL_DONT_USE_FP && condition.rule != BATTLERULETYPE_ALL_DONT_CHANGE_PARTY &&
                                   condition.rule != BATTLERULETYPE_PARTY_DONT_ATTACK_AT_TURN);
}

OnCall s_Condition(PCE_ORIGINAL_GLITZ_CONDITIONS, "tou_main::evt_tou_get_rule_info", [](const Call& call) {
    if (pouch::g_Switch->getGswf("GSWF_TOU_EXHIBITION_MATCH")) {
        return PCE_CALL_RUN;  // the original has none of these
    }
    const pouch::GswEvent event;
    const bool isLater = event.CompareNo("STG3_34") != -1;
    const bool isMinor = tou_main::GetPlayerRank() > 10;
    const s32 team = call.get<s32>(0);
    const Condition* open[std::size(CONDITIONS)];
    const char* words[std::size(CONDITIONS)];
    s32 count = 0;
    for (const Condition& one : CONDITIONS) {
        const char* const text = isLater ? one.later : isMinor ? one.minor : one.major;
        if (text != nullptr && CanBe(team, one)) {
            open[count] = &one;
            words[count++] = text;
        }
    }
    const s32 drawn = math::Randi(count - 1);
    *call.get<as::string*>(1) = as::string(words[drawn]);
    *call.get<s32*>(2) = open[drawn]->rule;
    *call.get<s32*>(3) = open[drawn]->value;
    *call.get<s32*>(4) = open[drawn]->value;
    return PCE_CALL_LEAVE_OUT;
});

/** The cake in the locker room fills the Star Power too. */
OnCall s_Cake(PCE_ORIGINAL_GLITZ_CONDITIONS, "pouch::RecoveryMario", [](const Call& call) {
    if (strcmp(call.getCallerSpace(), "tou_08") == 0 || strcmp(call.getCallerSpace(), "tou_main") == 0) {
        call.set(0, false);
    }
    return PCE_CALL_RUN;
});

}  // namespace
