// Battle moves for the eight partners of Paper Mario 64, its seven Star Spirits and the Star Beam, as tables for
// features/play_as/own_moves.h, and the Stylish press after a partner's move. Who is there and what is switched on is Paper Cut's
// to say (core.cpp).
#include <string.h>

#include <algorithm>
#include <string>
#include <vector>

#include "../framework/kit.h"
#include "../brothers/brothers.h"
#include "../play_as/own_moves.h"
#include "../paper_cut/linked_spirits.h"
#include "data.h"
#include "pm64_guests.h"
#include "encore/allies.h"
#include "port/discover.h"
#include "pouch/pouch.h"
#include "wld/btl/battle.h"
#include "wld/btl/command.h"
#include "wld/btl/constants.h"
#include "wld/btl/seq/constants.h"
#include "wld/btl/unit/btlunit.h"

namespace wld {
namespace btl {
extern const char* g_SuperActionWeapons[16];  // by the bits of the Crystal Stars, the first is Sweet Treat
}  // namespace btl
}  // namespace wld

namespace pce {
namespace pm64_guests {
namespace {

using namespace pce::own_moves;
using namespace wld::btl;

const u32 RESIST_ALL = 0x7ff;
const u32 FROM_SIDE = data::WEAPON_COUNTER_RESIST_THORN_HEAD;
const u32 IN_SHELL = data::WEAPON_COUNTER_RESIST_THORN_HEAD | data::WEAPON_COUNTER_RESIST_THORN_FRONT | data::WEAPON_COUNTER_RESIST_FIRE;
const u32 FLIPS = data::WEAPON_SPECIAL_FLAG_TURN | data::WEAPON_SPECIAL_FLAG_TURN_ROCK;
const u32 PIERCES = data::WEAPON_SPECIAL_FLAG_PIERCE_DEFENCE;
const u32 UNGUARDABLE = data::WEAPON_SPECIAL_FLAG_UNGUARDABLE;
const u32 NO_ELEMENT = data::WEAPON_ELEMENT_PARTY;
const u32 BLAST = data::WEAPON_ELEMENT_EXPLOSION;
const u32 FIRE = data::WEAPON_ELEMENT_FIRE;
const u32 THUNDER = data::WEAPON_ELEMENT_THUNDER;
const char* const BLAST_FX = "Eff_chBOMB_BTL_Bakuhatu_Hit";

// --- Stylish move tracking ---
// (in sixtieths of a second)
f32 s_StylishFramesLeft = 0.0f;
f32 s_StylishFeedbackFrames = 0.0f;
int s_LastStylishBonus = 0;

void OnPartnerMoveLook(BTLUNIT* unit, const Move&, s32 step) {
    (void)unit;
    if (!IsStylishOn()) {
        return;
    }
    if (step == STEP_HIT || step == STEP_END) {
        s_StylishFramesLeft = 24.0f;  // generous 0.4s window after hit/end
    }
}

void UpdateStylish() {
    if (s_StylishFeedbackFrames > 0) {
        s_StylishFeedbackFrames -= pouch::g_PouchData != nullptr ? pouch::g_PouchData->fieldTimeStep : 2.0f;
    }
    if (s_StylishFramesLeft <= 0.0f) {
        return;
    }
    if (g_BattleWork == nullptr || !g_BattleWork->m_Active || pouch::g_PouchData == nullptr) {
        s_StylishFramesLeft = 0.0f;
        return;
    }
    s_StylishFramesLeft -= pouch::g_PouchData->fieldTimeStep;
    // Button A trigger on controller 0 (0x0100 matches pouch::buttonTrigger decide/A bit).
    if ((pouch::g_PouchData->buttonTrigger & 0x0100u) != 0) {
        const s32 bonus = 15;
        pouch::g_PouchData->ap = static_cast<s16>(std::min<s32>(pouch::g_PouchData->ap + bonus, std::max<s32>(pouch::g_PouchData->maxAp, 100)));
        s_LastStylishBonus = bonus;
        s_StylishFeedbackFrames = 90.0f;
        s_StylishFramesLeft = 0.0f;
    }
}

// --- Shared move callbacks ---
void ApplyCharge(BTLUNIT*, s32 rank, s32 level, s32) {
    if (BTLUNIT* hero = GetHero()) {
        hero->setStatus(STATUS_CHARGE, 1, level >= 2 ? (rank + 3) : (rank + 2));
    }
}

void ApplyDizzy(WEAPON* hit, BTLUNIT*, s32 rank, s32 level) {
    hit->m_GuruguruRate = level >= 2 ? 100 : 60;
    hit->m_GuruguruTurn = rank >= 2 ? 3 : 2;
}

void ApplyFire(WEAPON* hit, BTLUNIT*, s32, s32 level) {
    hit->m_FireRate = level >= 2 ? 80 : 40;
    hit->m_FireTurn = 2;
}

void ApplyBlow(WEAPON* hit, BTLUNIT*, s32 rank, s32 level) {
    hit->m_BlowRate = 30 + level * 20 + rank * 10;
}

void ApplyStop(WEAPON* hit, BTLUNIT*, s32 rank, s32 level) {
    hit->m_StopRate = 40 + level * 20;
    hit->m_StopTurn = rank >= 2 ? 3 : 2;
}

void ApplyTurboCharge(BTLUNIT*, s32 rank, s32 level, s32) {
    if (BTLUNIT* hero = GetHero()) {
        hero->setStatus(STATUS_TUYOTUYO, 2 + (level >= 2 ? 1 : 0) + (rank >= 2 ? 1 : 0), 1);
    }
}

void ApplyWaterBlock(BTLUNIT*, s32 rank, s32 level, s32) {
    if (BTLUNIT* hero = GetHero()) {
        hero->setStatus(STATUS_HARD, 2 + (level >= 2 ? 1 : 0) + (rank >= 2 ? 1 : 0), 1);
    }
}

void ApplyCloudNine(BTLUNIT*, s32 rank, s32 level, s32) {
    if (BTLUNIT* hero = GetHero()) {
        hero->setStatus(STATUS_DODGE, 2 + (level >= 2 ? 1 : 0) + (rank >= 2 ? 1 : 0), 0);
    }
}

void ApplyOuttaSight(BTLUNIT*, s32, s32, s32) {
    if (BTLUNIT* hero = GetHero()) {
        hero->setStatus(STATUS_TRANS, 1, 0);
    }
}

void ApplySpook(WEAPON* hit, BTLUNIT*, s32 rank, s32 level) {
    hit->m_BikkuriRate = 25 + level * 15 + rank * 10;
}

// --- 8 PM64 Partner Move Sets ---
const Move kGoombario[] = {
    {"PM64_GUESTS_MV_HEADBONK", "PM64_GUESTS_MV_HEADBONK_ABOUT", "PM64_GUESTS_HELP_TIMED", "PARTY_WEAPON_PKR_NORMAL_JUMP", 0, 0, TIMED,
     REACH_ANY, WAY_LEAP, {{1, 1}, {2, 2}, {3, 3}}, {2, 2, 2}, NO_ELEMENT, 0, 0, nullptr, nullptr, nullptr},
    {"PM64_GUESTS_MV_CHARGE", "PM64_GUESTS_MV_CHARGE_ABOUT", "PM64_GUESTS_HELP_NONE", "PARTY_WEAPON_PKR_KISS", 0, 1, TIMED,
     REACH_HERO, WAY_STAND, {}, {1, 1, 1}, 0, UNGUARDABLE, RESIST_ALL, nullptr, nullptr, ApplyCharge},
    {"PM64_GUESTS_MV_MULTIBONK", "PM64_GUESTS_MV_MULTIBONK_ABOUT", "PM64_GUESTS_HELP_TIMED", "PARTY_WEAPON_PKR_RENZOKU_ZUTSUKI", 1, 3, TIMED,
     REACH_ANY, WAY_LEAP, {{1, 1}, {2, 2}, {3, 3}}, {4, 5, 6}, NO_ELEMENT, 0, 0, nullptr, nullptr, nullptr},
};

const Move kKooper[] = {
    {"PM64_GUESTS_MV_SHELL_TOSS", "PM64_GUESTS_MV_SHELL_TOSS_ABOUT", "PM64_GUESTS_HELP_HOLD", "PARTY_WEAPON_PNK_NORMAL_ATTACK", 0, 0, HOLD,
     REACH_LOW, WAY_SLIDE, {{1, 2}, {2, 3}, {3, 5}}, {1, 1, 1}, NO_ELEMENT, FLIPS, IN_SHELL, nullptr, nullptr, nullptr},
    {"PM64_GUESTS_MV_POWER_SHELL", "PM64_GUESTS_MV_POWER_SHELL_ABOUT", "PM64_GUESTS_HELP_HOLD", "PARTY_WEAPON_PNK_SYUBIBIN_KOURA", 0, 3, HOLD,
     REACH_GROUND, WAY_SLIDE, {{1, 2}, {2, 3}, {3, 5}}, {1, 1, 1}, NO_ELEMENT, FLIPS, IN_SHELL, nullptr, nullptr, nullptr},
    {"PM64_GUESTS_MV_DIZZY_SHELL", "PM64_GUESTS_MV_DIZZY_SHELL_ABOUT", "PM64_GUESTS_HELP_MASH", "PARTY_WEAPON_PNK_LV2", 1, 4, MASH,
     REACH_GROUND, WAY_SLIDE, {{1, 1}, {1, 1}, {1, 1}}, {1, 1, 1}, NO_ELEMENT, UNGUARDABLE | FLIPS, IN_SHELL, nullptr, ApplyDizzy, nullptr},
    {"PM64_GUESTS_MV_FIRE_SHELL", "PM64_GUESTS_MV_FIRE_SHELL_ABOUT", "PM64_GUESTS_HELP_HOLD", "PARTY_WEAPON_PNK_LV3_TSURANUKI", 2, 5, HOLD,
     REACH_GROUND, WAY_SLIDE, {{3, 5}, {4, 6}, {4, 6}}, {1, 1, 1}, FIRE, FLIPS, IN_SHELL, nullptr, ApplyFire, nullptr},
};

const Move kBombette[] = {
    {"PM64_GUESTS_MV_BODY_SLAM", "PM64_GUESTS_MV_BODY_SLAM_ABOUT", "PM64_GUESTS_HELP_TIMED", "PARTY_WEAPON_PBM_NORMAL", 0, 0, TIMED,
     REACH_LOW, WAY_RAM, {{1, 2}, {2, 3}, {3, 5}}, {1, 1, 1}, NO_ELEMENT, 0, FROM_SIDE, nullptr, nullptr, nullptr},
    {"PM64_GUESTS_MV_BOMB", "PM64_GUESTS_MV_BOMB_ABOUT", "PM64_GUESTS_HELP_MASH", "PARTY_WEAPON_PBM_LV1", 0, 3, MASH,
     REACH_LOW, WAY_RAM, {{3, 5}, {4, 6}, {5, 7}}, {1, 1, 1}, BLAST, UNGUARDABLE | FLIPS, RESIST_ALL, BLAST_FX, nullptr, nullptr},
    {"PM64_GUESTS_MV_POWER_BOMB", "PM64_GUESTS_MV_POWER_BOMB_ABOUT", "PM64_GUESTS_HELP_MASH", "PARTY_WEAPON_PBM_LV2", 1, 6, MASH,
     REACH_GROUND, WAY_NEAR, {{4, 6}, {4, 6}, {5, 7}}, {1, 1, 1}, BLAST, UNGUARDABLE | FLIPS, RESIST_ALL, BLAST_FX, nullptr, nullptr},
    {"PM64_GUESTS_MV_MEGA_BOMB", "PM64_GUESTS_MV_MEGA_BOMB_ABOUT", "PM64_GUESTS_HELP_MASH", "PARTY_WEAPON_PBM_LV3", 2, 8, MASH,
     REACH_ALL, WAY_NEAR, {{5, 7}, {5, 7}, {5, 8}}, {1, 1, 1}, BLAST, UNGUARDABLE | FLIPS | PIERCES, RESIST_ALL, BLAST_FX, nullptr, nullptr},
};

const Move kParakarry[] = {
    {"PM64_GUESTS_MV_SKY_DIVE", "PM64_GUESTS_MV_SKY_DIVE_ABOUT", "PM64_GUESTS_HELP_HOLD", "PARTY_WEAPON_PKR_NORMAL_JUMP", 0, 0, HOLD,
     REACH_ANY, WAY_DROP, {{1, 2}, {2, 3}, {3, 5}}, {1, 1, 1}, NO_ELEMENT, 0, 0, nullptr, nullptr, nullptr},
    {"PM64_GUESTS_MV_SHELL_SHOT", "PM64_GUESTS_MV_SHELL_SHOT_ABOUT", "PM64_GUESTS_HELP_HOLD", "PARTY_WEAPON_PNK_NORMAL_ATTACK", 0, 3, HOLD,
     REACH_ANY, WAY_STAND, {{3, 5}, {4, 6}, {5, 7}}, {1, 1, 1}, NO_ELEMENT, 0, RESIST_ALL, nullptr, nullptr, nullptr},
    {"PM64_GUESTS_MV_AIR_LIFT", "PM64_GUESTS_MV_AIR_LIFT_ABOUT", "PM64_GUESTS_HELP_MASH", "PARTY_WEAPON_PWD_LV3_KUMO", 1, 3, MASH,
     REACH_ANY, WAY_RAM, {}, {1, 1, 1}, 0, UNGUARDABLE, RESIST_ALL, nullptr, ApplyBlow, nullptr},
    {"PM64_GUESTS_MV_AIR_RAID", "PM64_GUESTS_MV_AIR_RAID_ABOUT", "PM64_GUESTS_HELP_MASH", "PARTY_WEAPON_PNK_LV2", 2, 6, MASH,
     REACH_ALL, WAY_SLIDE, {{4, 6}, {4, 6}, {5, 7}}, {1, 1, 1}, NO_ELEMENT, UNGUARDABLE, RESIST_ALL, nullptr, nullptr, nullptr},
};

const Move kWatt[] = {
    {"PM64_GUESTS_MV_ELECTRO_DASH", "PM64_GUESTS_MV_ELECTRO_DASH_ABOUT", "PM64_GUESTS_HELP_HOLD", "PARTY_WEAPON_PBM_NORMAL", 0, 0, HOLD,
     REACH_ANY, WAY_RAM, {{1, 3}, {2, 4}, {3, 5}}, {1, 1, 1}, THUNDER, PIERCES, RESIST_ALL, nullptr, nullptr, nullptr},
    {"PM64_GUESTS_MV_POWER_SHOCK", "PM64_GUESTS_MV_POWER_SHOCK_ABOUT", "PM64_GUESTS_HELP_MASH", "PARTY_WEAPON_PBM_LV1", 0, 2, MASH,
     REACH_ANY, WAY_RAM, {}, {1, 1, 1}, THUNDER, UNGUARDABLE, RESIST_ALL, nullptr, ApplyStop, nullptr},
    {"PM64_GUESTS_MV_TURBO_CHARGE", "PM64_GUESTS_MV_TURBO_CHARGE_ABOUT", "PM64_GUESTS_HELP_NONE", "PARTY_WEAPON_PKR_KISS", 1, 3, TIMED,
     REACH_HERO, WAY_STAND, {}, {1, 1, 1}, 0, UNGUARDABLE, RESIST_ALL, nullptr, nullptr, ApplyTurboCharge},
    {"PM64_GUESTS_MV_MEGA_SHOCK", "PM64_GUESTS_MV_MEGA_SHOCK_ABOUT", "PM64_GUESTS_HELP_MASH", "PARTY_WEAPON_PBM_LV2", 2, 5, MASH,
     REACH_ALL, WAY_STAND, {}, {1, 1, 1}, THUNDER, UNGUARDABLE, RESIST_ALL, nullptr, ApplyStop, nullptr},
};

const Move kSushie[] = {
    {"PM64_GUESTS_MV_BELLY_FLOP", "PM64_GUESTS_MV_BELLY_FLOP_ABOUT", "PM64_GUESTS_HELP_HOLD", "PARTY_WEAPON_PTR_NORMAL", 0, 0, HOLD,
     REACH_ANY, WAY_DROP, {{1, 3}, {2, 4}, {3, 5}}, {1, 1, 1}, NO_ELEMENT, 0, FROM_SIDE, nullptr, nullptr, nullptr},
    {"PM64_GUESTS_MV_SQUIRT", "PM64_GUESTS_MV_SQUIRT_ABOUT", "PM64_GUESTS_HELP_MASH", "PARTY_WEAPON_PTR_LV1", 0, 3, MASH,
     REACH_ANY, WAY_STAND, {{2, 4}, {3, 5}, {4, 6}}, {1, 1, 1}, NO_ELEMENT, UNGUARDABLE, RESIST_ALL, nullptr, nullptr, nullptr},
    {"PM64_GUESTS_MV_WATER_BLOCK", "PM64_GUESTS_MV_WATER_BLOCK_ABOUT", "PM64_GUESTS_HELP_NONE", "PARTY_WEAPON_PTR_LV2", 1, 3, TIMED,
     REACH_HERO, WAY_STAND, {}, {1, 1, 1}, 0, UNGUARDABLE, RESIST_ALL, nullptr, nullptr, ApplyWaterBlock},
    {"PM64_GUESTS_MV_TIDAL_WAVE", "PM64_GUESTS_MV_TIDAL_WAVE_ABOUT", "PM64_GUESTS_HELP_MASH", "PARTY_WEAPON_PTR_LV3", 2, 6, MASH,
     REACH_ALL, WAY_STAND, {{3, 6}, {3, 6}, {4, 6}}, {1, 1, 1}, NO_ELEMENT, UNGUARDABLE, RESIST_ALL, nullptr, nullptr, nullptr},
};

const Move kLakilester[] = {
    {"PM64_GUESTS_MV_SPINY_FLIP", "PM64_GUESTS_MV_SPINY_FLIP_ABOUT", "PM64_GUESTS_HELP_HOLD", "PARTY_WEAPON_PWD_NORMAL", 0, 0, HOLD,
     REACH_ANY, WAY_STAND, {{1, 3}, {2, 4}, {3, 5}}, {1, 1, 1}, NO_ELEMENT, 0, RESIST_ALL, nullptr, nullptr, nullptr},
    {"PM64_GUESTS_MV_SPINY_SURGE", "PM64_GUESTS_MV_SPINY_SURGE_ABOUT", "PM64_GUESTS_HELP_MASH", "PARTY_WEAPON_PWD_LV1", 0, 4, MASH,
     REACH_ALL, WAY_STAND, {{2, 3}, {2, 4}, {3, 4}}, {1, 1, 1}, NO_ELEMENT, UNGUARDABLE, RESIST_ALL, nullptr, nullptr, nullptr},
    {"PM64_GUESTS_MV_CLOUD_NINE", "PM64_GUESTS_MV_CLOUD_NINE_ABOUT", "PM64_GUESTS_HELP_NONE", "PARTY_WEAPON_PWD_LV2", 1, 4, TIMED,
     REACH_HERO, WAY_STAND, {}, {1, 1, 1}, 0, UNGUARDABLE, RESIST_ALL, nullptr, nullptr, ApplyCloudNine},
    {"PM64_GUESTS_MV_HURRICANE", "PM64_GUESTS_MV_HURRICANE_ABOUT", "PM64_GUESTS_HELP_MASH", "PARTY_WEAPON_PWD_LV3_KUMO", 2, 5, MASH,
     REACH_ALL, WAY_STAND, {}, {1, 1, 1}, 0, UNGUARDABLE, RESIST_ALL, nullptr, ApplyBlow, nullptr},
};

const Move kBow[] = {
    {"PM64_GUESTS_MV_SMACK", "PM64_GUESTS_MV_SMACK_ABOUT", "PM64_GUESTS_HELP_MASH", "PARTY_WEAPON_PTR_NORMAL", 0, 0, MASH,
     REACH_ANY, WAY_RAM, {{1, 1}, {1, 1}, {1, 1}}, {4, 5, 5}, NO_ELEMENT, 0, FROM_SIDE, nullptr, nullptr, nullptr},
    {"PM64_GUESTS_MV_OUTTA_SIGHT", "PM64_GUESTS_MV_OUTTA_SIGHT_ABOUT", "PM64_GUESTS_HELP_NONE", "PARTY_WEAPON_PTR_LV1", 0, 2, TIMED,
     REACH_HERO, WAY_STAND, {}, {1, 1, 1}, 0, UNGUARDABLE, RESIST_ALL, nullptr, nullptr, ApplyOuttaSight},
    {"PM64_GUESTS_MV_SPOOK", "PM64_GUESTS_MV_SPOOK_ABOUT", "PM64_GUESTS_HELP_MASH", "PARTY_WEAPON_PTR_LV2", 1, 3, MASH,
     REACH_ALL, WAY_STAND, {}, {1, 1, 1}, 0, UNGUARDABLE, RESIST_ALL, nullptr, ApplySpook, nullptr},
    {"PM64_GUESTS_MV_FAN_SMACK", "PM64_GUESTS_MV_FAN_SMACK_ABOUT", "PM64_GUESTS_HELP_MASH", "PARTY_WEAPON_PTR_LV3", 2, 5, MASH,
     REACH_ANY, WAY_RAM, {{1, 1}, {2, 2}, {2, 2}}, {5, 5, 5}, NO_ELEMENT, 0, FROM_SIDE, nullptr, nullptr, nullptr},
};

// --- 7 Star Spirits & Star Beam / Peach Beam ---
// (bit 0 is Sweet Treat's, which the map gives)
bool HasCrystalStar(int index) {
    return pouch::g_PouchData != nullptr && ((pouch::g_PouchData->starStones >> (index + 1)) & 1u) != 0;
}

bool HasAllSevenCrystalStars() {
    return pouch::g_PouchData != nullptr && (pouch::g_PouchData->starStones & 0xfeu) == 0xfeu;
}

void EndBadStatuses(BTLUNIT* unit) {
    const s32 BAD[] = {STATUS_SLEEP, STATUS_STAN,  STATUS_GURUGURU,   STATUS_POISON, STATUS_CONFUSION, STATUS_FIRE,   STATUS_FREEZE,
                       STATUS_SMALL, STATUS_SLOW,  STATUS_YOWAYOWA,   STATUS_SOFT,   STATUS_ALLERGY,   STATUS_TERROR, STATUS_NO_JUMP,
                       STATUS_NO_HAMMER, STATUS_NO_WAZA};
    for (const s32 status : BAD) {
        s32 turns = 0, power = 0;
        unit->getStatus(status, &turns, &power);
        if (turns != 0) {
            unit->setStatus(status, 0, 0);
        }
    }
}

/** Mario's side: he, his partner, his brother and the partners of players 3 and 4, while they stand. */
std::vector<BTLUNIT*> GetSide() {
    std::vector<BTLUNIT*> side;
    for (BTLUNIT* unit : g_BattleWork->m_Units) {
        if (unit != nullptr && unit->m_Belong == unit::BTL_BELONG_PLAYER && unit->m_Hp > 0 &&
            (unit->m_KindId == UNITKIND_MARIO || unit->m_KindId == UNITKIND_PARTY)) {
            side.push_back(unit);
        }
    }
    return side;
}

/** 5 HP for everybody, 5 FP for Mario, and what is bad on them ends. */
void FinishRefresh(BTLUNIT*, s32, s32, s32) {
    for (BTLUNIT* unit : GetSide()) {
        pce_HealWithShow(unit, 5, unit == GetHero() ? 5 : 0);
        EndBadStatuses(unit);
    }
}

void PrepareLullaby(WEAPON* hit, BTLUNIT*, s32, s32) {
    hit->m_SleepRate = 100;
    hit->m_SleepTurn = 3;
}

/** 6 for sure: no badge, status or charge has a part in it. */
void PrepareStarStorm(WEAPON* hit, BTLUNIT*, s32, s32) {
    hit->m_RawPower[0] = 6;
    hit->m_SpecialFlags &= ~(data::WEAPON_SPECIAL_FLAG_BADGE_POWER | data::WEAPON_SPECIAL_FLAG_STATUS_POWER | data::WEAPON_SPECIAL_FLAG_CHARGEABLE);
    hit->m_SpecialFlags |= data::WEAPON_SPECIAL_FLAG_CANNOT_MISS;
}

void PrepareChillOut(WEAPON* hit, BTLUNIT*, s32, s32) {
    hit->m_SpecialFlags |= data::WEAPON_SPECIAL_FLAG_CANNOT_MISS;
    hit->m_AttackChangeRate = 100;
    hit->m_AttackChangeTurn = 3;
    hit->m_AttackChangeStrength = -2;
}

void FinishSmooch(BTLUNIT*, s32, s32, s32) {
    // With two brothers there is a kiss for everybody.
    if (pce::brothers::GetLuigi() != nullptr) {
        for (BTLUNIT* unit : GetSide()) {
            pce_HealWithShow(unit, 20, 0);
        }
    } else if (BTLUNIT* const unit = GetAim()) {
        pce_HealWithShow(unit, 20, 0);
    }
}

void PrepareTimeOut(WEAPON* hit, BTLUNIT*, s32, s32) {
    hit->m_StopRate = 80;
    hit->m_StopTurn = 2;
}

void PrepareUpAndAway(WEAPON* hit, BTLUNIT*, s32, s32) { hit->m_KillRate = 50; }

void FinishStarBeam(BTLUNIT*, s32, s32, s32) { linked::FireBeam(); }

const Move kStarSpiritMoves[] = {
    {"PM64_GUESTS_SP_REFRESH", "PM64_GUESTS_SP_REFRESH_ABOUT", "PM64_GUESTS_HELP_NONE", "PARTY_WEAPON_PKR_KISS", 0, 0, SURE,
     REACH_HERO, WAY_STAND, {}, {1, 1, 1}, 0, UNGUARDABLE, RESIST_ALL, nullptr, nullptr, FinishRefresh, 1, linked::SPIRIT_POWER, linked::SPIRIT_LEAVES},
    {"PM64_GUESTS_SP_LULLABY", "PM64_GUESTS_SP_LULLABY_ABOUT", "PM64_GUESTS_HELP_NONE", "PARTY_WEAPON_PWD_LV1", 0, 0, SURE,
     REACH_ALL, WAY_STAND, {}, {1, 1, 1}, 0, UNGUARDABLE, RESIST_ALL, nullptr, PrepareLullaby, nullptr, 2, linked::SPIRIT_POWER, linked::SPIRIT_LEAVES},
    {"PM64_GUESTS_SP_STAR_STORM", "PM64_GUESTS_SP_STAR_STORM_ABOUT", "PM64_GUESTS_HELP_NONE", "PARTY_WEAPON_PWD_LV2", 0, 0, SURE,
     REACH_ALL, WAY_STAND, {{6, 6}, {6, 6}, {6, 6}}, {1, 1, 1}, NO_ELEMENT, UNGUARDABLE | PIERCES, RESIST_ALL, nullptr, PrepareStarStorm,
     nullptr, 3, linked::SPIRIT_POWER, linked::SPIRIT_LEAVES},
    {"PM64_GUESTS_SP_CHILL_OUT", "PM64_GUESTS_SP_CHILL_OUT_ABOUT", "PM64_GUESTS_HELP_NONE", "PARTY_WEAPON_PWD_LV3_KUMO", 0, 0, SURE,
     REACH_ALL, WAY_STAND, {}, {1, 1, 1}, 0, UNGUARDABLE, RESIST_ALL, nullptr, PrepareChillOut, nullptr, 2, linked::SPIRIT_POWER, linked::SPIRIT_LEAVES},
    {"PM64_GUESTS_SP_SMOOCH", "PM64_GUESTS_SP_SMOOCH_ABOUT", "PM64_GUESTS_HELP_NONE", "PARTY_WEAPON_PKR_KISS", 0, 0, SURE,
     REACH_FRIEND, WAY_STAND, {}, {1, 1, 1}, 0, UNGUARDABLE, RESIST_ALL, nullptr, nullptr, FinishSmooch, 3, linked::SPIRIT_POWER, linked::SPIRIT_LEAVES},
    {"PM64_GUESTS_SP_TIME_OUT", "PM64_GUESTS_SP_TIME_OUT_ABOUT", "PM64_GUESTS_HELP_NONE", "PARTY_WEAPON_PBM_LV1", 0, 0, SURE,
     REACH_ALL, WAY_STAND, {}, {1, 1, 1}, 0, UNGUARDABLE, RESIST_ALL, nullptr, PrepareTimeOut, nullptr, 2, linked::SPIRIT_POWER, linked::SPIRIT_LEAVES},
    {"PM64_GUESTS_SP_UP_AND_AWAY", "PM64_GUESTS_SP_UP_AND_AWAY_ABOUT", "PM64_GUESTS_HELP_NONE", "PARTY_WEAPON_PTR_LV2", 0, 0, SURE,
     REACH_ALL, WAY_STAND, {}, {1, 1, 1}, 0, UNGUARDABLE, RESIST_ALL, nullptr, PrepareUpAndAway, nullptr, 3, linked::SPIRIT_POWER, linked::SPIRIT_LEAVES},
    {"PM64_GUESTS_SP_STAR_BEAM", "PM64_GUESTS_SP_STAR_BEAM_ABOUT", "PM64_GUESTS_HELP_NONE", "PARTY_WEAPON_PNK_LV3_TSURANUKI", 0, 0, SURE,
     REACH_ALL, WAY_STAND, {}, {1, 1, 1}, 0, UNGUARDABLE, RESIST_ALL, nullptr, nullptr, FinishStarBeam, 0, linked::BEAM_POWER, linked::BEAM_LEAVES},
};

template <s32 N>
constexpr s32 CountMoves(const Move (&)[N]) {
    return N;
}

struct PartnerMoveSet : MoveSet {
    PartnerMoveSet(s32 party, bool (*isOn)(), const char* hitBase, const Move* moves, s32 count)
        : MoveSet(seq::ACTCLASS_PARTY_TECH, party, isOn, hitBase, moves, count) {
        look = OnPartnerMoveLook;
    }
};

PartnerMoveSet s_PartnerSets[] = {
    {pouch::PARTY_CHRISTINE, [] { return IsPartnerWorn(1); }, "PARTY_WEAPON_PKR_NORMAL_JUMP", kGoombario, CountMoves(kGoombario)},
    {pouch::PARTY_NOKOTARO, [] { return IsPartnerWorn(2); }, "PARTY_WEAPON_PNK_NORMAL_ATTACK", kKooper, CountMoves(kKooper)},
    {pouch::PARTY_BARREL, [] { return IsPartnerWorn(3); }, "PARTY_WEAPON_PBM_NORMAL", kBombette, CountMoves(kBombette)},
    {pouch::PARTY_YOSHI, [] { return IsPartnerWorn(4); }, "PARTY_WEAPON_PKR_NORMAL_JUMP", kParakarry, CountMoves(kParakarry)},
    {pouch::PARTY_CHUCHULINA, [] { return IsPartnerWorn(5); }, "PARTY_WEAPON_PBM_NORMAL", kWatt, CountMoves(kWatt)},
    {pouch::PARTY_VIVIAN, [] { return IsPartnerWorn(6); }, "PARTY_WEAPON_PTR_NORMAL", kSushie, CountMoves(kSushie)},
    {pouch::PARTY_CLOUD, [] { return IsPartnerWorn(7); }, "PARTY_WEAPON_PWD_NORMAL", kLakilester, CountMoves(kLakilester)},
    {pouch::PARTY_VIVIAN, [] { return IsPartnerWorn(8); }, "PARTY_WEAPON_PTR_NORMAL", kBow, CountMoves(kBow)},
};

const s32 SPIRITS = CountMoves(kStarSpiritMoves) - 1;
Move s_SpiritList[SPIRITS + 1];
bool ListSpiritMoves();
void OnSpiritLook(BTLUNIT*, const Move& move, s32 step);

/** Each Spirit's stands right after the Special of the Crystal Star that it comes with, and the Star Beam at the end. */
void SortSpirits(CommandWork* command, s32 first, s32 end) {
    for (s32 from = first; from < end; from++) {
        for (s32 k = 0; k < SPIRITS; k++) {
            const char* const star = strcmp(command->m_Weapons[from].m_Name, kStarSpiritMoves[k].name) == 0 ? g_SuperActionWeapons[k + 1] : nullptr;
            for (s32 i = 0; star != nullptr && i < from; i++) {
                if (strcmp(command->m_Weapons[i].m_Weapon->m_Name, star) == 0) {
                    std::rotate(command->m_Weapons + i + 1, command->m_Weapons + from, command->m_Weapons + from + 1);
                    break;
                }
            }
        }
    }
}

struct SpiritMoveSet : MoveSet {
    SpiritMoveSet() : MoveSet(seq::ACTCLASS_SUPER_ACTION, -1, ListSpiritMoves, "PARTY_WEAPON_PKR_KISS", s_SpiritList, SPIRITS + 1) {
        look = OnSpiritLook;
        sort = SortSpirits;
    }
} s_SpiritSet;

const char* GetIcon(s32 show, const Move& move) {
    const WEAPON* const row = data::GetWeapon(move.row);
    return row != nullptr ? linked::GetSpiritIcon(show, row->m_Icon) : nullptr;
}

/** The Spirits whose Crystal Star Mario has, then the Star Beam. What his Star Power isn't enough for is grey, as the game's own. */
bool ListSpiritMoves() {
    s_SpiritSet.count = 0;
    for (s32 i = 0; i < SPIRITS && IsSpiritMovesOn(); i++) {
        if (HasCrystalStar(i)) {
            s_SpiritList[s_SpiritSet.count] = kStarSpiritMoves[i];
            s_SpiritList[s_SpiritSet.count++].icon = GetIcon(i, kStarSpiritMoves[i]);
            portDiscoverReady("pm64_spirit_moves");
        }
    }
    if (IsStarBeamOn() && HasAllSevenCrystalStars()) {
        s_SpiritList[s_SpiritSet.count] = kStarSpiritMoves[SPIRITS];
        if (linked::IsPeachBeam()) {
            s_SpiritList[s_SpiritSet.count].name = "PM64_GUESTS_SP_PEACH_BEAM";
            s_SpiritList[s_SpiritSet.count].about = "PM64_GUESTS_SP_PEACH_BEAM_ABOUT";
        }
        s_SpiritList[s_SpiritSet.count].icon = GetIcon(linked::IsPeachBeam() ? linked::SHOW_PEACH_BEAM : linked::SHOW_STAR_BEAM, kStarSpiritMoves[SPIRITS]);
        s_SpiritSet.count++;
        portDiscoverReady("pm64_star_beam");
    }
    return s_SpiritSet.count > 0;
}

/** The Spirit comes as soon as the move begins: the move waits for it (Move::lead). */
void OnSpiritLook(BTLUNIT*, const Move& move, s32 step) {
    if (step != STEP_COMMAND) {
        return;
    }
    for (s32 i = 0; i < SPIRITS; i++) {
        if (strcmp(kStarSpiritMoves[i].name, move.name) == 0) {
            linked::BeginSpiritShow(i);
            portDiscoverUsed("pm64_spirit_moves");
            return;
        }
    }
    linked::BeginSpiritShow(linked::IsPeachBeam() ? linked::SHOW_PEACH_BEAM : linked::SHOW_STAR_BEAM);
    portDiscoverUsed("pm64_star_beam");
}

}  // namespace

/** Every frame (features/paper_cut/linked_spirits.cpp). */
void RunStylish() { UpdateStylish(); }
// For the cue on the picture (linked_spirits.cpp).
bool IsStylishWindowOpen() { return s_StylishFramesLeft > 0; }
int GetStylishFeedbackFrames() { return s_StylishFeedbackFrames; }
int GetLastStylishBonus() { return s_LastStylishBonus; }

}  // namespace pm64_guests
}  // namespace pce
