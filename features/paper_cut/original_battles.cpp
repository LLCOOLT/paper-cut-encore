// The original's enemies and battles: what they do in the scripts, and the numbers of theirs that this game has changed. The
// numbers are the GameCube game's.
#include "encore/original_battles.h"

#include <string.h>

#include <string>

#include "as/string.h"
#include "encore/original_rules.h"
#include "original_calls.h"
#include "pouch/pouch.h"
#include "pouch/switch.h"
#include "wld/btl/battle.h"
#include "wld/btl/constants.h"
#include "wld/btl/data/unit_data.h"
#include "wld/btl/unit/btlunit.h"

namespace {

using namespace wld::btl;
using pce::original::Call;
using pce::original::OnCall;

// --- Swoopulas: every bite drains ---

/** The bat's own script draws between a hit and a drain, and drains twice at the most. */
OnCall s_Drain(PCE_ORIGINAL_SWOOPULA, "sub::Rnd", [](const Call& call) {
    const int NEVER_THE_HIT = 99;
    s32* const drains = call.isBy("basabasa_attack_event") ? call.findNumber("drainCount") : nullptr;
    if (drains == nullptr) {
        return PCE_CALL_RUN;
    }
    *drains = 0;
    return call.answer(NEVER_THE_HIT);
});

// --- Chain Chomps: they go on hopping while they are jumped at ---

bool IsChomp(const Call& call) { return call.findNumber("weapon_wanwan_attack") != nullptr; }

OnCall s_ChompStill(PCE_ORIGINAL_CHOMPS, "btl::unit::SetUnitWork", [](const Call& call) {
    const bool isAim = call.isBy("attack_declare_event") && IsChomp(call) &&
                       (g_BattleWork->m_BattleFlags & BATTLEFLAG_FIRST_ATTACK) == 0;
    return isAim ? PCE_CALL_LEAVE_OUT : PCE_CALL_RUN;
});
OnCall s_ChompOn(PCE_ORIGINAL_CHOMPS, "btl::unit::StartWaitEvent", [](const Call& call) {
    return call.isBy("attack_end_event") && IsChomp(call) ? PCE_CALL_LEAVE_OUT : PCE_CALL_RUN;
});

// --- Flower Fuzzies: they drain whom they picked, the partner too ---

const s32* s_FuzzyTarget;  // where the script keeps its target

OnCall s_FuzzyPick(PCE_ORIGINAL_FLOWER_FUZZY, "btl::weapon::ChoiceSamplingEnemy", [](const Call& call) {
    if (call.isBy("drain_attack_event")) {
        s_FuzzyTarget = call.get<const s32*>(1);
    }
    return PCE_CALL_RUN;
});
/** This game's script asks here who guards Mario, and takes Mario if nobody does. */
OnCall s_FuzzyKeep(PCE_ORIGINAL_FLOWER_FUZZY, "btl::unit::GetGuardKouraId", [](const Call& call) {
    if (s_FuzzyTarget == nullptr || !call.isBy("drain_attack_event")) {
        return PCE_CALL_RUN;
    }
    const s32 target = *s_FuzzyTarget;
    s_FuzzyTarget = nullptr;
    return call.answer(target);
});

// --- Doopliss ---

/** Running from the Doopliss who can't be hurt is no easier than from others: the gauge starts at 70, halved for each streak. */
OnCall s_DooplissRun(PCE_ORIGINAL_DOOPLISS, "btl::_get_escape_rate", [](const Call& call) {
    const auto* const group = g_BattleWork->m_FieldBattleInfo->m_SetData->m_Group;
    if (strcmp(group->m_Id, "gra_00_01_off_1") != 0) {
        return PCE_CALL_RUN;
    }
    s32 rate = 70;
    for (s32 i = pouch::g_PouchData->escapeRate; i < 0; i++) {
        rate = (rate + 1) / 2;
    }
    return call.answer(rate);
});

/**
 * Beaten before Vivian has come, he stays down, and she is at Mario's side from then on. The script goes by the word that she
 * was called.
 */
OnCall s_DooplissDown(PCE_ORIGINAL_DOOPLISS, "btl::unit::GetHomePosition", [](const Call& call) {
    const char CALLED[] = "GSW_GW21";
    if (call.isBy("dead_event_fmario") && call.isFirst() && pouch::g_Switch->getGsw(CALLED) == 0) {
        pouch::g_Switch->setGsw(CALLED, 1);
        pouch::g_PouchData->party[pouch::PARTY_VIVIAN].away = false;
    }
    return PCE_CALL_RUN;
});

// --- Levels, turns of poison, sleep and stop ---

const struct {
    const char* kind;  // without "UNITKIND_ENEMY_"
    s32 level;
} LEVELS[] = {
    {"TOGENOKO", 26},     {"HAMMER_BROS", 26}, {"KAMEC", 25},           {"HENNYA", 33},
    {"ICE_PAKKUN", 26},   {"BLLIZARD", 25},    {"WANWAN", 32},          {"FAKER_MARIO_LAS", 54},
    {"GUNDAN_ZAKO", 13},  {"BARRIERN_Z", 27},  {"GUNDAN_ZAKO_MAGICIAN", 27}, {"GUNDAN_ZAKO_ELITE", 28},
};

const char KIND[] = "UNITKIND_ENEMY_";
const char ENEMY_WEAPON[] = "ENEMY_WEAPON_";

const char* GetKindName(const char* kind) {
    return kind != nullptr && strncmp(kind, KIND, sizeof(KIND) - 1) == 0 ? kind + sizeof(KIND) - 1 : "";
}

// --- The forms of a boss ---

/** Tattled in one form, a boss is known in all of them: each list ends with null. */
const char* const FORMS[][13] = {
    {"RAMPELL", "FAKER_MARIO", "FAKER_MARIO_GRA", "RAMPELL_LAS", "FAKER_MARIO_LAS", "FAKER_CHRISTINE", "FAKER_NOKOTAROU",
     "FAKER_YOSHI", "FAKER_CLAUDA", "FAKER_VIVIAN", "FAKER_BARREL", "FAKER_CHUCHURINA", nullptr},
    {"MAJOLYNE1", "MAJOLYNE4", nullptr},
    {"MARILYN1", "MARILYN4", nullptr},
    {"KOOPA_TOU", "KOOPA", nullptr},
    {"BLACK_PEACH", "SHADOW_QUEEN_MUTEKI", "SHADOW_QUEEN", nullptr},
};

}  // namespace

