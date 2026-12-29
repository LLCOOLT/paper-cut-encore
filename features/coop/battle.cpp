// The players 2 to 4 in battle: whose turn it is, the helpers of Buddy mode, the team bonus and the crowd (docs/PLAYERS.md).

#include <stdio.h>
#include <string.h>

#include <algorithm>

#include "brothers/brothers.h"
#include "coop.h"
#include "encore/coop.h"
#include "encore/features.h"
#include "encore/pilot_battle.h"
#include "encore/adventure.h"
#include "lent.h"
#include "hid/manager.h"
#include "paper_cut/online_rows.h"
#include "online/online.h"
#include "port/tr.h"
#include "pouch/pouch.h"
#include "versus/sides.h"
#include "wld/btl/ac.h"
#include "wld/btl/audience.h"
#include "wld/btl/battle.h"
#include "wld/btl/command.h"
#include "wld/btl/constants.h"
#include "wld/btl/seq/constants.h"
#include "wld/btl/seq/steps.h"
#include "wld/btl/ui/btl_pad.h"
#include "wld/btl/ui/ui.h"
#include "wld/btl/unit/btlunit.h"
#include "wld/btl/unit/constants.h"

extern "C" void portAchievementCounterAdd(const char* key, int n);  // port/achievements.h, whose BattleWork is the GameCube's

extern "C" void portCoopNoticeBattle(const char* text, int made);

