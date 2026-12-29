// Four fighters: players 3 and 4 fight with a partner of their own beside Mario's (docs/PLAYERS.md).
//
// The game knows one partner. It looks for him by his kind and leaves out units with UNITFLAG_NoPartyCharactor, which it
// gives to a partner who is on his way out. So all partners on the stage but one carry that flag, and the one without it
// is whom the moment is about: the one whose turn it is, or the one an attack comes down on. The rest of the time that is
// Mario's own.

#include <stdio.h>
#include <string.h>

#include <algorithm>

#include "brothers/brothers.h"
#include "coop.h"
#include "encore/adventure.h"
#include "encore/coop.h"
#include "paper_cut/online_rows.h"
#include "paper_cut/online_versus.h"
#include "pce/testing.h"
#include "port/raid.h"
#include "pouch/pouch.h"
#include "versus/sides.h"
#include "wld/btl/ac.h"
#include "wld/btl/battle.h"
#include "wld/btl/constants.h"
#include "wld/btl/unit/unit_fix_data.h"
#include "wld/btl/seq/steps.h"
#include "wld/btl/unit/btlunit.h"
#include "wld/btl/unit/constants.h"

namespace wld {
namespace btl {
extern data::ENTRYUNIT g_PartyEntryUnits[PARTY_KEEP_MAX];
}  // namespace btl
}  // namespace wld

