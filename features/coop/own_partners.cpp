// Own partners: players 2 to 4 have a partner who is never Mario's, with a level, HP, FP and BP of their own
// (docs/PLAYERS.md).
//
// What a player has is kept in the game's own list of story words, so it is saved, copied, put back after a mode and
// forgotten in a new game with everything else of the file. A word that was never set is 0: such a player is at level 1.

#include <stdio.h>
#include <string.h>

#include <algorithm>

#include "brothers/brothers.h"
#include "coop.h"
#include "lent.h"
#include "encore/coop.h"
#include "encore/pilot_battle.h"
#include "framework/kit.h"
#include "hud/hud.h"
#include "paper_cut/online_rows.h"
#include "pouch/pouch.h"
#include "pouch/switch.h"
#include "versus/sides.h"
#include "wld/btl/battle.h"
#include "wld/btl/constants.h"
#include "wld/btl/data/unit_data.h"
#include "wld/btl/unit/btlunit.h"
#include "wld/btl/unit/constants.h"

namespace pce {
namespace coop {
namespace {

using namespace wld::btl;
using unit::BTLUNIT;

// The GameCube version's rules: HP, FP and BP grow in turn, a level for every 100 Star Points.
const s32 START_HP = 10, START_FP = 5, START_BP = 3;
const s32 GAIN_HP = 5, GAIN_FP = 5, GAIN_BP = 3;
const s32 HP_MAX = 200, FP_MAX = 200, BP_MAX = 99, LEVEL_MAX = 99;
const s32 LEVEL_POINTS = 100;
const int NOTICE_FRAMES = 150;

const char* const FIELDS[] = {"LEVEL", "SP", "HP", "MAX_HP", "FP", "MAX_FP", "BP"};
const int FIELD_COUNT = sizeof(FIELDS) / sizeof(FIELDS[0]);
static_assert(sizeof(Stats) == FIELD_COUNT * sizeof(s32), "a word for each number");

void GetWord(int player, int field, char (*name)[32]) { snprintf(*name, sizeof(*name), "PCE_COOP_P%d_%s", player + 1, FIELDS[field]); }

void SetStats(int player, const Stats& stats) {
    const s32* values = &stats.level;
    for (int i = 0; i < FIELD_COUNT; i++) {
        char name[32];
        GetWord(player, i, &name);
        pouch::g_Switch->setGsw(name, values[i]);
    }
}

/** This battle's units with a player's own numbers. */
struct Owned {
    const BTLUNIT* unit = nullptr;
    int player = 0;
    s32 points = 0;  // Star Points for the enemies beaten so far
};
struct Battle {
    const BattleWork* battle = nullptr;
    Owned owned[PLAYER_COUNT];
    const BTLUNIT* counted[UNIT_MAX] = {};  // the enemy at each place whose Star Points were counted last, and in which turn
    s32 countedTurn[UNIT_MAX] = {};
    s32 marioPartner = 0;  // who was out in the field while player 2's partner has the place
    s32 firstPartner = 0;  // whom Mario brought
};
Battle s_Battle;

/** A level reached that is still to be told. */
struct Notice {
    s32 level = 0;
    int gain = 0;
};
Notice s_Notices[PLAYER_COUNT];

Owned* Find(const BTLUNIT* unit) {
    if (unit == nullptr || g_BattleWork == nullptr || unit->m_KindId != UNITKIND_PARTY) {
        return nullptr;
    }
    for (Owned& owned : s_Battle.owned) {
        if (owned.unit == unit) {
            return &owned;
        }
    }
    return nullptr;
}

/** The highest HP and FP; `badges` is what the badges for partners add to the HP. */
void SetHighest(BTLUNIT* unit, const Stats& stats, s32 badges) {
    unit->m_BaseMaxHp = static_cast<s16>(stats.maxHp);
    unit->m_MaxHp = static_cast<s16>(stats.maxHp + badges);
    unit->m_BaseMaxFp = static_cast<s16>(stats.maxFp);
    unit->m_MaxFp = static_cast<s16>(stats.maxFp);
}

void Dress(BTLUNIT* unit, int player, s32 hp, s32 fp) {
    const s32 badges = unit->m_MaxHp - unit->m_BaseMaxHp;
    SetHighest(unit, GetStats(player), badges);
    if (unit->m_Hp < 1) {
        unit->m_Status.m_KoTurn = 0;  // he was beaten as Mario's partner, not as this player's
    }
    unit->m_Hp = static_cast<s16>(std::min<s32>(hp, unit->m_MaxHp));
    unit->m_Fp = static_cast<s16>(std::min<s32>(fp, unit->m_MaxFp));
}

/** Star Points of an enemy for somebody at `level`: the game's own rule for Mario (btl::unit::GetExp). */
s32 GetPoints(const BTLUNIT* enemy, s32 level) {
    if (enemy->m_Rank < level) {
        return 0;
    }
    const s32 count = g_BattleWork->m_FieldBattleInfo->m_SetData->m_Group->m_UnitNum;
    const f32 rate = count <= 2 ? 1.0f : count == 3 ? 1.1f : count == 4 ? 1.3f : 1.5f;
    return enemy->m_UnitData->m_Exp + static_cast<s32>(rate * (enemy->m_Rank - level) * 0.5f);
}

void GivePoints(int player, Stats* stats, s32 points) {
    if (stats->level >= LEVEL_MAX) {
        return;
    }
    stats->points += std::clamp<s32>(points, 1, LEVEL_POINTS);
    while (stats->points >= LEVEL_POINTS && stats->level < LEVEL_MAX) {
        stats->points -= LEVEL_POINTS;
        const int gain = (stats->level - 1) % 3;
        stats->level++;
        if (gain == 0) {
            stats->maxHp = std::min(stats->maxHp + GAIN_HP, HP_MAX);
        } else if (gain == 1) {
            stats->maxFp = std::min(stats->maxFp + GAIN_FP, FP_MAX);
        } else {
            stats->bp = std::min(stats->bp + GAIN_BP, BP_MAX);
        }
        stats->hp = stats->maxHp;
        stats->fp = stats->maxFp;
        s_Notices[player].level = stats->level;
        s_Notices[player].gain = gain;
        fprintf(stderr, "[coop] player %d reaches level %d\n", player + 1, stats->level);
    }
}

/** Mario's HP or FP is full again on the field (a Heart Block, an inn, a new level): so is everybody's. */
void UpdateRest() {
    static s32 s_Hp = -1, s_Fp = -1;
    const pouch::PouchData* pouch = pouch::g_PouchData;
    if (!HasOwnPartners() || pouch == nullptr || !features::IsInGame() || pce_IsBattleOn()) {
        s_Hp = -1;
        return;
    }
    if (s_Hp >= 0 && ((pouch->hp >= pouch->maxHp && s_Hp < pouch->maxHp) || (pouch->fp >= pouch->maxFp && s_Fp < pouch->maxFp))) {
        for (int player = 1; player < PLAYER_COUNT; player++) {
            Stats stats = GetStats(player);
            if (stats.hp < stats.maxHp || stats.fp < stats.maxFp) {
                stats.hp = stats.maxHp;
                stats.fp = stats.maxFp;
                SetStats(player, stats);
            }
        }
    }
    s_Hp = pouch->hp;
    s_Fp = pouch->fp;
}

features::EachFrame s_Frame(UpdateRest);

hud::Painter s_Painter([](hud::Canvas& canvas) {
    static int s_Frames = 0;
    if (!hud::IsFieldFree()) {
        return;
    }
    for (int player = 1; player < PLAYER_COUNT; player++) {
        Notice& notice = s_Notices[player];
        if (notice.level == 0) {
            continue;
        }
        static const char* const TEXTS[] = {"COOP_LEVEL_HP", "COOP_LEVEL_FP", "COOP_LEVEL_BP"};
        canvas.notice(hud::GetText(TEXTS[notice.gain], {hud::ToText(player + 1), hud::ToText(notice.level)}));
        if (++s_Frames >= NOTICE_FRAMES) {
            s_Frames = 0;
            notice = Notice();
        }
        break;  // one after the other
    }
});

}  // namespace

bool HasOwnPartners() {
    static const paper_cut::Row s_OwnPartners("coop_own_partners", 0);  // Multiplayer > Own partners
    return s_OwnPartners != 0;
}

// (In Brothers mode player 2 is Luigi and player 3 has Mario's partner.)
bool HasNobodyYet() {
    const pouch::PouchData* const pouch = pouch::g_PouchData;
    if (pouch == nullptr || pouch->side != pouch::SIDE_MARIO || pouch->followingParty != 0) {
        return false;
    }
    for (s32 id = 1; id < pouch::PARTY_COUNT; id++) {
        if (pouch->party[id].joined) {
            return false;
        }
    }
    return true;
}

int GetFirstCompanionPlayer() {
    // (without a partner of Mario's, whoever would play him has a companion as well)
    // With Luigi in the partner's place Mario's walks unseen and has no player.
    const int partners = brothers::IsOn() ? 2 : 1;
    return HasOwnPartners() ? 1 : HasNobodyYet() || brothers::IsPartner() ? partners : partners + 1;
}

Stats GetStats(int player) {
    Stats stats;
    s32* values = &stats.level;
    for (int i = 0; i < FIELD_COUNT; i++) {
        char name[32];
        GetWord(player, i, &name);
        values[i] = pouch::g_Switch->getGsw(name);
    }
    if (stats.level < 1) {
        return Stats{1, 0, START_HP, START_HP, START_FP, START_FP, START_BP};
    }
    stats.maxHp = std::clamp(stats.maxHp, 1, HP_MAX);
    stats.hp = std::clamp(stats.hp, 1, stats.maxHp);
    stats.maxFp = std::clamp(stats.maxFp, 0, FP_MAX);
    stats.fp = std::clamp(stats.fp, 0, stats.maxFp);
    return stats;
}

void GiveOwnStats(BTLUNIT* unit, int player) {
    if (!HasOwnPartners()) {
        return;
    }
    s_Battle.owned[player].unit = unit;
    s_Battle.owned[player].player = player;
    const Stats stats = GetStats(player);
    Dress(unit, player, stats.hp, stats.fp);
    fprintf(stderr, "[coop] player %d's own partner: level %d, HP %d/%d, FP %d/%d\n", player + 1, stats.level, unit->m_Hp,
            unit->m_MaxHp, unit->m_Fp, unit->m_MaxFp);
}

int GetOwnPlayer(const BTLUNIT* unit) {
    const Owned* owned = Find(unit);
    return owned != nullptr ? owned->player : 0;
}

}  // namespace coop
}  // namespace pce