namespace pce {
namespace coop {
namespace {

using namespace wld::btl;
using unit::BTLUNIT;

// Rows of Multiplayer > Co-op and > Brothers and teams
const paper_cut::Row s_BuddyMode("buddy_mode", 0);              // off, player 2, players 2 to 4
const paper_cut::Row s_TeamBonus("team_bonus", 0);
const paper_cut::Row s_AudiencePlayers("audience_players", 0);  // auto, always, off

const s32 TEAM_BONUS = 25;            // a quarter of a star of Star Power
const f32 TEAM_BONUS_FRAMES = 60.0f;  // the message stays
const int MESSAGE_WINDOW = 7;         // one of the message windows without a value in the text
const int CHEER_FRAMES = 40;          // between two cheers of a player
const int THROWS_IN_BATTLE = 3;
const s32 MUSHROOM_HP = 5, SYRUP_FP = 5;

bool IsPartner(const BTLUNIT* unit) {
    return unit != nullptr && unit->m_Belong == unit::BTL_BELONG_PLAYER && unit->m_KindId == UNITKIND_PARTY &&
           ((unit->m_UnitFlags & unit::UNITFLAG_NoPartyCharactor) == 0 || IsWaitingPartner(unit));
}

/** Whether Buddy mode makes a helper of the player who has `unit`. */
bool IsHelper(const BTLUNIT* unit) {
    const s32 mode = s_BuddyMode;
    const int player = mode != 0 ? GetPlayerOf(unit) : 0;
    return player > 0 && (mode == 2 || player == 1);
}

/** The players who landed or missed an action command in this turn, a bit for each. */
struct Team {
    const BattleWork* battle = nullptr;
    s32 turn = -1;
    u32 acted = 0, missed = 0;
    bool isGiven = false;
};
Team s_Team;

/** Shows a short message of the features' texts in the battle. */
void Announce(const char* label) {
    ::wld::btl::ui::Manager* manager = g_BattleWork->m_UIManager;
    ::wld::btl::ui::UIMessage* messages = manager->getUI<::wld::btl::ui::UIMessage>();
    if (messages->m_Explains[MESSAGE_WINDOW].m_State != ::wld::btl::ui::UIMessage::EXPLAIN_STATE_CLOSED) {
        return;
    }
    ::wld::btl::ui::Manager::Work& work = manager->m_Works[MESSAGE_WINDOW];
    work.m_Id = 0;
    for (auto& value : work.m_Values) {
        value.m_Type = unit::UNITWORK_INT;
        value.m_Value = 0;
    }
    memset(work.m_Text, 0, sizeof(work.m_Text));
    strncpy(work.m_Text, label, sizeof(work.m_Text) - 1);
    work.m_Place.m_Window = MESSAGE_WINDOW;
    work.m_Frames = TEAM_BONUS_FRAMES;
    work.m_Delay = 0.0f;
    messages->announce();
}

/** What each player has done in the crowd of this battle. */
struct Crowd {
    const BattleWork* battle = nullptr;
    int waitFrames[PLAYER_COUNT] = {};
    int throws[PLAYER_COUNT] = {};
    s32 lastTurn[PLAYER_COUNT] = {-1, -1, -1, -1};
    u32 aims[PLAYER_COUNT] = {};         // the button held to throw, PAD_L or PAD_R
    s32 targets[PLAYER_COUNT] = {};      // whom it would hit
};
Crowd s_Crowd;

int s_EnemiesPlayer = 0;  // lent by a mode

/** Whether `player` has nobody to play in this turn and may sit in the crowd. */
bool IsInCrowd(int player) {
    const s32 mode = s_AudiencePlayers;
    if ((versus::HasSides() && player == 1) || mode == 2 || (mode == 0 && GetPlayerCount() < 3) || !IsPlaying(player) || player == GetDungeonMaster() ||
        HasFighter(player) || (player == 1 && brothers::GetLuigi() != nullptr)) {
        return false;
    }
    for (const BTLUNIT* unit : g_BattleWork->m_Units) {
        if (IsPartner(unit) && !IsFighter(unit)) {
            return GetPlayerOf(unit) != player;
        }
    }
    return true;
}

/** Whether something can be thrown at `unit`: a gift that would do him good, or a rock that he would survive. */
bool IsTarget(const BTLUNIT* unit, bool isRock) {
    if (unit == nullptr || unit->m_Hp <= 0) {
        return false;
    }
    if (isRock) {
        return unit->m_Belong == unit::BTL_BELONG_MONSTER && unit->m_Hp > 1 &&
               (unit->m_Attribute & (unit::UNITATTR_HPInfinity | unit::UNITATTR_Trans | unit::UNITATTR_Hide)) == 0;
    }
    if (unit->m_Belong != unit::BTL_BELONG_PLAYER || (unit != g_BattleWork->getMario() && !IsPartner(unit))) {
        return false;
    }
    const BTLUNIT* const mario = g_BattleWork->getMario();
    return unit->m_Hp < unit->m_MaxHp || (mario != nullptr && mario->m_Fp < mario->m_MaxFp);
}

/** Whom a throw is meant for at first: who has lost the larger share of his HP, or the first enemy. -1: nobody. */
s32 GetFirstTarget(bool isRock) {
    s32 best = -1;
    for (s32 id = 0; id < UNIT_MAX; id++) {
        const BTLUNIT* const unit = g_BattleWork->m_Units[id];
        if (!IsTarget(unit, isRock)) {
            continue;
        }
        const BTLUNIT* const other = best >= 0 ? g_BattleWork->m_Units[best] : nullptr;
        if (other == nullptr || (!isRock && unit->m_Hp * other->m_MaxHp < other->m_Hp * unit->m_MaxHp)) {
            best = id;
        }
    }
    return best;
}

/** A Mushroom, or Honey Syrup for one who has all his HP; a rock: 1 damage. */
bool Throw(s32 target, bool isRock) {
    BTLUNIT* const unit = target >= 0 && target < UNIT_MAX ? g_BattleWork->m_Units[target] : nullptr;
    if (!IsTarget(unit, isRock)) {
        return false;
    }
    if (isRock) {
        BattleDamageDirect(unit::BTLID_SYSTEM, unit, nullptr, 1, 0, 0, BTL_CODE_DMG_NORMAL, 0, 0, 0, false,
                           unit::BTLID_SYSTEM, 0);
        return true;
    }
    if (unit->m_Hp < unit->m_MaxHp) {
        unit->recoverHp(MUSHROOM_HP);
    } else {
        BTLUNIT* const mario = g_BattleWork->getMario();
        mario->m_Fp = static_cast<decltype(mario->m_Fp)>(std::min<s32>(mario->m_Fp + SYRUP_FP, mario->m_MaxFp));
    }
    unit->playSe("SE_EFF_Heart_Damage", 0.0f, 1.0f, 0.0f);
    return true;
}

/** Holding L or R aims, a stick to the side chooses another one, letting go throws and ZL or ZR puts it away. */
void UpdateThrow(int player) {
    const hid::BasePad& pad = GetPlayerPad(player);
    u32& aim = s_Crowd.aims[player];
    s32& target = s_Crowd.targets[player];
    const bool mayThrow = s_Crowd.throws[player] < THROWS_IN_BATTLE && s_Crowd.lastTurn[player] != g_BattleWork->m_Turn &&
                          IsChoosingCommand();
    if (aim == 0) {
        const u32 pressed = pad.m_Trigger & (hid::PAD_L | hid::PAD_R);
        if (pressed != 0 && mayThrow) {
            aim = (pressed & hid::PAD_L) != 0 ? hid::PAD_L : hid::PAD_R;
            target = GetFirstTarget(aim == hid::PAD_R);
            aim = target >= 0 ? aim : 0;
        }
        return;
    }
    const bool isRock = aim == hid::PAD_R;
    if (!mayThrow || (pad.m_Trigger & (hid::PAD_ZL | hid::PAD_ZR)) != 0) {
        aim = 0;
        return;
    }
    const s32 step = (pad.m_Trigger & (hid::PAD_LS_RIGHT | hid::PAD_RIGHT)) != 0 ? 1
                     : (pad.m_Trigger & (hid::PAD_LS_LEFT | hid::PAD_LEFT)) != 0 ? -1
                                                                                  : 0;
    if (step != 0 || !IsTarget(g_BattleWork->m_Units[target], isRock)) {
        for (s32 i = 1; i <= UNIT_MAX; i++) {
            const s32 id = (target + (step < 0 ? -i : i) + UNIT_MAX) % UNIT_MAX;
            if (IsTarget(g_BattleWork->m_Units[id], isRock)) {
                target = id;
                break;
            }
        }
    }
    if ((pad.m_Hold & aim) == 0) {
        if (ThrowFromSeat(player, target, isRock) || Throw(target, isRock)) {
            s_Crowd.throws[player]++;
            s_Crowd.lastTurn[player] = g_BattleWork->m_Turn;
        }
        aim = 0;
    }
}

/** As soon as two players have acted in a turn, and everybody who did landed his action commands; once a turn. */
void GiveTeamBonus() {
    if (s_Team.isGiven || s_Team.missed != 0 || (s_Team.acted & (s_Team.acted - 1)) == 0) {
        return;
    }
    s_Team.isGiven = true;
    pouch::PouchData* pouch = pouch::g_PouchData;
    pouch->ap = static_cast<s16>(std::min<s32>(pouch->ap + TEAM_BONUS, pouch->maxAp));
    portAchievementCounterAdd("team_bonus", 1);
    Announce("COOP_TEAM_BONUS_MESSAGE");
    fprintf(stderr, "[coop] team bonus: turn %d, players %x\n", s_Team.turn, s_Team.acted);
}

}  // namespace

bool IsInTurn() {
    return g_BattleWork != nullptr && g_BattleWork->m_Active && g_BattleWork->m_Running &&
           g_BattleWork->m_SeqStage == BATTLE_STAGE_TURN;
}

bool IsChoosingCommand() {
    if (!IsInTurn()) {
        return false;
    }
    const s32 state = g_BattleWork->m_Command->m_State;
    return g_BattleWork->m_Phase == seq::BTLSEQ_PHASE_PLAYER && g_BattleWork->m_SeqAct == BTLSEQ_ACT_COMMAND_INPUT &&
           state >= COMMAND_STATE_RING && state < COMMAND_STATE_DECIDED;
}

void LendEnemies(int player) { s_EnemiesPlayer = player; }

int GetEnemiesPlayer() { return s_EnemiesPlayer < 0 ? 0 : s_EnemiesPlayer != 0 ? s_EnemiesPlayer : pce_GetOption("dungeon_master.player"); }

int GetDungeonMaster() {
    const int player = GetEnemiesPlayer();
    return player > 0 && IsPlaying(player) ? player : 0;
}

int GetPlayerOf(const BTLUNIT* unit) {
    if (versus::HasSides()) {
        return versus::GetSideOf(unit) == versus::SIDE_LUIGI && !versus::IsOnline() && IsPlaying(1) ? 1 : 0;
    }
    const bool hasLuigi = brothers::GetLuigi() != nullptr;
    if (hasLuigi && brothers::IsLuigi(unit)) {
        return IsPlaying(1) && GetDungeonMaster() != 1 ? 1 : 0;
    }
    if (g_BattleWork != nullptr && IsFighter(unit)) {
        return GetFighterPlayer(unit);
    }
    if (g_BattleWork == nullptr || !IsPartner(unit)) {
        return 0;
    }
    if (GetOwnPlayer(unit) != 0 && IsPlaying(GetOwnPlayer(unit))) {
        return GetOwnPlayer(unit);
    }
    // With more players than characters the partner goes round, a turn for each who has no fighter.
    int players[PLAYER_COUNT];
    int count = 0;
    for (int player = 1; player < PLAYER_COUNT; player++) {
        if (IsPlaying(player) && !HasFighter(player) && (player != 1 || !hasLuigi)) {
            players[count++] = player;
        }
    }
    // The one who plays the enemies has no turns on Mario's side when somebody else can.
    const int master = GetDungeonMaster();
    if ((count > 1 || s_EnemiesPlayer != 0) && master > 0) {
        count = static_cast<int>(std::remove(players, players + count, master) - players);
    }
    // (the first turn is 1; before it the battle still opens)
    return count > 0 ? players[static_cast<u32>(std::max<s32>(g_BattleWork->m_Turn - 1, 0)) % count] : 0;
}

int GetTurnPlayer() {
    if (!IsInTurn() || g_BattleWork->m_Phase != seq::BTLSEQ_PHASE_PLAYER) {
        return 0;
    }
    return GetPlayerOf(g_BattleWork->getUnit(g_BattleWork->m_AttackUnitId));
}

/** Whether the partner goes round several players in this battle. */
bool IsRelayOn() {
    int count = 0;
    for (int player = 1; player < PLAYER_COUNT; player++) {
        count += IsPlaying(player) && !HasFighter(player) && player != GetDungeonMaster();
    }
    return count > 1 && !HasOwnPartners() && brothers::GetLuigi() == nullptr;
}

/** With the partner going round, each turn says whose he is; the first time, what that is about. */
void TellRelay() {
    static s32 s_Turn = -1;
    static bool s_IsTold = false;
    const BTLUNIT* const partner = g_BattleWork != nullptr && g_BattleWork->m_Active && IsInTurn() ? g_BattleWork->getParty() : nullptr;
    const int player = partner != nullptr && g_BattleWork->m_Turn > 0 && IsRelayOn() ? GetPlayerOf(partner) : 0;
    if (player == 0 || g_BattleWork->m_Turn == s_Turn) {
        s_Turn = player == 0 ? -1 : s_Turn;
        return;
    }
    s_Turn = g_BattleWork->m_Turn;
    fprintf(stderr, "[coop] relay: turn %d, the partner is player %d's\n", static_cast<int>(s_Turn), player + 1);
    if (!s_IsTold) {
        s_IsTold = true;
        portCoopNoticeBattle("Partner relay: the partner's turns go round the players, one turn each.", 0);
        return;
    }
    char text[160];
    snprintf(text, sizeof(text), portTrGame("%s's turn with the partner."), (std::to_string(player + 1) + "P").c_str());
    portCoopNoticeBattle(text, 1);
}

void UpdateCrowd() {
    TellRelay();
    if (g_BattleWork == nullptr || !g_BattleWork->m_Active) {
        // The next battle has the same work and counts its turns from the start again.
        s_Team = Team();
        s_Crowd = Crowd();
        ForgetSeats();
        return;
    }
    if (g_BattleWork->m_Audience == nullptr) {
        return;
    }
    for (int player = 1; player < PLAYER_COUNT; player++) {
        UpdateSeat(player, GetPlayerCount() >= 2 && IsInCrowd(player));
    }
    if (GetPlayerCount() < 2 || !IsInTurn()) {
        return;
    }
    if (s_Crowd.battle != g_BattleWork || g_BattleWork->m_Turn < s_Crowd.lastTurn[0]) {
        s_Crowd = Crowd();
        s_Crowd.battle = g_BattleWork;
    }
    s_Crowd.lastTurn[0] = g_BattleWork->m_Turn;  // player 1 has no seat: the place says when a new battle has begun
    for (int player = 1; player < PLAYER_COUNT; player++) {
        s_Crowd.waitFrames[player] = std::max(s_Crowd.waitFrames[player] - 1, 0);
        if (!IsInCrowd(player)) {
            continue;
        }
        const u32 pressed = GetPlayerPad(player).m_Trigger;
        const u32 buttons[] = {hid::PAD_A, hid::PAD_B, hid::PAD_X, hid::PAD_Y, hid::PAD_UP | hid::PAD_LS_UP, hid::PAD_DOWN | hid::PAD_LS_DOWN};  // in the order of CrowdAct
        for (int act = 0; act < 6 && s_Crowd.waitFrames[player] == 0 && s_Crowd.aims[player] == 0; act++) {
            if ((pressed & buttons[act]) != 0) {
                s_Crowd.waitFrames[player] = CHEER_FRAMES;
                if (!ActInSeat(player, static_cast<CrowdAct>(act))) {
                    ActInCrowd(static_cast<CrowdAct>(act));
                }
            }
        }
        UpdateThrow(player);
    }
}

void ActInCrowd(CrowdAct act) {
    AudienceWork* const audience = g_BattleWork != nullptr ? g_BattleWork->m_Audience : nullptr;
    if (audience == nullptr) {
        return;
    }
    switch (act) {
        case CROWD_CHEER:
            audience->joy(100, 0, 0, 0);
            audience->soundCheer();
            break;
        case CROWD_BOO:
            audience->soundBooing();
            break;
        case CROWD_CLAP:
            audience->joy(50, 0, 0, 0);
            audience->soundCheer();
            break;
        case CROWD_JUMP:
        case CROWD_WAVE:
        case CROWD_LAUGH:
            audience->joy(0, 100, 0, 0);
            break;
    }
}

bool LandThrow(int player, s32 target, bool isRock) {
    if (!Throw(target, isRock)) {
        return false;
    }
    portAchievementCounterAdd("crowd_throws", 1);
    fprintf(stderr, "[coop] player %d's %s lands on unit %d\n", player + 1, isRock ? "rock" : "gift", target);
    return true;
}

bool ThrowFromCrowd(bool isRock) { return IsChoosingCommand() && Throw(GetFirstTarget(isRock), isRock); }

s32 GetCrowdTarget(int player) { return g_BattleWork != nullptr && s_Crowd.aims[player] != 0 ? s_Crowd.targets[player] : -1; }

}  // namespace coop
}  // namespace pce