namespace pce {
namespace coop {
namespace {

using namespace wld::btl;
using unit::BTLUNIT;

const paper_cut::Row s_FourFighters("four_fighters", 1);  // Multiplayer > Four fighters

const int FIGHTERS_MAX = 2;
const s32 ENEMY_HP_PERCENT = 35;  // more for each fighter, as in the GameCube version
const f32 SHUT = 1000.0f;

// Behind Mario (x -100, z -5) and his partner (x -140, z 5), with room between them; when no partner is out, the first has
// his place. The GameCube version's places: this version's stage has the same measures for those two.
const f32 PLACES[FIGHTERS_MAX][2] = {{-118.0f, -40.0f}, {-158.0f, -40.0f}};
const f32 PLACES_ALONE[FIGHTERS_MAX][2] = {{-140.0f, 5.0f}, {-118.0f, -40.0f}};

const struct {
    s32 id;
    const char* kind;
} KINDS[] = {
    {pouch::PARTY_CHRISTINE, "UNITKIND_PARTY_CHRISTINE"}, {pouch::PARTY_NOKOTARO, "UNITKIND_PARTY_NOKOTAROU"},
    {pouch::PARTY_YOSHI, "UNITKIND_PARTY_YOSHI"},         {pouch::PARTY_CLOUD, "UNITKIND_PARTY_CLAUDA"},
    {pouch::PARTY_VIVIAN, "UNITKIND_PARTY_VIVIAN"},       {pouch::PARTY_BARREL, "UNITKIND_PARTY_BARREL"},
    {pouch::PARTY_CHUCHULINA, "UNITKIND_PARTY_CHUCHURINA"},
};

struct Fighter {
    BTLUNIT* unit = nullptr;
    s32 unitId = -1;
    int player = 0;
    s32 party = 0;             // pouch::PARTY_*
    ACGuardWindow guard = {};  // when it pressed for a guard
};

struct Fight {
    Fighter fighters[FIGHTERS_MAX];
    int count = 0;
    s32 ownId = -1;  // Mario's own partner while a fighter is in his place
    bool isHandedBack = false;  // the partners in the pouch have the HP that the fighters had left
};
Fight s_Fight;

const char* GetKind(s32 party) {
    for (const auto& entry : KINDS) {
        if (entry.id == party) {
            return entry.kind;
        }
    }
    return nullptr;
}

/** The fighter that `unit` is, or null. */
Fighter* Find(const BTLUNIT* unit) {
    if (unit != nullptr && g_BattleWork != nullptr) {
        for (int i = 0; i < s_Fight.count; i++) {
            Fighter& fighter = s_Fight.fighters[i];
            if (fighter.unit == unit && g_BattleWork->m_Units[fighter.unitId] == unit) {
                return &fighter;
            }
        }
    }
    return nullptr;
}

/** Puts `fighter` in the place of Mario's partner; null: he is the partner himself. */
void SetPartner(const Fighter* fighter) {
    if (s_Fight.count == 0) {
        return;
    }
    if (fighter != nullptr && s_Fight.ownId < 0) {
        BTLUNIT* own = g_BattleWork->getParty();
        if (own != nullptr && Find(own) == nullptr) {
            own->m_UnitFlags |= unit::UNITFLAG_NoPartyCharactor;
            s_Fight.ownId = own->m_Id;
        }
    }
    for (int i = 0; i < s_Fight.count; i++) {
        Fighter& other = s_Fight.fighters[i];
        if (Find(other.unit) == nullptr) {
            continue;
        }
        if (&other == fighter) {
            other.unit->m_UnitFlags &= ~unit::UNITFLAG_NoPartyCharactor;
        } else {
            other.unit->m_UnitFlags |= unit::UNITFLAG_NoPartyCharactor;
        }
    }
    if (fighter == nullptr && s_Fight.ownId >= 0) {
        if (BTLUNIT* own = g_BattleWork->m_Units[s_Fight.ownId]) {
            own->m_UnitFlags &= ~unit::UNITFLAG_NoPartyCharactor;
        }
        s_Fight.ownId = -1;
    }
}

const Fighter* GetPartner() {
    for (int i = 0; i < s_Fight.count; i++) {
        const Fighter& fighter = s_Fight.fighters[i];
        if (Find(fighter.unit) != nullptr && (fighter.unit->m_UnitFlags & unit::UNITFLAG_NoPartyCharactor) == 0) {
            return &fighter;
        }
    }
    return nullptr;
}

ACGuardWindow* GetPartnerGuard(ACWork* ac) { return reinterpret_cast<ACGuardWindow*>(&ac->m_PartyGuardTime); }

/** Whom player 3 or 4 fights with: the companion of the field, else the next partner nobody has. */
s32 ChooseFighter(int player, s32 out) {
    const auto isFree = [out](s32 id) {
        const pouch::PouchParty& party = pouch::g_PouchData->party[id];
        const auto has = [id](const Fighter& fighter) { return fighter.party == id; };
        return id != out && party.joined && !party.away && pce_MayPartnerFight(id) && (party.hp > 0 || HasOwnPartners()) &&
               std::none_of(s_Fight.fighters, s_Fight.fighters + s_Fight.count, has);
    };
    const s32 companion = GetCompanion(player);
    if (companion != 0 && isFree(companion)) {
        return companion;
    }
    for (const auto& entry : KINDS) {
        if (isFree(entry.id) && !IsCompanion(entry.id)) {
            return entry.id;
        }
    }
    return 0;
}

// Story fights and lessons whose scripts name the party, or teach it: the same ones as in the GameCube version.
const char* const SCRIPTED[] = {
    "KANBU1", "LECTURE_", "RAMPELL", "FAKER_", "BLACK_PEACH", "SHADOW_QUEEN", "SHADOW_HAND_",
};

/** Why this battle lets no more partners in, or null when it does. */
const char* GetRefusal(const BattleSetData* set) {
    if ((set->m_Flags & (BATTLESET_FLAG_NO_CHANGE_PARTY | BATTLESET_FLAG_AC_MASTER | BATTLESET_FLAG_PLAYER_NO_ENTRY | BATTLESET_FLAG_LOSS_ALLOWED)) != 0) {
        return "a story battle keeps the party as it is";
    }
    for (s32 i = 0; set->m_Group != nullptr && i < set->m_Group->m_UnitNum; i++) {
        const auto* const entry = reinterpret_cast<const data::ENTRYUNIT*>(set->m_Group->m_Units) + i;
        const data::UNITFIXDATA* const fixed = entry->m_Name != nullptr ? data::g_UnitFixDataTable.Find(entry->m_Name) : nullptr;
        const char* const param = fixed != nullptr && fixed->m_BasicParam != nullptr ? fixed->m_BasicParam : "";
        for (const char* name : SCRIPTED) {
            if (strncmp(param, "ENEMY_", 6) == 0 && strncmp(param + 6, name, strlen(name)) == 0) {
                return "a scripted boss or a lesson";
            }
        }
    }
    return nullptr;
}

}  // namespace

bool IsFighter(const BTLUNIT* unit) { return Find(unit) != nullptr; }

bool IsWaitingPartner(const BTLUNIT* unit) {
    return s_Fight.count > 0 && s_Fight.ownId >= 0 && g_BattleWork != nullptr && unit != nullptr && g_BattleWork->m_Units[s_Fight.ownId] == unit;
}

int GetFighterPlayer(const BTLUNIT* unit) {
    const Fighter* fighter = Find(unit);
    return fighter != nullptr && IsPlaying(fighter->player) ? fighter->player : 0;
}

bool HasFighter(int player) {
    for (int i = 0; i < s_Fight.count; i++) {
        if (s_Fight.fighters[i].player == player && Find(s_Fight.fighters[i].unit) != nullptr) {
            return true;
        }
    }
    return false;
}

void UpdateFighters() {
    if (s_Fight.count == 0 || g_BattleWork == nullptr || !g_BattleWork->m_Active || g_BattleWork->m_SeqStage != BATTLE_STAGE_END) {
        return;
    }
    // The end of the battle is Mario's and his own partner's; what the fighters have left goes back to the partners.
    SetPartner(nullptr);
    if (s_Fight.isHandedBack) {
        return;  // once only: a new level heals all partners in the pouch after this
    }
    s_Fight.isHandedBack = true;
    for (int i = 0; i < s_Fight.count; i++) {
        const Fighter& fighter = s_Fight.fighters[i];
        if (GetCompanion(fighter.player) != 0 && GetCompanion(fighter.player) != fighter.party && Find(fighter.unit) != nullptr) {
            ChangeCompanion(fighter.player, fighter.party);  // (changed in the battle: the player walks this one from now on)
        }
        if (Find(fighter.unit) != nullptr && GetOwnPlayer(fighter.unit) == 0) {
            pouch::PouchParty& party = pouch::g_PouchData->party[fighter.party];
            party.hp = static_cast<s16>(std::min<s32>(std::max(fighter.unit->m_Hp, 1), party.maxHp));
        }
    }
}

}  // namespace coop
}  // namespace pce

