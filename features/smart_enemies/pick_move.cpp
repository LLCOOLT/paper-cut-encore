// Smarter enemies, bosses and the Pit of 100 Trials: which of its moves an enemy makes.
//
// Nothing is changed in the enemies' scripts. As an enemy's turn begins, what its script could do now is looked up with how
// often it would (features/dungeon_master/look_ahead.h); these shares are weighed anew for the moment, by what each move is
// for, and one is drawn from them. What the script doesn't leave to chance stays as it is: opening moves, phases, stories.
#include <stdio.h>
#include <stdlib.h>

#include <algorithm>
#include <string>
#include <vector>

#include "adventure_core/core.h"
#include "coop/coop.h"
#include "dungeon_master/look_ahead.h"
#include "encore/smart_enemies.h"
#include "online/mode_battle.h"
#include "online/online.h"
#include "paper_cut/dojo_boss.h"
#include "smart_enemies.h"
#include "wld/btl/battle.h"
#include "wld/btl/constants.h"
#include "wld/btl/data/unit_data.h"
#include "wld/btl/unit/btlunit.h"
#include "wld/btl/seq_command.h"
#include "wld/btl/unit/constants.h"

namespace {

using namespace wld::btl;
using data::WEAPON;
using look_ahead::Move;
using unit::BTLUNIT;

/** What a move is for (Paper Cut's port/smart_foes.h, whose weights these are). */
enum Role {
    ROLE_PLAIN,
    ROLE_STRONG,
    ROLE_HEAL,
    ROLE_HEAL_ALLY,
    ROLE_HARDER,
    ROLE_DODGY,
    ROLE_HIDE,
    ROLE_STRONGER,
    ROLE_CHARGE,
    ROLE_ALL,
    ROLE_STATUS,
    ROLE_CALL,
    ROLE_COUNTER,
    ROLE_DRAIN,
    ROLE_FILLER,
};
const char* const ROLE_NAMES[] = {"plain",    "strong", "heal",         "heal a friend", "defence up", "dodgy",  "hide",
                                  "power up", "charge", "hit everyone", "status",        "call",       "counter", "drain", "filler"};

bool IsStanding(const BTLUNIT* unit) {
    return unit != nullptr && unit->m_Hp > 0 && (unit->m_Attribute & (unit::UNITATTR_Corpse | unit::UNITATTR_Noncombatant)) == 0 &&
           unit->m_KindId != UNITKIND_NPC && unit->m_KindId != UNITKIND_MAPOBJ;
}

f32 GetShare(const BTLUNIT* unit) { return unit->m_MaxHp > 0 ? static_cast<f32>(unit->m_Hp) / static_cast<f32>(unit->m_MaxHp) : 1.0f; }

bool Has(BTLUNIT* unit, s32 status) {
    s32 turn = 0, power = 0;
    unit->getStatus(status, &turn, &power);
    return turn != 0;
}

bool IsAfflicted(BTLUNIT* unit) {
    for (const s32 status : {STATUS_SLEEP, STATUS_STAN, STATUS_GURUGURU, STATUS_POISON, STATUS_CONFUSION, STATUS_FIRE, STATUS_FREEZE,
                             STATUS_SMALL, STATUS_YOWAYOWA, STATUS_SOFT, STATUS_SLOW}) {
        if (Has(unit, status)) {
            return true;
        }
    }
    return false;
}

/** The battle as the enemy sees it. */
struct Scene {
    BTLUNIT* self;
    f32 share;
    f32 lowestShare;  // on its side, itself too
    int friends = 0;  // on its side, itself too
    int foes = 0, weakFoes = 0, afflictedFoes = 0;
};

Scene Look(BTLUNIT* self) {
    Scene scene{self, GetShare(self), GetShare(self)};
    for (BTLUNIT* unit : g_BattleWork->m_Units) {
        if (!IsStanding(unit)) {
            continue;
        }
        if (unit->m_Belong == self->m_Belong) {
            scene.friends++;
            scene.lowestShare = std::min(scene.lowestShare, GetShare(unit));
        } else if (unit->m_Belong == unit::BTL_BELONG_PLAYER) {
            scene.foes++;
            scene.weakFoes += unit->m_Hp <= 5 || unit->m_Hp * 4 <= unit->m_MaxHp;
            scene.afflictedFoes += IsAfflicted(unit);
        }
    }
    return scene;
}

s32 GetPower(const WEAPON* weapon) {
    return weapon == nullptr || weapon->m_DamageFunction == nullptr ? 0 : static_cast<s32>(std::max<s64>(weapon->m_RawPower[0], 0));
}

/** `hardest`: the power that no other of its moves reaches, or 0. */
Role GetRole(const std::string& kind, const WEAPON* weapon, s32 hardest) {
    if (weapon == nullptr) {
        return ROLE_CALL;
    }
    // The Swoopulas' bite gives them the HP it takes.
    if (kind.find("CHURURU") != std::string::npos && GetPower(weapon) > 0) {
        return ROLE_DRAIN;
    }
    const bool isForSelf = (weapon->m_TargetFlags & data::WEAPON_TARGET_FLAG_ONLY_SELF) != 0;
    if (weapon->m_ChargeTurn != 0) {
        return ROLE_CHARGE;
    }
    if (weapon->m_RawPower[0] < 0 || weapon->m_RegenerationHpTurn > 0) {
        return isForSelf ? ROLE_HEAL : ROLE_HEAL_ALLY;
    }
    if ((weapon->m_AttackChangeRate > 0 && weapon->m_AttackChangeStrength > 0) ||
        (weapon->m_SizeChangeRate > 0 && weapon->m_SizeChangeStrength > 0)) {
        return ROLE_STRONGER;
    }
    if (weapon->m_DefenceChangeRate > 0 && weapon->m_DefenceChangeStrength > 0) {
        return ROLE_HARDER;
    }
    if (weapon->m_YokeyokeRate > 0 && weapon->m_YokeyokeTurn != 0) {
        return ROLE_DODGY;
    }
    if (weapon->m_TransRate > 0 && weapon->m_TransTurn != 0) {
        return ROLE_HIDE;
    }
    if (weapon->m_CounterTurn != 0 || weapon->m_BombCounterTurn != 0) {
        return ROLE_COUNTER;
    }
    const bool harms = (weapon->m_SleepRate > 0 && weapon->m_SleepTurn != 0) || (weapon->m_StopRate > 0 && weapon->m_StopTurn != 0) ||
                       (weapon->m_GuruguruRate > 0 && weapon->m_GuruguruTurn != 0) || (weapon->m_PoisonRate > 0 && weapon->m_PoisonTurn != 0) ||
                       (weapon->m_KonranRate > 0 && weapon->m_KonranTurn != 0) || (weapon->m_FreezeRate > 0 && weapon->m_FreezeTurn != 0) ||
                       (weapon->m_FireRate > 0 && weapon->m_FireTurn != 0) || (weapon->m_SizeChangeRate > 0 && weapon->m_SizeChangeStrength < 0) ||
                       (weapon->m_AttackChangeRate > 0 && weapon->m_AttackChangeStrength < 0) ||
                       (weapon->m_DefenceChangeRate > 0 && weapon->m_DefenceChangeStrength < 0) || (weapon->m_SlowRate > 0 && weapon->m_SlowTurn != 0);
    if (hardest > 0 && GetPower(weapon) == hardest) {
        return ROLE_STRONG;
    }
    if (harms) {
        return ROLE_STATUS;
    }
    if (GetPower(weapon) == 0 && weapon->m_DamageFunction == nullptr && weapon->m_FPDamageFunction == nullptr) {
        return ROLE_FILLER;  // it does nothing at all
    }
    return GetPower(weapon) > 0 && (weapon->m_TargetFlags & data::WEAPON_TARGET_FLAG_SINGLE) == 0 ? ROLE_ALL : ROLE_PLAIN;
}

/** How much more or less such a move is worth now; 1: as its script has it. */
f32 GetWorth(Role role, const Scene& scene) {
    const bool isHurt = scene.share <= 0.5f;
    switch (role) {
    case ROLE_STRONG:
        return scene.weakFoes > 0 ? 3.0f : scene.share <= 0.3f ? 1.8f : 1.3f;
    case ROLE_HEAL:
        return scene.share >= 0.999f ? 0.0f : scene.share <= 0.35f ? 6.0f : scene.share <= 0.6f ? 1.5f : 0.4f;
    case ROLE_HEAL_ALLY:
        return scene.lowestShare >= 0.999f ? 0.0f : scene.lowestShare <= 0.4f ? 5.0f : scene.lowestShare <= 0.7f ? 1.2f : 0.3f;
    case ROLE_HARDER:
        return Has(scene.self, STATUS_HARD) ? 0.1f : isHurt ? 2.5f : 1.0f;
    case ROLE_DODGY:
        return Has(scene.self, STATUS_DODGE) ? 0.1f : isHurt ? 2.5f : 1.0f;
    case ROLE_HIDE:
        return Has(scene.self, STATUS_TRANS) ? 0.1f : isHurt ? 2.5f : 1.0f;
    case ROLE_STRONGER:
        return Has(scene.self, STATUS_BIG) || Has(scene.self, STATUS_TUYOTUYO) ? 0.1f : scene.weakFoes > 0 ? 0.5f : 1.3f;
    case ROLE_DRAIN:
        return scene.lowestShare >= 0.999f ? 0.6f : scene.lowestShare <= 0.5f ? 2.5f : 1.0f;
    case ROLE_FILLER:
        return scene.weakFoes > 0 ? 0.8f : 0.5f;
    case ROLE_CHARGE:
        return scene.self->m_Status.m_Charge > 0 ? 0.1f : scene.weakFoes > 0 ? 0.3f : 1.2f;
    case ROLE_ALL:
        return scene.foes >= 2 ? (scene.weakFoes >= 2 ? 2.5f : 1.5f) : 0.5f;
    case ROLE_STATUS: {
        const f32 worth = scene.foes > 0 && scene.afflictedFoes >= scene.foes ? 0.3f : scene.afflictedFoes == 0 ? 1.4f : 1.0f;
        return scene.weakFoes > 0 ? worth * 0.6f : worth;
    }
    case ROLE_CALL:
        return scene.friends <= 1 ? 2.5f : scene.friends >= 4 ? 0.3f : 1.0f;
    case ROLE_COUNTER:
        return Has(scene.self, STATUS_COUNTER) ? 0.1f : isHurt ? 1.8f : 1.0f;
    default:
        return 1.0f;
    }
}

bool IsLogged() {
    static const bool s_IsLogged = getenv("PCE_FOES_LOG") != nullptr;
    return s_IsLogged;
}

/** Bosses, and whoever stands in the Pit of 100 Trials. */
bool IsMatched() {
    const FieldBattleInfo* const info = g_BattleWork->m_FieldBattleInfo;
    return (info != nullptr && info->m_SetData != nullptr && (info->m_SetData->m_Flags & BATTLESET_FLAG_BOSS) != 0) ||
           pce::online::GetMapName().compare(0, 4, "jon_") == 0;
}

}  // namespace