using namespace pce::coop;

bool pce_CoopGuardPress(wld::btl::unit::BTLUNIT* unit, u32 key, bool pressed) {
    const int player = GetPlayerOf(unit);
    if (player == 0 || player == GetDungeonMaster()) {
        return pressed;  // nobody guards against their own enemies
    }
    return (GetPlayerPad(player).m_Trigger & (key == BTLPAD_A ? hid::PAD_A : hid::PAD_B)) != 0;
}

void pce_CoopGuardInTime(wld::btl::unit::BTLUNIT* unit, f32* guardTime) {
    if (IsHelper(unit)) {
        *guardTime = std::max(*guardTime, 1.0f);
    }
}

void pce_CoopDamage(wld::btl::unit::BTLUNIT* unit, s32* damage, s32* fpDamage) {
    if (IsHelper(unit)) {
        *damage = std::min(*damage, 0);
        *fpDamage = std::min(*fpDamage, 0);
    }
}

bool pce_CoopCanEscape(wld::btl::unit::BTLUNIT* unit) { return !IsHelper(unit); }

void pce_CoopActionCommand(s32 result) {
    const BTLUNIT* const acting = g_BattleWork != nullptr ? g_BattleWork->getUnit(g_BattleWork->m_AttackUnitId) : nullptr;
    // (a shared battle runs alike in every game of the room, so each of them gives the same bonus)
    const int seat = acting != nullptr ? pce::online::GetBattleSeat(acting) : -1;
    if (s_TeamBonus == 0 || (GetPlayerCount() < 2 && seat < 0) || !IsInTurn() ||
        g_BattleWork->m_Phase != seq::BTLSEQ_PHASE_PLAYER) {
        return;
    }
    const BTLUNIT* unit = g_BattleWork->getUnit(g_BattleWork->m_AttackUnitId);
    if (unit == nullptr || unit->m_Belong != unit::BTL_BELONG_PLAYER) {
        return;
    }
    if (s_Team.battle != g_BattleWork || s_Team.turn != g_BattleWork->m_Turn) {
        s_Team = Team();
        s_Team.battle = g_BattleWork;
        s_Team.turn = g_BattleWork->m_Turn;
    }
    const u32 player = 1u << (seat >= 0 ? seat : GetPlayerOf(unit));
    s_Team.acted |= player;
    // (a landed command whose hits do no damage counts as bad for the audience, but not here)
    s_Team.missed |= result == -1 && g_BattleWork->m_AC->m_Result != ac::ACSTATUS_SUCCESS ? player : 0;
    GiveTeamBonus();
}