s32 pce_PickEnemyLevel(const char* kind, s32 level) {
    if (pce_IsOriginal(PCE_ORIGINAL_LEVELS)) {
        const char* const name = GetKindName(kind);
        for (const auto& one : LEVELS) {
            if (strcmp(name, one.kind) == 0) {
                return one.level;
            }
        }
    }
    return level;
}

s32 pce_PickStatusTurns(const char* weapon, u32 status, s32 turns) {
    if (turns <= 0 || weapon == nullptr || !pce_IsOriginal(PCE_ORIGINAL_STATUS_TURNS) ||
        strncmp(weapon, ENEMY_WEAPON, sizeof(ENEMY_WEAPON) - 1) != 0) {
        return turns;
    }
    if (status == STATUS_POISON) {
        return 10;
    }
    // (this game's 3 turns from a Dayzee and from Bonetail, and 2 from X-Yux; the Clock Out's 2 are the original's too)
    if (status == STATUS_SLEEP) {
        return turns == 3 ? 5 : turns;
    }
    return status == STATUS_STAN && strstr(weapon, "BARRIERN_CUSTOM") != nullptr ? 3 : turns;
}

bool pce_IsTattledInOtherForm(const char* kind) {
    if (!pce_IsOriginal(PCE_ORIGINAL_SECOND_HP)) {
        return false;
    }
    const char* const name = GetKindName(kind);
    for (const auto& forms : FORMS) {
        bool isOne = false;
        for (int i = 0; forms[i] != nullptr; i++) {
            isOne = isOne || strcmp(name, forms[i]) == 0;
        }
        for (int i = 0; isOne && forms[i] != nullptr; i++) {
            if (pouch::g_Switch->getGswf((std::string("GSWF_BTL_MONOSIRI_") + KIND + forms[i]).c_str())) {
                return true;
            }
        }
    }
    return false;
}

bool pce_IsTattleBarred(const unit::BTLUNIT* unit) {
    if (!pce_IsOriginal(PCE_ORIGINAL_SECOND_TATTLES)) {
        return false;
    }
    const char* const name = GetKindName(unit->m_Kind.c_str());
    return strcmp(name, "FAKER_MARIO") == 0 || strcmp(name, "SHADOW_QUEEN") == 0;
}

bool pce_HasNoTattleList() { return pce_IsOriginal(PCE_ORIGINAL_TATTLE_TURN); }
