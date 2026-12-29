// Easier timing in battles. An attack is made easier through the game's own levels, those of the badge that simplifies action
// commands: the level says how long a press counts, how fast a gauge falls and so on. As with the badge, an easier success
// is worth a little less to the audience. The Special Moves have no levels: special_moves.cpp helps with
// those. The settings are Paper Cut's:
// "ac_attack_assist", "ac_guard_assist", and for each command's type "ac_assist_<type>" (port/dojo_results.h).
#include <stdio.h>

#include <algorithm>

#include "encore/feature_events.h"
#include "encore/special_moves.h"
#include "encore/versus.h"
#include "paper_cut/fights_rules.h"
#include "port/dojo.h"
#include "port/dojo_results.h"
#include "wld/btl/ac.h"
#include "wld/btl/battle.h"
#include "wld/btl/command.h"
#include "wld/btl/seq/constants.h"
#include "wld/btl/constants.h"
#include "wld/btl/data/unit_data.h"
#include "wld/btl/target.h"
#include "wld/btl/unit/btlunit.h"
#include "wld/btl/unit/constants.h"

using namespace wld::btl;
using unit::BTLUNIT;

namespace {

enum { ASSIST_OFF, ASSIST_WIDER, ASSIST_AUTO, ASSIST_BY_TYPE };  // the settings' choices

const s32 WIDER_LEVELS = 3;
const s32 WIDER_SUPERGUARD = 2;  // levels
const s32 GAME_FRAME = 2;        // The windows count sixtieths of a second, and a frame of this game takes two: less adds nothing.
const s32 TYPE_LEVELS = 3;

bool IsOurs(const BTLUNIT* unit) {
    return unit != nullptr && unit->m_Belong == unit::BTL_BELONG_PLAYER &&
           (unit->m_KindId == UNITKIND_MARIO || unit->m_KindId == UNITKIND_PARTY);
}

/** The assist of a type of command, 0 to 3. */
s32 GetTypeLevel(s32 type) {
    portDojoDeclare();
    return *gPortDojoAssist[type];
}

/** The type of what `unit` is about to do, -1 for others. */
s32 GetType(const BTLUNIT* unit) {
    if (unit->m_KindId == UNITKIND_MARIO) {
        // The weapon that the targets were looked up for last is the one that was chosen in the menu.
        // (running away has no weapon, and Paper Cut counts it here)
        if (g_BattleWork->m_Command != nullptr && (g_BattleWork->m_Command->m_ActKind == seq::ACTCLASS_SUPER_ACTION ||
                                                   g_BattleWork->m_Command->m_ActKind == seq::ACTCLASS_OPERATION)) {
            return PORT_DOJO_SPECIAL;
        }
        const data::WEAPON* weapon = g_WeaponTargetWork.m_Weapon;
        const bool isJump = weapon != nullptr && (weapon->m_AttackFlags & data::WEAPON_ATTACK_FLAG_JUMP) != 0;
        return isJump ? PORT_DOJO_JUMP : PORT_DOJO_HAMMER;
    }
    static const struct {
        const char* kind;
        s32 type;
    } PARTNERS[] = {
        {"UNITKIND_PARTY_CHRISTINE", PORT_DOJO_GOOMBELLA}, {"UNITKIND_PARTY_NOKOTAROU", PORT_DOJO_KOOPS},
        {"UNITKIND_PARTY_CLAUDA", PORT_DOJO_FLURRIE},      {"UNITKIND_PARTY_YOSHI", PORT_DOJO_YOSHI},
        {"UNITKIND_PARTY_VIVIAN", PORT_DOJO_VIVIAN},       {"UNITKIND_PARTY_BARREL", PORT_DOJO_BOBBERY},
        {"UNITKIND_PARTY_CHUCHURINA", PORT_DOJO_MOWZ},
    };
    for (const auto& partner : PARTNERS) {
        if (unit->m_Kind == partner.kind) {
            return partner.type;
        }
    }
    return -1;
}

}  // namespace

s32 pce_GetCommandType(const BTLUNIT* unit) { return IsOurs(unit) ? GetType(unit) : -1; }

s32 pce_GetAttackAssist(const BTLUNIT* unit) {
    const s32 assist = pce::fights::GetRule("ac_attack_assist");
    if (assist == ASSIST_OFF || !IsOurs(unit)) {
        return 0;
    }
    if (assist == ASSIST_WIDER) {
        return WIDER_LEVELS;
    }
    const s32 type = assist == ASSIST_BY_TYPE ? GetType(unit) : -1;
    const s32 level = type >= 0 ? GetTypeLevel(type) : 0;
    static s32 s_Told = -1;
    if (type >= 0 && s_Told != type * 10 + level) {
        s_Told = type * 10 + level;
        fprintf(stderr, "[assist] %s: type %d, step %d\n", unit->m_Kind.c_str(), type, level);
    }
    return level;
}

void pce_WidenStylishMove(s32 unitId, s32* start, s32* end, s32 length) {
    if (pce::fights::GetRule("ac_attack_assist") != ASSIST_BY_TYPE || !IsOurs(g_BattleWork->getUnit(unitId))) {
        return;
    }
    const s32 level = GetTypeLevel(PORT_DOJO_STYLISH);
    if (level > 0) {
        *start = std::max(*start - level * GAME_FRAME, 0);
        *end = std::max(std::min(*end + level * GAME_FRAME, length), *end);
    }
}

void pce_WidenGuard(s32* guardFrames, s32* counterFrames) {
    const s32 assist = pce::fights::GetRule("ac_guard_assist");
    if (assist == ASSIST_WIDER) {
        *guardFrames *= 2;
        *counterFrames += WIDER_SUPERGUARD * GAME_FRAME;
    } else if (assist == ASSIST_BY_TYPE) {
        *guardFrames += *guardFrames * GetTypeLevel(PORT_DOJO_GUARD) / TYPE_LEVELS;
        *counterFrames += GetTypeLevel(PORT_DOJO_SUPERGUARD) * GAME_FRAME;
    }
}

// (Paper Cut's settings say "automatic" too while one switch plays, or the battle plays itself)
bool pce_PlaysActionCommands() {
    const int computers = pce_VersusPlaysCommand();
    return computers >= 0 ? computers != 0 : pce::fights::GetRule("ac_attack_assist") == ASSIST_AUTO;
}

void pce_GuardLands(const BTLUNIT* unit, f32* guardTime, f32* counterTime) {
    const bool isAuto = pce::fights::GetRule("ac_guard_assist") == ASSIST_AUTO;
    if (!isAuto || *guardTime > 0.0f || *counterTime > 0.0f) {
        return;
    }
    *guardTime = 1.0f;  // (every hit, also on one who sleeps, as in Paper Cut)
}