bool pce_CoopRelayChange(const BTLUNIT* unit, std::string* kind) {
    const int player = IsPartner(unit) && !IsFighter(unit) && IsRelayOn() ? GetPlayerOf(unit) : 0;
    const s32 id = player > 1 ? GetCompanion(player) : 0;
    const u32 flags = g_BattleWork->m_FieldBattleInfo->m_SetData->m_Flags;
    if (id <= 0 || id >= pouch::PARTY_COUNT || IsLent(id) || id == g_BattleWork->getPartyId(unit->m_Kind) ||
        (flags & (BATTLESET_FLAG_NO_CHANGE_PARTY | BATTLESET_FLAG_AC_MASTER)) != 0 || (unit->m_Attribute & unit::UNITATTR_Hide) != 0) {
        return false;
    }
    if (!pouch::g_PouchData->party[id].joined || pouch::g_PouchData->party[id].away || pouch::g_PouchData->party[id].hp <= 0 ||
        !pce_MayPartnerFight(id)) {
        fprintf(stderr, "[coop] relay: player %d's companion %d can't fight: the partner stays\n", player + 1, static_cast<int>(id));
        return false;
    }
    *kind = g_BattleWork->getPartyKind(id);
    fprintf(stderr, "[coop] relay: player %d's turn: their companion %s comes in, free\n", player + 1, kind->c_str());
    return true;
}