using namespace pce::coop;

void pce_CoopChoosePartner(std::string* kind) {
    s_Battle = Battle();
    s_Battle.battle = g_BattleWork;
    if (pce::versus::ChoosePartner(kind)) {
        return;
    }
    pce::brothers::Begin(kind);
    s_Battle.firstPartner = g_BattleWork->getPartyId(*kind);
    const u32 flags = g_BattleWork->m_FieldBattleInfo->m_SetData->m_Flags;
    // A battle that allows no other partner keeps Mario's: it is about him. So does a boss's or one of the story, as in Paper Cut.
    if (!HasOwnPartners() || !IsPlaying(1) || GetDungeonMaster() == 1 || *kind == "UNITKIND_NULL" ||
        (flags & (BATTLESET_FLAG_NO_CHANGE_PARTY | BATTLESET_FLAG_AC_MASTER | BATTLESET_FLAG_NO_ESCAPE | BATTLESET_FLAG_LOSS_ALLOWED |
                  BATTLESET_FLAG_PLAYER_NO_ENTRY)) != 0) {
        return;
    }
    const s32 strike = g_BattleWork->m_FieldBattleInfo->m_FirstAttack;
    if (strike == FIRSTATTACK_PARTY_KOURA_ATTACK || strike == FIRSTATTACK_PARTY_BOMB_ATTACK) {
        return;  // Mario's partner struck first and opens the battle
    }
    const s32 companion = GetCompanion(1);
    const s32 mario = g_BattleWork->getPartyId(*kind);
    if (companion != 0 && mario != 0 && companion != mario && !IsLent(companion)) {
        s_Battle.marioPartner = mario;
        *kind = g_BattleWork->getPartyKind(companion);
    }
}

