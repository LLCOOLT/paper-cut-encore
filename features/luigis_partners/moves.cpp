// The battle moves of Luigi's partners, in place of those of the partners whose places they take. What each does, its power
// and its price are the GameCube version's. Its many action commands are made of three here: where that one has buttons in a
// row, lights or a turning stick, this one has A again and again. Blooey's Ink Read is Goombella's Tattle, which stays.
#include <string.h>

#include <algorithm>

#include "../paper_cut/linked_members.h"
#include "../framework/kit.h"
#include "../play_as/own_moves.h"
#include "encore/features.h"
#include "pouch/pouch.h"
#include "wld/btl/audience.h"
#include "wld/btl/battle.h"
#include "wld/btl/constants.h"
#include "wld/btl/seq/constants.h"
#include "wld/btl/seq_command.h"
#include "wld/btl/unit/constants.h"
#include "wld/btl/unit/parts.h"

namespace {

using namespace pce::own_moves;
using namespace wld::btl;

const u32 RESIST_ALL = 0x7ff;
const u32 FROM_THE_SIDE = data::WEAPON_COUNTER_RESIST_THORN_HEAD;
const u32 IN_A_SHELL =
    data::WEAPON_COUNTER_RESIST_THORN_HEAD | data::WEAPON_COUNTER_RESIST_THORN_FRONT | data::WEAPON_COUNTER_RESIST_FIRE;
const u32 FLIPS = data::WEAPON_SPECIAL_FLAG_TURN | data::WEAPON_SPECIAL_FLAG_TURN_ROCK;
const u32 PIERCES = data::WEAPON_SPECIAL_FLAG_PIERCE_DEFENCE;
const u32 UNGUARDABLE = data::WEAPON_SPECIAL_FLAG_UNGUARDABLE;
const u32 NO_ELEMENT = data::WEAPON_ELEMENT_PARTY;  // only the sound of a partner's hit
const u32 BLAST = data::WEAPON_ELEMENT_EXPLOSION;
const char* const BLAST_EFFECT = "Eff_chBOMB_BTL_Bakuhatu_Hit";

/** Paper Cut's setting and the partners' wheel say who stands in a place (features/paper_cut/linked_members.h). */
bool IsHere(int place, int friendNumber) { return linked::GetWornLuigi(place) == friendNumber; }

// --- Blooey ---

void Dizzy(WEAPON* hit, BTLUNIT* unit, s32 rank, s32 level) {
    hit->m_GuruguruRate = level >= 3 ? 100 : 50;
    hit->m_GuruguruTurn = level >= 3 ? 2 : 1;
    if (rank == 2 && level >= 3) {
        hit->m_DefenceChangeRate = 100;
        hit->m_DefenceChangeTurn = 1;
        hit->m_DefenceChangeStrength = -1;
    }
}

void Bind(WEAPON* hit, BTLUNIT* unit, s32 rank, s32 level) {
    if (level > 0) {
        hit->m_StopRate = 100;
        hit->m_StopTurn = rank == 2 ? 2 : 1;
    }
}

const Move kBlooey[] = {
    {"LUIGIS_PARTNERS_TORPEDO", "LUIGIS_PARTNERS_TORPEDO_ABOUT", "LUIGIS_PARTNERS_HELP_HOLD", "PARTY_WEAPON_PKR_NORMAL_JUMP", 0, 0, HOLD,
     REACH_LOW, WAY_RAM, {{1, 2}, {2, 4}, {3, 5}}, {1, 1, 1}, NO_ELEMENT, 0, FROM_THE_SIDE, nullptr, nullptr, nullptr},
    {"LUIGIS_PARTNERS_INK", "LUIGIS_PARTNERS_INK_ABOUT", "LUIGIS_PARTNERS_HELP_MASH", "PARTY_WEAPON_PKR_RENZOKU_ZUTSUKI", 0, 3, MASH,
     REACH_GROUND, WAY_NEAR, {}, {1, 1, 1}, 0, UNGUARDABLE, RESIST_ALL, nullptr, Dizzy, nullptr},
    {"LUIGIS_PARTNERS_TENTACLE", "LUIGIS_PARTNERS_TENTACLE_ABOUT", "LUIGIS_PARTNERS_HELP_TIMED", "PARTY_WEAPON_PKR_KISS", 1, 2, TIMED,
     REACH_LOW, WAY_RAM, {{1, 1}, {1, 2}, {2, 2}}, {1, 1, 1}, NO_ELEMENT, 0, FROM_THE_SIDE, nullptr, Bind, nullptr},
};

// --- Jerry ---

/** Each charge packed in takes 1 from its defence. */
void Demolish(WEAPON* hit, BTLUNIT* unit, s32 rank, s32 level) {
    if (level > 0) {
        hit->m_DefenceChangeRate = 100;
        hit->m_DefenceChangeTurn = 2;
        hit->m_DefenceChangeStrength = -level;
    }
}

void Charge(BTLUNIT* unit, s32 rank, s32 level, s32 dealt) {
    if (BTLUNIT* hero = GetHero()) {
        hero->setStatus(STATUS_CHARGE, 1, rank == 2 ? 4 : 3);
    }
}

const Move kJerry[] = {
    {"LUIGIS_PARTNERS_LIT_FUSE", "LUIGIS_PARTNERS_LIT_FUSE_ABOUT", "LUIGIS_PARTNERS_HELP_HOLD", "PARTY_WEAPON_PBM_NORMAL", 0, 0, HOLD,
     REACH_ANY, WAY_RAM, {{2, 4}, {3, 5}, {3, 6}}, {1, 1, 1}, BLAST, UNGUARDABLE | FLIPS, RESIST_ALL, BLAST_EFFECT, nullptr, nullptr},
    {"LUIGIS_PARTNERS_SHORT_FUSE", "LUIGIS_PARTNERS_SHORT_FUSE_ABOUT", "LUIGIS_PARTNERS_HELP_MASH", "PARTY_WEAPON_PBM_LV1", 0, 2, MASH,
     REACH_HERO, WAY_STAND, {}, {1, 1, 1}, 0, UNGUARDABLE, RESIST_ALL, nullptr, nullptr, Charge},
    {"LUIGIS_PARTNERS_BIG_BANG", "LUIGIS_PARTNERS_BIG_BANG_ABOUT", "LUIGIS_PARTNERS_HELP_MASH", "PARTY_WEAPON_PBM_LV2", 1, 4, MASH,
     REACH_ALL, WAY_NEAR, {{3, 4}, {3, 4}, {4, 5}}, {1, 1, 1}, BLAST, UNGUARDABLE | FLIPS, RESIST_ALL, BLAST_EFFECT, nullptr, nullptr},
    {"LUIGIS_PARTNERS_DEMOLITION", "LUIGIS_PARTNERS_DEMOLITION_ABOUT", "LUIGIS_PARTNERS_HELP_MASH", "PARTY_WEAPON_PBM_LV3", 2, 6, MASH,
     REACH_ANY, WAY_RAM, {{3, 5}, {3, 5}, {3, 5}}, {1, 1, 1}, BLAST, UNGUARDABLE | FLIPS | PIERCES, RESIST_ALL, BLAST_EFFECT, Demolish, nullptr},
};

// --- Torque ---

/** While Mario has Torque's spikes: the turn they came in, or -1. */
s32 s_SpikeTurn = -1;

void SetSpikes(BTLUNIT* mario, bool isOn) {
    for (unit::UNITPARTS* part = mario != nullptr ? mario->m_Parts : nullptr; part != nullptr; part = part->m_Next) {
        if (isOn) {
            part->m_CounterAttribute |= unit::PARTSATTRCOUNTER_ThornHead;
        } else {
            part->m_CounterAttribute &= ~unit::PARTSATTRCOUNTER_ThornHead;
        }
    }
}

void Repair(BTLUNIT* unit, s32 rank, s32 level, s32 dealt) {
    if (BTLUNIT* hero = GetHero()) {
        unit::RunRecoverHpEvent(hero, 5 + std::max(level - 1, 0));
    }
}

void Bristle(BTLUNIT* unit, s32 rank, s32 level, s32 dealt) {
    BTLUNIT* hero = GetHero();
    if (hero == nullptr || level == 0) {
        return;
    }
    SetSpikes(hero, true);
    s_SpikeTurn = static_cast<s32>(g_BattleWork->m_Turn);
    if (rank == 2) {
        hero->setStatus(STATUS_HARD, 1, 1);
    }
}

const Move kTorque[] = {
    {"LUIGIS_PARTNERS_SLIDE", "LUIGIS_PARTNERS_SLIDE_ABOUT", "LUIGIS_PARTNERS_HELP_HOLD", "PARTY_WEAPON_PNK_NORMAL_ATTACK", 0, 0, HOLD,
     REACH_GROUND, WAY_SLIDE, {{1, 2}, {2, 3}, {3, 5}}, {1, 1, 1}, NO_ELEMENT, FLIPS, IN_A_SHELL, nullptr, nullptr, nullptr},
    {"LUIGIS_PARTNERS_WRENCH", "LUIGIS_PARTNERS_WRENCH_ABOUT", "LUIGIS_PARTNERS_HELP_MASH", "PARTY_WEAPON_PNK_SYUBIBIN_KOURA", 0, 3, MASH,
     REACH_HERO, WAY_STAND, {}, {1, 1, 1}, 0, UNGUARDABLE, RESIST_ALL, nullptr, nullptr, Repair},
    {"LUIGIS_PARTNERS_SPIKES", "LUIGIS_PARTNERS_SPIKES_ABOUT", "LUIGIS_PARTNERS_HELP_HOLD", "PARTY_WEAPON_PNK_LV2", 1, 4, HOLD,
     REACH_HERO, WAY_STAND, {}, {1, 1, 1}, 0, UNGUARDABLE, RESIST_ALL, nullptr, nullptr, Bristle},
    {"LUIGIS_PARTNERS_DROP", "LUIGIS_PARTNERS_DROP_ABOUT", "LUIGIS_PARTNERS_HELP_TIMED", "PARTY_WEAPON_PNK_LV3_TSURANUKI", 2, 5, TIMED,
     REACH_LOW, WAY_DROP, {{3, 6}, {3, 6}, {3, 6}}, {1, 1, 1}, NO_ELEMENT, FLIPS | data::WEAPON_SPECIAL_FLAG_LOSE_FEATHER, IN_A_SHELL,
     nullptr, nullptr, nullptr},
};

// --- Hayzee ---

void Lull(WEAPON* hit, BTLUNIT* unit, s32 rank, s32 level) {
    const s32 rates[] = {0, 50, 75, 100};
    hit->m_SleepRate = rates[level];
    hit->m_SleepTurn = rank >= 1 ? 3 : 2;
}

/** The crowd hits: the more of them, the harder. */
void Show(WEAPON* hit, BTLUNIT* unit, s32 rank, s32 level) {
    // Unproven: that this number of the audience's is how many have come.
    const s32 crowd = static_cast<s32>(g_BattleWork->m_Audience->m_TargetNum);
    hit->m_RawPower[0] = level == 0 ? 1 : 1 + crowd / 50 + (level >= 3 ? 1 : 0) + (rank == 2 ? 1 : 0);
}

void Encore(BTLUNIT* unit, s32 rank, s32 level, s32 dealt) {
    BTLUNIT* hero = GetHero();
    if (hero != nullptr && level > 0 && hero->canAct()) {
        hero->m_MoveCount++;
        if (hero->m_MultiItemState == UNIT_MOVE_STATE_DONE) {
            hero->m_MultiItemState = UNIT_MOVE_STATE_NORMAL;
        }
        hero->m_MoveColorLvTarget = 255.0f;  // bright, as before a move
    }
}

const Move kHayzee[] = {
    {"LUIGIS_PARTNERS_SOFT_SHOE", "LUIGIS_PARTNERS_SOFT_SHOE_ABOUT", "LUIGIS_PARTNERS_HELP_TIMED", "PARTY_WEAPON_PWD_NORMAL", 0, 0, TIMED,
     REACH_LOW, WAY_LEAP, {{1, 2}, {2, 4}, {3, 6}}, {1, 1, 1}, NO_ELEMENT, 0, 0, nullptr, nullptr, nullptr},
    {"LUIGIS_PARTNERS_LULLABY", "LUIGIS_PARTNERS_LULLABY_ABOUT", "LUIGIS_PARTNERS_HELP_MASH", "PARTY_WEAPON_PWD_LV1", 0, 3, MASH,
     REACH_ALL, WAY_STAND, {}, {1, 1, 1}, 0, UNGUARDABLE, RESIST_ALL, nullptr, Lull, nullptr},
    {"LUIGIS_PARTNERS_SHOW", "LUIGIS_PARTNERS_SHOW_ABOUT", "LUIGIS_PARTNERS_HELP_MASH", "PARTY_WEAPON_PWD_LV2", 1, 5, MASH,
     REACH_ALL, WAY_STAND, {{1, 2}, {1, 2}, {1, 2}}, {1, 1, 1}, NO_ELEMENT, UNGUARDABLE | PIERCES, RESIST_ALL, nullptr, Show, nullptr},
    {"LUIGIS_PARTNERS_ENCORE", "LUIGIS_PARTNERS_ENCORE_ABOUT", "LUIGIS_PARTNERS_HELP_HOLD", "PARTY_WEAPON_PWD_LV3_KUMO", 2, 3, HOLD,
     REACH_HERO, WAY_STAND, {}, {1, 1, 1}, 0, UNGUARDABLE, RESIST_ALL, nullptr, nullptr, Encore},
};

// --- Screamy ---

void Hide(BTLUNIT* unit, s32 rank, s32 level, s32 dealt) {
    BTLUNIT* hero = GetHero();
    if (hero != nullptr && level > 0) {
        hero->setStatus(rank == 2 ? STATUS_TRANS : STATUS_DODGE, 1, 0);
    }
}

void Scream(WEAPON* hit, BTLUNIT* unit, s32 rank, s32 level) {
    const s32 rates[] = {20, 30, 45, 60};
    hit->m_BikkuriRate = rates[level];  // it runs away
    if (level >= 3) {
        hit->m_StopRate = 50;
        hit->m_StopTurn = 1;
    }
}

void Sap(WEAPON* hit, BTLUNIT* unit, s32 rank, s32 level) { hit->m_RawPower[0] = 1 + level; }

void GiveSapped(BTLUNIT* unit, s32 rank, s32 level, s32 dealt) {
    BTLUNIT* hero = GetHero();
    if (hero != nullptr && dealt > 0) {
        unit::RunRecoverHpEvent(hero, dealt);
    }
}

const Move kScreamy[] = {
    {"LUIGIS_PARTNERS_SWARM", "LUIGIS_PARTNERS_SWARM_ABOUT", "LUIGIS_PARTNERS_HELP_SWARM", "PARTY_WEAPON_PTR_NORMAL", 0, 0, TIMED,
     REACH_ANY, WAY_RAM, {{1, 1}, {1, 1}, {1, 1}}, {4, 5, 5}, NO_ELEMENT, PIERCES, FROM_THE_SIDE, nullptr, nullptr, nullptr},
    {"LUIGIS_PARTNERS_SHADE", "LUIGIS_PARTNERS_SHADE_ABOUT", "LUIGIS_PARTNERS_HELP_MASH", "PARTY_WEAPON_PTR_LV1", 0, 3, MASH,
     REACH_HERO, WAY_STAND, {}, {1, 1, 1}, 0, UNGUARDABLE, RESIST_ALL, nullptr, nullptr, Hide},
    {"LUIGIS_PARTNERS_SCREAM", "LUIGIS_PARTNERS_SCREAM_ABOUT", "LUIGIS_PARTNERS_HELP_MASH", "PARTY_WEAPON_PTR_LV2", 1, 4, MASH,
     REACH_ALL, WAY_STAND, {}, {1, 1, 1}, 0, UNGUARDABLE, RESIST_ALL, nullptr, Scream, nullptr},
    {"LUIGIS_PARTNERS_SAP", "LUIGIS_PARTNERS_SAP_ABOUT", "LUIGIS_PARTNERS_HELP_MASH", "PARTY_WEAPON_PTR_LV3", 2, 5, MASH,
     REACH_ANY, WAY_LEAP, {{1, 2}, {1, 2}, {1, 2}}, {1, 1, 1}, NO_ELEMENT, UNGUARDABLE | PIERCES, RESIST_ALL, nullptr, Sap, GiveSapped},
};

template <s32 N>
constexpr s32 Count(const Move (&)[N]) {
    return N;
}

// Where they stay in place they play the glad pose of an appeal, which looks.cpp turns into one of their own.
void Pose(BTLUNIT* unit, const Move& move, s32 step) {
    if (step == STEP_ATTACK && (move.way == WAY_STAND || move.way == WAY_NEAR)) {
        unit->changePoseType(POSETYPE_APPEAL);
    }
}

struct Set : MoveSet {
    Set(s32 party, bool (*isOn)(), const char* hitBase, const Move* moves, s32 count)
        : MoveSet(seq::ACTCLASS_PARTY_TECH, party, isOn, hitBase, moves, count) {
        look = Pose;
    }
};
Set s_Sets[] = {
    {pouch::PARTY_CHRISTINE, [] { return IsHere(pouch::PARTY_CHRISTINE, 1); }, "PARTY_WEAPON_PKR_NORMAL_JUMP", kBlooey, Count(kBlooey)},
    {pouch::PARTY_BARREL, [] { return IsHere(pouch::PARTY_BARREL, 2); }, "PARTY_WEAPON_PBM_NORMAL", kJerry, Count(kJerry)},
    {pouch::PARTY_NOKOTARO, [] { return IsHere(pouch::PARTY_NOKOTARO, 3); }, "PARTY_WEAPON_PNK_NORMAL_ATTACK", kTorque, Count(kTorque)},
    {pouch::PARTY_CLOUD, [] { return IsHere(pouch::PARTY_CLOUD, 4); }, "PARTY_WEAPON_PWD_NORMAL", kHayzee, Count(kHayzee)},
    {pouch::PARTY_VIVIAN, [] { return IsHere(pouch::PARTY_VIVIAN, 5); }, "PARTY_WEAPON_PTR_NORMAL", kScreamy, Count(kScreamy)},
};

}  // namespace

void pce_UpdateLuigisMoves() {
    if (s_SpikeTurn < 0) {
        return;
    }
    if (g_BattleWork == nullptr || !g_BattleWork->m_Active) {
        s_SpikeTurn = -1;
        return;
    }
    // They hold through the enemies' turn, and go when the next one begins, or with the battle.
    if (static_cast<s32>(g_BattleWork->m_Turn) != s_SpikeTurn) {
        SetSpikes(g_BattleWork->getMario(), false);
        s_SpikeTurn = -1;
    }
}
