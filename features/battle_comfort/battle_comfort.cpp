// Calmer battles: the audience throws nothing, and a fight with much weaker enemies is won at a touch. The hazards of the
// stage ask where they start (wld::btl::StageWork::aftereffect).
#include <string.h>

#include <algorithm>

#include "adventure_core/core.h"
#include "difficulty/difficulty.h"
#include "encore/adventure.h"
#include "level_sync/level_sync.h"
#include "paper_cut/fights_rules.h"
#include "pouch/pouch.h"
#include "remix/remix.h"
#include "wld/btl/battle.h"
#include "wld/btl/battle_set_data.h"
#include "wld/fld/npc/npc.h"

namespace {

// How many levels an enemy must be below Mario.
const s32 LEVELS_BELOW = 10;

bool IsChallengeOn() {
    return pce::fights::GetChallenge("challenge_ohko") != 0 || pce::fights::GetChallenge("challenge_guard") != 0 ||
           pce::fights::GetChallenge("challenge_commands") != 0 || pce::fights::GetChallenge("challenge_no_battle_items") != 0 || pce::difficulty::IsLegend();
}

}  // namespace

bool pce_AreHazardsOff() { return pce::fights::GetRule("no_stage_hazards") != 0; }

bool pce_MayAudienceThrow() { return pce::fights::GetRule("no_audience_throws") == 0 || pce::adventure::IsLesson(); }

bool pce_IsFightWonAtOnce(const wld::btl::BattleSetData& battle) {
    using namespace wld::btl;
    // The game's own flag for fights that no badge may end, and those Mario can't run from.
    const u32 special = wld::fld::npc::NPC_ENCOUNT_NO_FIRST_STRIKE_SKIP | BATTLESET_FLAG_NO_ESCAPE | BATTLESET_FLAG_BOSS;
    if (pce::fights::GetRule("auto_win_weak") == 0 || !pce::adventure::IsOwnFile() || battle.m_Group == nullptr ||
        (battle.m_Flags & special) != 0 || strncmp(pouch::g_PouchData->mapName.c_str(), "jon", 3) == 0 || IsChallengeOn() ||
        pce::remix::IsMasterQuest() || pce::level_sync::IsOn()) {
        return false;
    }
    s32 highest = 0;
    for (s32 i = 0; i < battle.m_Group->m_UnitNum; i++) {
        const s32 level = pce::level_sync::GetKindLevel(battle.m_Group->m_Units[i].m_Kind);
        if (level <= 0) {
            return false;
        }
        highest = std::max(highest, level);
    }
    return highest > 0 && highest + LEVELS_BELOW <= pouch::g_PouchData->level;
}

bool pce_KeepsPitRank() { return pce::fights::GetRule("glitz_pit_kind") != 0; }