void pce_CoopPartnerEnters(BTLUNIT* unit) {
    WearOwnBadges(unit, 1);  // the partner may go round in the battle, but his badges are player 2's
    if (s_Battle.marioPartner != 0) {
        GiveOwnStats(unit, 1);
    }
}

bool pce_CoopHasOwnStats(const BTLUNIT* unit) { return Find(unit) != nullptr; }

void pce_CoopReviseHpFp(BTLUNIT* unit) {
    pce::brothers::Revise(unit);
    if (const Owned* owned = Find(unit)) {
        const s32 hp = unit->m_Hp;
        SetHighest(unit, GetStats(owned->player), unit->m_MaxHp - unit->m_BaseMaxHp);
        unit->m_Hp = static_cast<s16>(std::min<s32>(hp, unit->m_MaxHp));
        unit->m_Fp = std::min(unit->m_Fp, unit->m_MaxFp);
    }
}

void pce_CoopOwnPartyChanged(BTLUNIT* old, BTLUNIT* next) {
    if (Owned* owned = Find(old)) {
        // The HP and FP are the player's, so they go on with the next partner.
        Dress(next, owned->player, old->m_Hp, old->m_Fp);
        owned->unit = next;
    }
}

const BTLUNIT* pce_CoopShownFp() {
    const BTLUNIT* unit = IsInTurn() ? g_BattleWork->getUnit(g_BattleWork->m_AttackUnitId) : nullptr;
    return Find(unit) != nullptr ? unit : nullptr;
}