void pce_PickEnemyMove(BTLUNIT* unit) {
    if (pce_DojoPicksMove(unit)) {
        return;
    }
    const bool isAsked = pce::smart_enemies::IsSmart(unit) && IsMatched();
    if (!isAsked || pce::coop::GetEnemiesPlayer() != 0 || pce::online::GetEnemiesSeat() >= 0 || !unit->canAct() || Has(unit, STATUS_CONFUSION) ||
        (unit->m_AttackEventMode & (ATTACK_EVENT_MODE_CERTAIN | ATTACK_EVENT_MODE_HIDE)) != 0) {
        return;
    }
    bool hasChance = false;
    const std::vector<Move> moves = look_ahead::Find(unit, &hasChance);
    if (!hasChance || moves.size() < 2) {
        return;
    }
    s32 hardest = 0, second = 0;
    for (const Move& move : moves) {
        const s32 power = GetPower(move.weapon);
        second = std::max(second, std::min(power, hardest));
        hardest = std::max(hardest, power);
    }
    hardest = hardest > second ? hardest : 0;
    const Scene scene = Look(unit);
    std::vector<s32> weights;
    s32 all = 0, rest = 100;
    for (const Move& move : moves) {
        const Role role = GetRole(unit->m_Kind, move.weapon, hardest);
        const f32 worth = GetWorth(role, scene);
        // Rare moves stay possible, and one that makes no sense now is out.
        const s32 weight = worth > 0.0f ? std::max(1, static_cast<s32>(static_cast<f32>(std::max(move.percent, 1)) * worth * 10.0f + 0.5f)) : 0;
        weights.push_back(weight);
        all += weight;
        rest -= move.percent;
        if (IsLogged()) {
            fprintf(stderr, "[foes] unit %d %s: %s, %d in 100, now %d\n", unit->m_Id, move.weapon != nullptr ? move.weapon->m_Name : "a call for help",
                    ROLE_NAMES[role], move.percent, weight);
        }
    }
    const s32 own = std::max(rest, 0) * 10;  // the turns in which it does something else than these
    if (all <= 0) {
        return;
    }
    s32 at = pce::adventure::Random(all + own);
    for (size_t i = 0; i < moves.size(); i++) {
        if (at < weights[i]) {
            look_ahead::Steer(unit, moves[i], nullptr, nullptr);
            if (IsLogged()) {
                fprintf(stderr, "[foes] unit %d picks %s\n", unit->m_Id, moves[i].weapon != nullptr ? moves[i].weapon->m_Name : "a call for help");
            }
            return;
        }
        at -= weights[i];
    }
}