using namespace pce::coop;

void pce_CoopEnterFighters() {
    s_Fight = Fight();
    pce::versus::Enter();
    pce::brothers::Enter();
    if (s_FourFighters == 0 || pce::paper_cut::IsVersusOn()) {
        return;
    }
    if (const char* const refusal = GetRefusal(g_BattleWork->m_FieldBattleInfo->m_SetData)) {
        fprintf(stderr, "[coop] no more fighters here: %s\n", refusal);
        return;
    }
    BTLUNIT* own = g_BattleWork->getParty();
    const s32 out = own != nullptr ? g_BattleWork->getPartyId(own->m_Kind) : 0;
    // (in Brothers mode player 3 has the partner himself)
    for (int player = std::max(2, GetFirstCompanionPlayer()); player < PLAYER_COUNT; player++) {
        const s32 party = IsPlaying(player) && player != GetDungeonMaster() ? ChooseFighter(player, out) : 0;
        const char* kind = GetKind(party);
        BTLUNIT* unit = kind != nullptr ? unit::BattleUnitEntry(&g_PartyEntryUnits[TransPartyId(kind)]) : nullptr;
        if (unit == nullptr) {
            continue;
        }
        const f32* place = own != nullptr || pce::brothers::GetLuigi() != nullptr ? PLACES[s_Fight.count] : PLACES_ALONE[s_Fight.count];
        unit->m_HomePosition.set_x(place[0]);
        unit->m_HomePosition.set_z(place[1]);
        unit->m_Position._v = unit->m_HomePosition._v;
        unit->equipItems(unit::EQUIP_CLEAR | unit::EQUIP_PARTY, nullptr, false);
        unit->setParamFromPouch();
        WearOwnBadges(unit, player);
        GiveOwnStats(unit, player);
        unit->m_UnitFlags |= unit::UNITFLAG_NoPartyCharactor;
        Fighter& fighter = s_Fight.fighters[s_Fight.count++];
        fighter.unit = unit;
        fighter.unitId = unit->m_Id;
        fighter.player = player;
        fighter.party = party;
        fprintf(stderr, "[coop] player %d fights as %s, unit %d\n", player + 1, kind, unit->m_Id);
    }
}

void pce_CoopFightersReady() {
    if (portRaidActive() != 0 || pce::paper_cut::IsVersusOn()) {
        return;  // a raid counts its fighters itself, and in a versus fight both sides are players
    }
    for (BTLUNIT* unit : g_BattleWork->m_Units) {
        if (s_Fight.count > 0 && unit != nullptr && unit->m_Belong == unit::BTL_BELONG_MONSTER && unit->m_KindId == UNITKIND_ENEMY &&
            (unit->m_Attribute & unit::UNITATTR_HPInfinity) == 0) {
            unit->m_BaseMaxHp += unit->m_BaseMaxHp * ENEMY_HP_PERCENT * s_Fight.count / 100;
            unit->m_MaxHp += unit->m_MaxHp * ENEMY_HP_PERCENT * s_Fight.count / 100;
            unit->setHp(static_cast<s16>(unit->m_MaxHp));
        }
    }
}