void pce_CoopEnemyPoints(const BTLUNIT* enemy) {
    // The enemy's script asks what it is worth as it is beaten. Some ask twice, for the sum and for the picture of it.
    if (enemy == nullptr || enemy->m_Belong != wld::btl::unit::BTL_BELONG_MONSTER || enemy->m_Id < 0 || enemy->m_Id >= UNIT_MAX) {
        return;
    }
    const BTLUNIT*& counted = s_Battle.counted[enemy->m_Id];
    s32& turn = s_Battle.countedTurn[enemy->m_Id];
    if (counted == enemy && turn == g_BattleWork->m_Turn) {
        return;
    }
    counted = enemy;
    turn = g_BattleWork->m_Turn;
    for (Owned& owned : s_Battle.owned) {
        if (owned.unit != nullptr) {
            owned.points += GetPoints(enemy, GetStats(owned.player).level);
        }
    }
}

void pce_CoopBattleEnds(u32 result, s32* fieldPartner) {
    for (Owned& owned : s_Battle.owned) {
        const BTLUNIT* unit = owned.unit;
        if (unit == nullptr) {
            continue;
        }
        const auto* units = g_BattleWork->m_Units;
        if (std::find(units, units + UNIT_MAX, unit) == units + UNIT_MAX) {
            continue;
        }
        Stats stats = GetStats(owned.player);
        stats.hp = std::clamp<s32>(unit->m_Hp, 1, stats.maxHp);
        stats.fp = std::clamp<s32>(unit->m_Fp, 0, stats.maxFp);
        if (result == BATTLERESULT_WIN) {
            GivePoints(owned.player, &stats, owned.points);
        }
        SetStats(owned.player, stats);
    }
    pce::brothers::Finish(result == BATTLERESULT_LOSE);
    if (s_Battle.marioPartner != 0) {
        // Mario's own partner is with him again; a change in the battle was a change of player 2's.
        const s32 last = *fieldPartner;
        if (last > 0 && last < pouch::PARTY_COUNT && last != s_Battle.marioPartner && last != GetCompanion(1)) {
            ChangeCompanion(1, last);
        }
        *fieldPartner = s_Battle.marioPartner;
    } else if (s_Battle.firstPartner != 0 && *fieldPartner != s_Battle.firstPartner &&
               (*fieldPartner == GetCompanion(2) || *fieldPartner == GetCompanion(3))) {
        // The partner went round the players, and it was player 3's or 4's own companion who fought last.
        *fieldPartner = s_Battle.firstPartner;
    }
    s_Battle = Battle();
}
