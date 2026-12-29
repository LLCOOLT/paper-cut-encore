#include "sides.h"

#include <stdio.h>
#include <string.h>

#include <algorithm>
#include <utility>
#include <vector>

#include "adventure_core/core.h"
#include "coop/coop.h"
#include "encore/adventure.h"
#include "encore/versus.h"
#include "hid/manager.h"
#include "wld/btl/ac.h"
#include "wld/btl/battle.h"
#include "wld/btl/constants.h"
#include "wld/btl/seq/constants.h"
#include "wld/btl/seq/steps.h"
#include "wld/btl/seq_command.h"
#include "wld/btl/ui/btl_pad.h"
#include "wld/btl/unit/btlunit.h"
#include "wld/btl/unit/constants.h"
#include "wld/btl/unit/unit_fix_data.h"

namespace wld {
namespace btl {
extern data::ENTRYUNIT g_PartyEntryUnits[PARTY_KEEP_MAX];
}  // namespace btl
}  // namespace wld

namespace pce {
namespace versus {
namespace {

using namespace wld::btl;
using unit::BTLUNIT;

// As Mario and his partner on the left (UnitSetup in mobj.cpp), seen in a mirror.
const f32 LUIGI_X = 100.0f, LUIGI_Z = -5.0f, PARTNER_X = 140.0f, PARTNER_Z = 5.0f;
const s32 NO_PHASE = 0;  // of those who wait: no phase of the game has this number
const int PLAYER_OF[2] = {0, 1};

data::ENTRYUNIT s_LuigiEntry = {"マリオ", unit::BTL_BELONG_PLAYER, seq::UNITMOVEPHASE_PLAYER, math::Vec3(-LUIGI_X, 0.0f, LUIGI_Z)};

/** When each of a side has pressed for a guard. */
struct Guards {
    ACGuardWindow mario = {}, partner = {};
};

struct Fight {
    bool isOn = false;
    bool isComputer = false;
    int acting = SIDE_MARIO;       // whose things are the pouch's, and whose units the game's players
    bool isDefenderSwapped = false;
    Belongings waiting;            // of the side that doesn't act
    std::string partners[2];       // who opens the fight
    s32 heroes[2] = {-1, -1};      // units
    Guards guards;                 // of the side that doesn't act
    bool isOnline = false;
    int ownSide = -1;
    s32 playedTurn = -1;           // the turn in which Luigi's side has had its phase
};
Fight& GetFight() {
    static Fight* fight = new Fight;  // (never destroyed: the battle may outlive the end of the program's statics)
    return *fight;
}
bool s_IsLuigiComing = false;
std::vector<void (*)(int)>& GetListeners() {
    static auto* listeners = new std::vector<void (*)(int)>;
    return *listeners;
}

bool IsBattleOn() { return g_BattleWork != nullptr && g_BattleWork->m_Active; }

/** The unit that the game uses for itself belongs to nobody. */
bool IsHelper(const BTLUNIT* unit) { return unit->m_Kind == "UNITKIND_NPC_SYSTEM"; }

/** Each unit belongs to the other side, and the sides' rules go with them. */
void SwapUnits() {
    for (BTLUNIT* unit : g_BattleWork->m_Units) {
        if (unit != nullptr && !IsHelper(unit) && unit->m_Belong != unit::BTL_BELONG_NEUTRAL) {
            unit->m_Belong = unit->m_Belong == unit::BTL_BELONG_PLAYER ? unit::BTL_BELONG_MONSTER : unit::BTL_BELONG_PLAYER;
        }
    }
    std::swap(g_BattleWork->m_Alliances[unit::BTL_BELONG_PLAYER], g_BattleWork->m_Alliances[unit::BTL_BELONG_MONSTER]);
}

/** What the badges of the pouch do for the battle as a whole; the game works it out once, as the battle begins. */
u32 GetBadgeFlags() {
    static const struct {
        const char* badge;
        u32 flag;
    } FLAGS[] = {
        {"ITEM_BADGE_QUICK_CHANGE", BATTLE_BADGE_QUICK_CHANGE},       {"ITEM_BADGE_HP_MIERU", BATTLE_BADGE_HP_MIERU},
        {"ITEM_BADGE_TIMING_OSHIEERU", BATTLE_BADGE_TIMING_OSHIEERU}, {"ITEM_BADGE_PIKKYORO_R", BATTLE_BADGE_PIKKYORO_R},
        {"ITEM_BADGE_PIKKYORO_B", BATTLE_BADGE_PIKKYORO_B},           {"ITEM_BADGE_PIKKYORO_G", BATTLE_BADGE_PIKKYORO_G},
        {"ITEM_BADGE_PIKKYORO_Y", BATTLE_BADGE_PIKKYORO_Y},           {"ITEM_BADGE_PIKKYORO_P", BATTLE_BADGE_PIKKYORO_P},
    };
    u32 flags = 0;
    for (const std::string& badge : pouch::g_PouchData->equipBadges) {
        for (const auto& entry : FLAGS) {
            flags |= badge == entry.badge ? entry.flag : 0;
        }
    }
    return flags;
}

/** The pouch has the HP and FP of the players on the stage. */
void TellPouch() {
    for (BTLUNIT* unit : {g_BattleWork->getMario(), g_BattleWork->getParty()}) {
        if (unit != nullptr) {
            unit->setParamToPouch();
        }
    }
}

void SetActingSide(int side) {
    Fight& fight = GetFight();
    if (!fight.isOn || fight.acting == side) {
        return;
    }
    TellPouch();
    SwapUnits();
    Swap(&fight.waiting, pouch::g_PouchData);
    fight.acting = side;
    for (BTLUNIT* unit : g_BattleWork->m_Units) {
        if (unit == nullptr || IsHelper(unit) || unit->m_Belong == unit::BTL_BELONG_NEUTRAL) {
            continue;
        }
        const bool isActing = unit->m_Belong == unit::BTL_BELONG_PLAYER;
        unit->m_MovePhase = isActing ? seq::UNITMOVEPHASE_PLAYER : NO_PHASE;
    }
    TellPouch();
    g_BattleWork->m_BadgeEquippedFlags = GetBadgeFlags();
    ::ui::hud::StatusHpDefault();
    fight.guards = Guards();
    for (const auto listener : GetListeners()) {
        listener(side);
    }
    fprintf(stderr, "[versus] turn %d: side %d acts\n", g_BattleWork->m_Turn, side + 1);
}

BTLUNIT* Find(int side, s32 kind) {
    const Fight& fight = GetFight();
    if (!fight.isOn || !IsBattleOn()) {
        return nullptr;
    }
    for (BTLUNIT* unit : g_BattleWork->m_Units) {
        if (unit != nullptr && unit->m_KindId == kind && GetSideOf(unit) == side && (unit->m_UnitFlags & unit::UNITFLAG_NoPartyCharactor) == 0) {
            return unit;
        }
    }
    return nullptr;
}

/** The guard times that the game keeps change places with ours, while the game looks at the side that doesn't act. */
void SwapGuards() {
    ACWork* const ac = g_BattleWork->m_AC;
    std::swap(*reinterpret_cast<ACGuardWindow*>(&ac->m_MarioGuardTime), GetFight().guards.mario);
    std::swap(*reinterpret_cast<ACGuardWindow*>(&ac->m_PartyGuardTime), GetFight().guards.partner);
}

}  // namespace

void Prepare(const Belongings& luigi, const char* marioPartner, const char* luigiPartner, bool isComputer) {
    Fight& fight = GetFight();
    fight = Fight();
    fight.isOn = true;
    fight.isComputer = isComputer;
    fight.waiting = luigi;
    fight.partners[SIDE_MARIO] = marioPartner;
    fight.partners[SIDE_LUIGI] = luigiPartner;
}

void Finish() {
    Fight& fight = GetFight();
    if (fight.isOn && fight.acting != SIDE_MARIO) {
        if (IsBattleOn()) {
            SetActingSide(SIDE_MARIO);
        } else {
            Swap(&fight.waiting, pouch::g_PouchData);
        }
    }
    fight = Fight();
}

bool HasSides() { return GetFight().isOn; }

int GetActingSide() { return GetFight().acting; }

int GetSideOf(const BTLUNIT* unit) {
    const Fight& fight = GetFight();
    if (!fight.isOn || unit == nullptr || IsHelper(unit) || unit->m_Belong == unit::BTL_BELONG_NEUTRAL) {
        return -1;
    }
    const bool isPlayers = (unit->m_Belong == unit::BTL_BELONG_PLAYER) != fight.isDefenderSwapped;
    return isPlayers ? fight.acting : 1 - fight.acting;
}

BTLUNIT* GetHero(int side) { return Find(side, UNITKIND_MARIO); }
BTLUNIT* GetPartner(int side) { return Find(side, UNITKIND_PARTY); }

bool IsLuigi(const BTLUNIT* unit) { return unit != nullptr && unit->m_KindId == UNITKIND_MARIO && GetSideOf(unit) == SIDE_LUIGI; }

bool IsLuigiComing() { return s_IsLuigiComing; }

bool IsComputers(int side) { return side == SIDE_LUIGI && GetFight().isOn && GetFight().isComputer; }

s32 GetStarPower(int side, s32* most) {
    const Fight& fight = GetFight();
    const bool isPouch = side == fight.acting;
    if (most != nullptr) {
        *most = isPouch ? pouch::g_PouchData->maxAp : fight.waiting.maxAp;
    }
    return isPouch ? pouch::g_PouchData->ap : fight.waiting.ap;
}

void AddStarPower(int side, s32 gain) {
    s32 most = 0;
    const s32 power = std::clamp<s32>(GetStarPower(side, &most) + gain, 0, most);
    (side == GetFight().acting ? pouch::g_PouchData->ap : GetFight().waiting.ap) = static_cast<s16>(power);
}

bool ChoosePartner(std::string* kind) {
    if (!HasSides()) {
        return false;
    }
    *kind = GetFight().partners[SIDE_MARIO];
    return true;
}

void Enter() {
    Fight& fight = GetFight();
    if (!fight.isOn) {
        return;
    }
    // Luigi's side has lost when he is down, as Mario's when Mario is; and nobody runs away.
    g_BattleWork->m_Alliances[unit::BTL_BELONG_MONSTER].m_LossCondition = BATTLE_LOSS_LEADERS;
    g_BattleWork->m_FieldBattleInfo->m_SetData->m_Flags |= BATTLESET_FLAG_NO_ESCAPE;
    SetActingSide(SIDE_LUIGI);
    s_IsLuigiComing = true;
    BTLUNIT* const luigi = unit::BattleUnitEntry(&s_LuigiEntry);
    s_IsLuigiComing = false;
    luigi->equipItems(unit::EQUIP_CLEAR | unit::EQUIP_MARIO, nullptr, false);
    luigi->setParamFromPouch();
    const std::string& kind = fight.partners[SIDE_LUIGI];
    if (kind != "UNITKIND_NULL") {
        BTLUNIT* const partner = unit::BattleUnitEntry(&g_PartyEntryUnits[TransPartyId(kind)]);
        partner->m_HomePosition.set_x(PARTNER_X);
        partner->m_HomePosition.set_z(PARTNER_Z);
        partner->m_Position._v = partner->m_HomePosition._v;
        partner->equipItems(unit::EQUIP_CLEAR | unit::EQUIP_PARTY, nullptr, false);
        partner->setParamFromPouch();
    }
    fprintf(stderr, "[versus] Luigi is unit %d: level %d, HP %d/%d, FP %d/%d, with %s\n", luigi->m_Id, pouch::g_PouchData->level, luigi->m_Hp,
            luigi->m_MaxHp, luigi->m_Fp, luigi->m_MaxFp, kind.c_str());
    SetActingSide(SIDE_MARIO);
    const BTLUNIT* const mario = g_BattleWork->getMario();
    fprintf(stderr, "[versus] Mario is unit %d: level %d, HP %d/%d, FP %d/%d, with %s\n", mario->m_Id, pouch::g_PouchData->level, mario->m_Hp,
            mario->m_MaxHp, mario->m_Fp, mario->m_MaxFp, fight.partners[SIDE_MARIO].c_str());
}

data::ENTRYUNIT* Mirror(data::ENTRYUNIT* entry, data::ENTRYUNIT* own) {
    if (!HasSides() || GetActingSide() != SIDE_LUIGI || entry->m_Alliance != unit::BTL_BELONG_PLAYER) {
        return entry;
    }
    if (entry != own) {
        memcpy(static_cast<void*>(own), entry, sizeof(data::ENTRYUNIT));
    }
    own->m_Position.set_x(-entry->m_Position.get_x());
    return own;
}

bool BeginDefence(const BTLUNIT* target) {
    Fight& fight = GetFight();
    if (!fight.isOn || fight.isDefenderSwapped || target == nullptr || target->m_Belong != unit::BTL_BELONG_MONSTER || !IsBattleOn()) {
        return false;
    }
    fight.isDefenderSwapped = true;
    SwapUnits();
    SwapGuards();
    return true;
}

void EndDefence() {
    SwapGuards();
    SwapUnits();
    GetFight().isDefenderSwapped = false;
}

void Guard(ACWork* ac) {
    const int side = 1 - GetActingSide();
    if (!HasSides() || g_BattleWork->m_SeqStage != BATTLE_STAGE_TURN || !IsHere(side)) {
        return;
    }
    // While the other side attacks. In its menus a press isn't a guard.
    const bool isAttack = g_BattleWork->m_Phase == seq::BTLSEQ_PHASE_PLAYER && g_BattleWork->m_SeqMove == BTLSEQ_MOVE_ACT &&
                          g_BattleWork->m_SeqAct > BTLSEQ_ACT_COMMAND_INPUT;
    BTLUNIT* const hero = GetHero(side);
    if (hero == nullptr) {
        return;
    }
    const hid::BasePad& pad = side == SIDE_LUIGI && !IsOnline() ? coop::GetPlayerPad(PLAYER_OF[SIDE_LUIGI]) : hid::g_Manager->m_Pads.m_JoyPad;
    u32& trigger = g_BtlPads[0].m_Trigger[0];
    const u32 keptTrigger = trigger, keptFlags = g_BattleWork->m_BattleFlags;
    trigger &= ~(BTLPAD_A | BTLPAD_B);
    trigger |= (pad.m_Trigger & hid::PAD_A) != 0 ? BTLPAD_A : 0;
    trigger |= (pad.m_Trigger & hid::PAD_B) != 0 ? BTLPAD_B : 0;
    if (isAttack) {
        g_BattleWork->m_BattleFlags |= BATTLE_FLAG_GUARD;
    } else {
        g_BattleWork->m_BattleFlags &= ~BATTLE_FLAG_GUARD;
    }
    if (BeginDefence(hero)) {
        BattleActionCommandGuardMain(ac);
        EndDefence();
    }
    g_BattleWork->m_BattleFlags = (g_BattleWork->m_BattleFlags & ~BATTLE_FLAG_GUARD) | (keptFlags & BATTLE_FLAG_GUARD);
    trigger = keptTrigger;
}

void EndBattle(int winner) {
    if (!HasSides() || !IsBattleOn() || g_BattleWork->m_SeqStage != BATTLE_STAGE_TURN) {
        return;
    }
    SetActingSide(SIDE_MARIO);
    g_BattleWork->m_Alliances[unit::BTL_BELONG_MONSTER].m_Defeated = winner == SIDE_MARIO;
    g_BattleWork->m_Alliances[unit::BTL_BELONG_PLAYER].m_Defeated = winner != SIDE_MARIO;
    // As when a countdown runs out in an act (CommandWork::seqAct).
    g_BattleWork->m_SeqStage = BATTLE_STAGE_END;
    g_BattleWork->m_SeqEnd = BTLSEQ_END_START;
}

void SetOnline(int side) {
    GetFight().isOnline = true;
    GetFight().ownSide = side;
}

bool IsOnline() { return GetFight().isOn && GetFight().isOnline; }

bool IsHere(int side) { return IsOnline() ? GetFight().ownSide == side : !IsComputers(side); }

void OnTurn(void (*run)(int side)) { GetListeners().push_back(run); }

}  // namespace versus
}  // namespace pce

using namespace pce::versus;

bool pce_VersusHasNoFoes() { return HasSides(); }

void pce_VersusFrame() {
    if (!HasSides() || !IsBattleOn()) {
        return;
    }
    BattleWork* const battle = g_BattleWork;
    if (battle->m_SeqStage != BATTLE_STAGE_TURN) {
        SetActingSide(SIDE_MARIO);
        return;
    }
    // The player's phase of Mario's side is over: before the enemies would have theirs the game has another one, for Luigi's.
    if (battle->m_Phase == seq::BTLSEQ_PHASE_MAPOBJ_MONSTER_BEFORE && battle->m_SeqMove == BTLSEQ_MOVE_START) {
        Fight& fight = GetFight();
        if (fight.acting == SIDE_MARIO && fight.playedTurn != battle->m_Turn) {
            fight.playedTurn = battle->m_Turn;
            SetActingSide(SIDE_LUIGI);
            battle->m_Phase = seq::BTLSEQ_PHASE_MAPOBJ_PLAYER_BEFORE;
        } else {
            SetActingSide(SIDE_MARIO);
        }
    }
}