void pce_CoopUnitMoves(BTLUNIT* unit) {
    SetPartner(Find(unit));
    pce::brothers::UnitMoves(unit);
}

s32 pce_CoopPartner(const BTLUNIT* unit, s32 found) {
    if (unit->m_Belong != unit::BTL_BELONG_PLAYER || (s_Fight.count == 0 && pce::brothers::GetLuigi() == nullptr)) {
        return found;
    }
    // (the brother who isn't acting is of a partner's kind as well, and was taken off the stage when the other changed the partner)
    const BTLUNIT* const party = g_BattleWork->getParty();
    const s32 id = party != nullptr ? party->m_Id : -1;
    if (id != found && pce::testing::IsOn()) {
        fprintf(stderr, "[coop] a script asks for the partner: unit %d, not the first of that kind, %d\n", id, found);
    }
    return id;
}

bool pce_CoopIsOnStage(const char* kind) {
    if (s_Fight.count > 0) {
        for (const BTLUNIT* unit : g_BattleWork->m_Units) {
            if (unit != nullptr && unit->m_Belong == unit::BTL_BELONG_PLAYER && unit->m_KindId == UNITKIND_PARTY &&
                unit->m_Kind == kind) {
                return true;
            }
        }
    }
    return false;
}

void pce_CoopOwnPartyChanged(BTLUNIT* old, BTLUNIT* next);  // own_partners.cpp

void pce_CoopPartyChanged(BTLUNIT* old, BTLUNIT* next) {
    Fighter* fighter = Find(old);
    WearOwnBadges(next, fighter != nullptr ? fighter->player : 1);
    pce_CoopOwnPartyChanged(old, next);
    if (fighter != nullptr) {
        // He leaves with the flag of a partner on his way out, which the game has given him.
        fighter->unit = next;
        fighter->unitId = next->m_Id;
        fighter->party = g_BattleWork->getPartyId(next->m_Kind);
        fighter->guard = ACGuardWindow();
    }
}

bool pce_CoopFighterActs() {
    return pce::brothers::IsLuigiActive() || (s_Fight.count > 0 && Find(g_BattleWork->getUnit(g_BattleWork->m_AttackUnitId)) != nullptr);
}

pce_CoopTarget::pce_CoopTarget(BTLUNIT* target) : m_IsOtherSide(pce::versus::BeginDefence(target)), m_Fighter(Find(target)), m_Before(nullptr), m_Brother(nullptr) {
    pce::brothers::Swap(target, &m_Brother);
    if (m_Fighter == nullptr) {
        return;
    }
    Fighter* fighter = static_cast<Fighter*>(m_Fighter);
    m_Before = GetPartner();
    SetPartner(fighter);
    std::swap(*GetPartnerGuard(g_BattleWork->m_AC), fighter->guard);
}

pce_CoopTarget::~pce_CoopTarget() {
    if (m_Brother != nullptr) {
        pce::brothers::SwapBack(m_Brother);
    }
    if (m_Fighter != nullptr) {
        std::swap(*GetPartnerGuard(g_BattleWork->m_AC), static_cast<Fighter*>(m_Fighter)->guard);
        SetPartner(static_cast<const Fighter*>(m_Before));
    }
    if (m_IsOtherSide) {
        pce::versus::EndDefence();
    }
}

void pce_CoopGuardFighters(ACWork* ac) {
    pce::versus::Guard(ac);
    pce::brothers::Guard(ac);
    if (s_Fight.count == 0 || g_BattleWork->getMario() == nullptr) {
        return;
    }
    // The game's own guards once more for each fighter, with Mario's kept shut so that nothing of him counts twice.
    ACGuardWindow* mario = reinterpret_cast<ACGuardWindow*>(&ac->m_MarioGuardTime);
    const ACGuardWindow kept = *mario;
    for (int i = 0; i < s_Fight.count; i++) {
        if (Find(s_Fight.fighters[i].unit) == nullptr) {
            continue;
        }
        *mario = ACGuardWindow();
        mario->m_GuardMashTime = SHUT;
        pce_CoopTarget scope(s_Fight.fighters[i].unit);
        BattleActionCommandGuardMain(ac);
    }
    *mario = kept;
}
