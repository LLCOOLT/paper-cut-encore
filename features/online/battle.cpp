// Battles fought together. When a player of the shared adventure (world.cpp) meets an enemy, those of the others who are
// free in the same map are called to him and fight the same battle: he has Mario, the first who comes has the partner,
// anybody else watches. Whoever met the enemy leads.
//
// Every game runs the battle itself. No picture and no memory is sent, only what the games can't know of each other:
//   - at the start: Mario's and the partners' values, the partner, the first strike, what the enemies hold
//   - before each act of a unit: whose act it is, a seed for the act's random numbers (pce_SharedChance), and the state
//     of all units, which the other games take over. Nobody goes on to an act before the others have come to it.
//   - from the player whose unit acts: the command chosen, his buttons while the attack runs, and what came of the action
//     command and the Stylish move
//   - from the player whose unit is hit: his guard
//   - at the end: the leader's values. A follower's own HP, FP and badges come back.
// A follower is always behind the acting player by as long as the messages take, so that a result is there when his own
// game comes to that moment. Only a guard can be late, as all games are equally far in an enemy's attack: the game then
// stands still for the moment, which looks like the pause of a hard hit.
//
// When a game does not answer it is left out, and each fights on alone.
//
// Not proven in play: the start from another game's word, the state taken over in the middle of a battle, and whether
// scripts ask for random numbers in the same order everywhere. The special moves of the Crystal Stars and thrown bombs
// have results of their own beside the common one, which only follow from the buttons sent; the next act sets HP right.
#include <stdio.h>
#include <string.h>

#include <algorithm>
#include <chrono>
#include <deque>
#include <map>
#include <random>
#include <thread>

#include "as/context.h"
#include "coop/coop.h"
#include "encore/features.h"
#include "encore/online_battle.h"
#include "framework/mode.h"
#include "hid/manager.h"
#include "hud/hud.h"
#include "math/random.h"
#include "battle_menu.h"
#include "mode_battle.h"
#include "room_mode.h"
#include "online.h"
#include "brothers/brothers.h"
#include "paper_cut/online_scene.h"
#include "paper_cut/online_seats.h"
#include "paper_cut/online_rows.h"
#include "port/labs.h"
#include "port/ping.h"
#include "port/play_together.h"
#include "pouch/pouch.h"
#include "tool_kit/tools.h"
#include "versus/sides.h"
#include "wld/btl/ac.h"
#include "wld/btl/acrobat/constants.h"
#include "wld/btl/audience.h"
#include "wld/btl/battle.h"
#include "wld/btl/battle_set_data.h"
#include "wld/btl/command.h"
#include "wld/btl/constants.h"
#include "wld/btl/data/unit_data.h"
#include "wld/btl/seq/constants.h"
#include "wld/btl/seq/steps.h"
#include "wld/btl/seq_command.h"
#include "wld/btl/target.h"
#include "wld/btl/ui/btl_pad.h"
#include "wld/btl/ui/ui.h"
#include "wld/btl/unit/btlunit.h"
#include "wld/btl/unit/constants.h"
#include "wld/fld/data/item_data.h"
#include "wld/fld/manager.h"
#include "wld/fld/npc/manager.h"
#include "wld/fld/npc/npc.h"

bool pce_IsGuestFile();  // world.cpp

namespace pce {
namespace online {
namespace {

using namespace wld::btl;
using unit::BTLUNIT;

enum Step : u8 {
    STEP_INVITE = 1,  // the leader: come
    STEP_DECLINE,     // can't
    STEP_ACCEPT,      // on the way
    STEP_READY,       // before the curtain
    STEP_GO,          // the leader: who fights, and up it goes
    STEP_AT,          // a follower has come to an act
    STEP_ACT,         // the leader: the act begins
    STEP_COMMAND,     // a unit's player: what it does
    STEP_PAD,         // his buttons
    STEP_ACTION,      // what came of the action command
    STEP_STYLISH,
    STEP_GUARD,
    STEP_LEVEL_UP,    // the leader: what a level-up raises
    STEP_OVER,        // the leader: the battle has ended, and how
    STEP_RESULT,      // the leader is back on the field: his values
    STEP_LEAVE,       // somebody goes on without the others
    STEP_PING,        // a player points at an enemy
    STEP_ENEMY,       // the dungeon master: what an enemy does
    STEP_WATCH,       // from the crowd: a watcher asks the leader, who tells all what is done
    STEP_BEAT,        // a half of a duo move's beat, to the leader
    STEP_VERDICT,     // and what the beat came to, from him
    STEP_MENU,        // a unit's player: where his command menu is
    STEP_TOUCH,       // an enemy has touched this player, and his battle is about to begin
};

enum Phase {
    PHASE_NONE,
    PHASE_CALLING,  // the leader: until the others are there or have declined
    PHASE_COMING,   // a follower: until the leader says go
    PHASE_SHARED,
    PHASE_ALONE,    // the others are gone, or this game is; the battle goes on by itself
    PHASE_AFTER,    // a follower back on the field: until the leader's values come
};

const double ANSWER_SECONDS = 2.0;     // the leader waits for a yes or a no
const double ARRIVAL_SECONDS = 15.0;   // and for the one who said yes
const double GO_SECONDS = 25.0;
const double FALL_SECONDS = 5.0;       // for enemies to fall that the leader's battle has no more; most take about two
const double ACT_SECONDS = 8.0;        // the leader waits for the others before an act
const double BACK_SECONDS = 45.0;      // and for one whose line is gone at the moment: he comes back to his place
const double LEADER_SECONDS = 60.0;
const double RELEASE_SECONDS = 2.0;    // the buttons of a player of whom nothing is heard are let go: Bobbery's Bomb Squad throws when A is
const double RESULT_SECONDS = 20.0;    // of an action command: the longest take about ten
const double GUARD_SECONDS = 1.0;
const double MENU_SECONDS = 0.05;      // between two words of where the menu is
const int MENU_KEY_FRAMES = 4;         // between two keys of its copy
const double BEAT_SECONDS = 8.0;       // for a half of a duo move's beat; then it is a miss for all
const double AFTER_SECONDS = 300.0;
const double MEET_SECONDS = 12.0;      // touched in the same moment as another player: so long for the word that his battle is ready
const double COMMAND_DELAY = 0.1;      // a command is carried out so much later, for messages that take longer
const double FREE_SECONDS = 1.5;       // Mario could walk so shortly before the battle (a jump at most): no scene began it
const double MASTER_SECONDS = 45.0;    // for a choice of the dungeon master, who is told to be away after a while
const double PING_SECONDS = 4.0;
const double MODE_SECONDS = 60.0;      // a mode's battle: the players come to it from a page of text, each when he has read it
const double LATE_SECONDS = 180.0;     // to come into one that is on: until its next turn begins
const double LATE_LOOK_SECONDS = 5.0;
const double ENTRY_SECONDS = 40.0;     // and the leader waits so long for the one who did: his curtain has yet to rise
const double READY_SECONDS = 1.0;      // it is said again so often, as the leader may not have begun yet
const int LOST_GUARDS = 3;             // so many guards that never came: the games have come apart
const s32 STICK_STEP = 8;              // of the stick's 127: smaller changes are not sent
const size_t RESULT_PARAMS = 8;
const u8 LEVEL_UP_CHOICES = 3;         // HP, FP and BP

/** The buttons from one frame of an act on, until the next entry. */
struct PadFrame {
    s32 frame;
    u32 hold, trigger;
    s32 stickX, stickY;
};

/** A word that belongs to one act, and is of no use in a later one. */
struct Word {
    u32 act;
    Bytes bytes;
    double at;
};

struct Battle {
    Phase phase = PHASE_NONE;
    u32 id = 0;       // the leader's number for it; with his seat it is unique
    int leader = 0;   // seats
    bool isLeader = false;
    int seat = -1;     // this player's, and who has the room: with another host the places are others
    uint32_t host = 0;
    int partner = -1; // who has the partner, or Luigi in Brothers mode; -1: the leader
    int third = -1;   // who has the partner beside Luigi; -1: the leader
    double since = 0.0;
    // For the leader, a bit for each seat.
    u32 asked = 0, accepted = 0, ready = 0, followers = 0;
    u32 act = 0;               // counted in every game alike
    u32 reached[MAX_PLAYERS] = {};
    bool isWaiting = false;    // before an act
    double waitsSince = 0.0;
    bool isStateTaken = false; // a follower: the leader's word of this act is in, and the act begins once `falling` are gone
    double stateTakenAt = 0.0;
    u64 falling = 0;           // a bit for each unit here that the leader's battle has no more
    u32 seed = 0;
    bool isOverTold = false, isOver = false;
    u8 result = 0;             // OVER_*
    double finishesAt = 0.0;   // the follower ends the battle that is over for the leader
    std::map<u32, Bytes> acts; // the leader's words before each act
    std::deque<Word> commands, actions, stylish, guards[3], enemies;
    double masterSince = 0.0;
    double resultSince = 0.0;
    int lostGuards = 0;
    std::deque<PadFrame> pads;
    PadFrame held = {};
    f32 frame = 0.0f;          // since the attack began
    bool isAttacking = false;
    int levelUp = -1;
    bool isLevelUpTold = false;
    bool isLevelUpPressed = false;
    s32 pinged[MAX_PLAYERS] = {-1, -1, -1, -1};  // the enemy each player points at
    double pingedAt[MAX_PLAYERS] = {};
    bool isModes = false;        // a mode's (mode_battle.h)
    bool hasSides = false;       // with two sides of players
    int sides[2] = {-1, -1};     // who has which side of it
    double readyAt = 0.0;
    u32 joining = 0, entering = 0;  // the leader: who has come to a mode's battle since it began, and who isn't at his first act yet
    s32 begunTurn = -1;             // the last turn whose first act was here
    s32 lateTurn = -1;              // a follower who comes in: the leader's turn
    Bytes lateValues;               // and the mode's
    bool isLate = false;            // a follower on the way into a battle of the adventure that was on already
    bool isMissed = false;          // it was over before he was in it, or is another one here: out again
    u32 lateAsked = 0;              // the leader: who has been called since the battle began
    double lateAt = 0.0;            // and when he looks again who is there
    uint32_t ids[MAX_PLAYERS] = {};   // who sat in each place when the battle began: a game that was started again is another
    double heardAt[MAX_PLAYERS] = {}; // when each was last here with his line up and the game before him
    double lostAt[MAX_PLAYERS] = {};  // when each one's line was last seen to be gone, while an act waited for him
    // Duo moves: what each seat said of a beat of this act, when the wait for it began, and what it came to.
    struct Half {
        int result = 0, presses = 0;
    };
    std::map<int, Half> halves[MAX_PLAYERS];
    std::map<int, double> beatSince;
    std::map<int, int> verdicts;
    // The command menu of the player whose turn it is, and this game's copy of it.
    MenuView menu, toldMenu;
    u32 menuAct = 0, toldMenuAct = 0, commandAct = 0;  // the acts they belong to; 0: none
    double menuToldAt = 0.0;
    int menuWait = 0;       // frames until the copy takes its next key
    bool isCopying = false, isCopyShut = false;
    int watchThrows = 0;         // of all watchers together, for the leader
    s32 watchTurn = -1;          // of the last one
    double watchedAt = 0.0;
};
Battle s_Battle;
ModeBattle s_ModeBattle;
bool s_HasModeBattle = false;
u32 s_LastId = 0;
double s_FreeAt = -100.0;
bool s_IsFieldBattle = false;  // the battle that is on came from walking about
Bytes s_OwnValues;  // of a follower, for afterwards
bool s_IsGuest = false;  // he plays the host's file, and gets his own back when the adventure ends
Bytes s_OwnInvite;  // of the leader's battle that is on, for whoever comes into the room later
Bytes s_Invite;     // until this player is free, or the leader's time is up
int s_InviteFrom = -1;
double s_InviteAt = 0.0;
double s_TouchedAt[MAX_PLAYERS] = {-100.0, -100.0, -100.0, -100.0};  // when each of the others told that his battle is about to begin
std::string s_TouchedIn[MAX_PLAYERS];                                 // and in which map

const u8 OVER_WON = 1, OVER_LOST = 2, OVER_ESCAPED = 4;

int GetOwnSeat() { return GetRoom().getSeat(); }
bool IsRoomSame() { return GetOwnSeat() == s_Battle.seat && GetRoom().getPlayer(0).id == s_Battle.host; }
bool IsShared() { return s_Battle.phase == PHASE_SHARED && IsRoomSame(); }
bool IsLeader() { return s_Battle.isLeader; }

/** Everything as at the start of a battle that `leader` has begun. */
void Reset(int leader, u32 id) {
    s_Battle = Battle();
    s_Battle.leader = leader;
    s_Battle.id = id;
    s_Battle.seat = GetOwnSeat();
    s_Battle.host = GetRoom().getPlayer(0).id;
    s_Battle.isLeader = leader == s_Battle.seat;
    s_Battle.since = GetTime();
    for (int seat = 0; seat < MAX_PLAYERS; seat++) {
        s_Battle.ids[seat] = GetRoom().getPlayer(seat).id;
        s_Battle.heardAt[seat] = s_Battle.since;
    }
}

/** The rooms of a mode that are walked across together (SetRoomWalk). */
bool s_IsRoomWalk = false;
bool IsWalk() { return s_IsRoomWalk && features::IsModeOn(); }

bool IsWanted() { return IsTogether() && (IsWalk() || (IsWorldShared() && !IsFileLent())); }

void Say(Step step, const Bytes& bytes, int to = EVERYONE) {
    Writer writer;
    writer.put(step).put<u8>(static_cast<u8>(s_Battle.leader)).put<u32>(s_Battle.id);
    writer.bytes.insert(writer.bytes.end(), bytes.begin(), bytes.end());
    GetRoom().send(MESSAGE_BATTLE, writer.bytes, to, true);
}
void SayInAct(Step step, Writer& rest) {
    Writer writer;
    writer.put<u32>(s_Battle.act);
    writer.bytes.insert(writer.bytes.end(), rest.bytes.begin(), rest.bytes.end());
    Say(step, writer.bytes);
}

/** On without the others; they are told, and do the same or go on without this game. */
void GoAlone(const char* why) {
    fprintf(stderr, "[online] battle: alone from act %u on: %s\n", s_Battle.act, why);
    if (s_Battle.phase == PHASE_SHARED || s_Battle.phase == PHASE_COMING || s_Battle.phase == PHASE_CALLING) {
        Say(STEP_LEAVE, Bytes());
    }
    s_Battle.isMissed = s_Battle.isMissed || s_Battle.isLate;
    s_Battle.phase = PHASE_ALONE;
    s_Battle.followers = 0;
    s_Battle.partner = -1;
}

/** Whose unit this is; -1: nobody's, an enemy or a bystander. */
int GetSeatOf(const BTLUNIT* unit) {
    if (s_Battle.hasSides && versus::HasSides()) {
        const int side = versus::GetSideOf(unit);
        return side >= 0 ? s_Battle.sides[side] : -1;
    }
    if (unit == nullptr || unit->m_Belong != unit::BTL_BELONG_PLAYER) {
        return -1;
    }
    if (brothers::IsLuigi(unit)) {  // (he is of Mario's kind while he acts)
        return s_Battle.partner >= 0 ? s_Battle.partner : s_Battle.leader;
    }
    if (unit->m_KindId == UNITKIND_MARIO) {
        return s_Battle.leader;
    }
    if (brothers::GetLuigi() != nullptr && unit->m_KindId == UNITKIND_PARTY) {
        return s_Battle.third >= 0 ? s_Battle.third : s_Battle.leader;
    }
    return unit->m_KindId == UNITKIND_PARTY ? (s_Battle.partner >= 0 ? s_Battle.partner : s_Battle.leader) : -1;
}
BTLUNIT* GetActing() {
    return g_BattleWork != nullptr ? g_BattleWork->getUnit(g_BattleWork->m_AttackUnitId) : nullptr;
}
/** Whether another player plays `unit` in a shared battle. */
bool IsOthers(const BTLUNIT* unit) {
    // Asked first: in any other battle `unit` may be one that is gone.
    if (!IsShared()) {
        return false;
    }
    const int seat = GetSeatOf(unit);
    return seat >= 0 && seat != GetOwnSeat();
}
bool IsOwn(const BTLUNIT* unit) { return IsShared() && GetSeatOf(unit) == GetOwnSeat(); }

/** -1 for the leader himself, or another place in the room. */
bool IsPartnerSeat(int seat) { return seat >= -1 && seat < MAX_PLAYERS; }

/** Whether `act` may still come: one far ahead is nothing that a game like this one has said. */
bool IsNear(u32 act) { return act >= s_Battle.act && act - s_Battle.act < 64; }

/**
 * Only who fights along has a word on what the fighters do. The leader knows them all; another player may hear the one whose turn comes
 * next before the leader's word that it is his.
 */
bool IsFighting(int seat) { return !s_Battle.isLeader || (s_Battle.followers & (1u << seat)) != 0; }

/**
 * Who plays whom in the act that begins: Luigi is the first follower's, the partner beside him the second's. Without Luigi the partner
 * goes round, a turn for each, as for the players of one computer (features/coop/battle.cpp).
 */
void DealFighters() {
    int seats[MAX_PLAYERS], count = 0;
    for (int seat = 0; seat < MAX_PLAYERS; seat++) {
        if ((s_Battle.followers & (1u << seat)) != 0 && GetCharacter(seat) != WATCHER && !(s_Battle.isModes && seat == s_ModeBattle.master)) {
            seats[count++] = seat;
        }
    }
    s_Battle.partner = s_Battle.third = -1;
    if (count == 0 || s_Battle.hasSides) {
        return;
    }
    if (brothers::GetLuigi() != nullptr) {
        s_Battle.partner = seats[0];
        s_Battle.third = count > 1 ? seats[1 + g_BattleWork->m_Turn % (count - 1)] : -1;
    } else if (g_BattleWork->getParty() != nullptr) {
        s_Battle.partner = seats[g_BattleWork->m_Turn % count];
    }
}

/** Mario's guards, those of Luigi or the partner, and those of the partner beside Luigi are kept apart. */
u8 GetGuardRow(const BTLUNIT* unit) {
    return brothers::IsLuigi(unit) ? 1 : unit->m_KindId != UNITKIND_PARTY ? 0 : brothers::GetLuigi() != nullptr ? 2 : 1;
}

/** One of the seven partners by the name of its unit. */
bool IsPartnerKind(const std::string& kind) {
    for (s32 id = 1; id <= UNITKIND_PARTY_MAX; id++) {
        if (g_BattleWork != nullptr && kind == g_BattleWork->getPartyKind(id)) {
            return true;
        }
    }
    return false;
}

/** The first word of this act; older ones are of no use any more. */
bool TakeWord(std::deque<Word>* words, Word* word) {
    while (!words->empty() && words->front().act < s_Battle.act) {
        words->pop_front();
    }
    if (words->empty() || words->front().act != s_Battle.act) {
        return false;
    }
    *word = words->front();
    words->pop_front();
    return true;
}

// ---------------------------------------------------------------------------------------------------------------------
// The state of the units
// ---------------------------------------------------------------------------------------------------------------------

static_assert(std::is_trivially_copyable<unit::UnitStatus>::value, "a unit's status is sent as it is");

Bytes PackState(const BTLUNIT* acting) {
    Writer writer;
    writer.put<u32>(s_Battle.seed).put<s32>(acting->m_Id).put<s32>(g_BattleWork->m_Turn);
    writer.put<s8>(static_cast<s8>(s_Battle.partner)).put<s8>(static_cast<s8>(s_Battle.third)).put<s16>(pouch::g_PouchData->ap).put<f32>(g_BattleWork->m_Audience->m_TargetNum);
    for (s32 i = 0; i < UNIT_MAX; i++) {
        const BTLUNIT* unit = g_BattleWork->m_Units[i];
        if (unit == nullptr || (unit->m_Belong != unit::BTL_BELONG_PLAYER && unit->m_Belong != unit::BTL_BELONG_MONSTER)) {
            continue;
        }
        writer.put<u8>(1).put<s32>(i).text(unit->m_Kind);
        writer.put<s32>(unit->m_Hp).put<s32>(unit->m_Fp).put<s32>(unit->m_MoveCount).put(unit->m_Status);
    }
    writer.put<u8>(0);
    return writer.bytes;
}

/** "it falls", with everything the game does then. Only a last hit does that: after another it stands there with no HP. */
void Defeat(BTLUNIT* unit) {
    BattleDamageDirect(unit::BTLID_SYSTEM, unit, nullptr, std::max(unit->m_Hp, 1), 0, 0, BTL_CODE_DMG_NORMAL | BTL_CODE_FLAG_LASTATTACK, 0, 0, 0,
                       false, unit::BTLID_SYSTEM, 0);
}

/** False: the battles are too far apart. */
bool TakeState(const Bytes& bytes) {
    Reader reader(bytes);
    s_Battle.seed = reader.get<u32>();
    const s32 acting = reader.get<s32>();
    const s32 turn = reader.get<s32>();
    const s8 partner = reader.get<s8>(), third = reader.get<s8>();  // others, when somebody has left or the turn goes round
    const s16 ap = reader.get<s16>();
    const f32 audience = reader.get<f32>();
    bool isKnown[UNIT_MAX] = {};
    while (reader.isGood && reader.get<u8>() == 1) {
        const s32 id = reader.get<s32>();
        const std::string kind = reader.text();
        const s32 hp = reader.get<s32>(), fp = reader.get<s32>(), moves = reader.get<s32>();
        const unit::UnitStatus status = reader.get<unit::UnitStatus>();
        BTLUNIT* unit = g_BattleWork->getUnit(id);
        if (reader.isGood && unit == nullptr && hp <= 0) {
            continue;  // gone here already
        }
        if (!reader.isGood || unit == nullptr || unit->m_Kind != kind) {
            return false;
        }
        isKnown[id] = true;
        if (hp <= 0 && unit->m_Hp > 0) {
            Defeat(unit);
            continue;
        }
        if (hp > 0 && unit->m_Hp <= 0) {
            return false;
        }
        if (status.m_OverTurnCount > 0 && unit->m_Status.m_OverTurnCount <= 0 && unit->m_Belong == unit::BTL_BELONG_MONSTER) {
            unit->startDamageEvent(BTL_CODE_DMG_NORMAL | BTL_CODE_FLAG_TURN);  // onto its back, as it lies there in the leader's game
        }
        unit->m_Hp = std::min(hp, std::max<s32>(unit->m_MaxHp, 1));
        unit->m_Fp = std::max(fp, 0);
        unit->m_MoveCount = std::clamp(moves, 0, 100);
        unit->m_Status = status;
    }
    if (!reader.isGood || !IsPartnerSeat(partner) || !IsPartnerSeat(third) || !isfinite(audience) || audience < 0.0f || audience > 200.0f || turn != g_BattleWork->m_Turn || g_BattleWork->getUnit(acting) == nullptr) {
        return false;
    }
    static_assert(UNIT_MAX <= 64, "a bit of `falling` for each unit");
    s_Battle.falling = 0;
    for (s32 i = 0; i < UNIT_MAX; i++) {
        BTLUNIT* unit = g_BattleWork->m_Units[i];
        if (unit != nullptr && !isKnown[i] && unit->m_Belong == unit::BTL_BELONG_MONSTER) {
            s_Battle.falling |= 1ull << i;
            if (unit->m_Hp > 0) {
                Defeat(unit);
            }
        }
    }
    s_Battle.partner = partner;
    s_Battle.third = third;
    pouch::g_PouchData->ap = std::clamp<s16>(ap, 0, pouch::g_PouchData->maxAp);
    g_BattleWork->m_Audience->m_TargetNum = audience;
    g_BattleWork->m_AttackUnitId = acting;
    return true;
}

/**
 * Whether an enemy that the leader's battle has no more is still falling here. An attack chosen meanwhile would find it in front of the
 * one that is meant, and it is gone before the attack comes to it.
 */
bool IsAnyFalling() {
    if (GetTime() - s_Battle.stateTakenAt > FALL_SECONDS) {
        return false;
    }
    for (s32 i = 0; i < UNIT_MAX; i++) {
        BTLUNIT* const unit = (s_Battle.falling >> i & 1) != 0 ? g_BattleWork->m_Units[i] : nullptr;
        if (unit != nullptr && !unit->checkStatus(STATUS_DEAD)) {
            return true;
        }
    }
    return false;
}

/** The leader's battle has ended while this one has not. */
void FinishBattle() {
    if (s_Battle.hasSides) {
        versus::EndBattle((s_Battle.result & OVER_LOST) != 0 ? versus::SIDE_LUIGI : versus::SIDE_MARIO);
        return;
    }
    if (s_Battle.finishesAt == 0.0) {
        s_Battle.finishesAt = GetTime() + 1.5;  // for the enemies to fall
        for (BTLUNIT* unit : g_BattleWork->m_Units) {
            if ((s_Battle.result & OVER_WON) != 0 && unit != nullptr && unit->m_Belong == unit::BTL_BELONG_MONSTER &&
                unit->m_Hp > 0) {
                Defeat(unit);
            }
        }
        return;
    }
    if (GetTime() < s_Battle.finishesAt) {
        return;
    }
    g_BattleWork->m_Alliances[unit::BTL_BELONG_MONSTER].m_Defeated = (s_Battle.result & OVER_WON) != 0;
    g_BattleWork->m_Alliances[unit::BTL_BELONG_PLAYER].m_Defeated = (s_Battle.result & OVER_LOST) != 0;
    if ((s_Battle.result & (OVER_WON | OVER_LOST)) == 0) {
        g_BattleWork->m_BattleFlags |= BATTLEFLAG_ESCAPE;
    }
    // As when a countdown runs out in an act (CommandWork::seqAct).
    g_BattleWork->m_SeqStage = BATTLE_STAGE_END;
    g_BattleWork->m_SeqEnd = BTLSEQ_END_START;
}

// ---------------------------------------------------------------------------------------------------------------------
// Random numbers
// ---------------------------------------------------------------------------------------------------------------------

std::mt19937 s_Rows[pce_SharedChance::ROW_COUNT];
std::mt19937* s_RowOn = nullptr;  // the row the game draws from now; its place in s_Rows holds the game's own meanwhile

// The rows of an attack begin anew in every frame, with the frame's number since the last moment that both games know of: its
// result, or the start of its action command. A game that is a frame behind, or draws once more, is right again in the next one.
struct Clock {
    u32 part = 0;  // how many such moments there were in this act
    f32 frame = 0.0f;
    s64 seeded = -1;  // what its row began with last
};
Clock s_Clocks[pce_SharedChance::ROW_COUNT];

void BeginRows() {
    for (int i = 0; i < pce_SharedChance::ROW_COUNT; i++) {
        std::mt19937& row = &s_Rows[i] == s_RowOn ? math::g_RandomEngine : s_Rows[i];
        row.seed(s_Battle.seed + 0x9e3779b9u * static_cast<u32>(i));
        s_Clocks[i] = Clock();
    }
}

void NextPart(pce_SharedChance::Row row) {
    s_Clocks[row].part++;
    s_Clocks[row].frame = 0.0f;
}

/** Before the first number of a frame is drawn from it. */
void SeedForFrame(pce_SharedChance::Row row) {
    Clock& clock = s_Clocks[row];
    const s64 now = static_cast<s64>(clock.part) << 32 | static_cast<u32>(clock.frame + 0.01f);
    if (now != clock.seeded) {
        clock.seeded = now;
        u32 seed = s_Battle.seed ^ (0x9e3779b9u * static_cast<u32>(row + 1));
        seed = (seed ^ clock.part) * 0x85ebca6bu;
        seed = (seed ^ static_cast<u32>(now)) * 0xc2b2ae35u;
        s_Rows[row].seed(seed ^ seed >> 15);
    }
}

// ---------------------------------------------------------------------------------------------------------------------
// The way into the battle and out of it
// ---------------------------------------------------------------------------------------------------------------------

wld::fld::npc::Npc* FindNpc(const std::string& name) {
    if (wld::fld::npc::g_Manager == nullptr) {
        return nullptr;
    }
    for (wld::fld::npc::Npc* npc : wld::fld::npc::g_Manager->getNpcList()) {
        if (name == npc->m_Name) {
            return npc;
        }
    }
    return nullptr;
}

/** What a follower has to know before he starts the battle, and once more when its units are made. */
struct Invite {
    std::string map, npc, group, party;
    s32 type, mode, flag;
    std::string items[8];
    Bytes values;
    bool isStory = false;  // a scene began it, and perhaps with somebody who isn't in the other games
    bool isLate = false;   // it is on already: he comes in with its next turn
    u32 seed = 0;
    u32 setFlags = 0;
    s32 rule[3] = {};          // of a match in the arena
    s32 audience[15] = {};     // the mode and how many of each kind
    int walk = -1;             // 1: in a mode's rooms, with the mode's Mario; 0: in the adventure; -1: not said (0.1.0)

    Bytes pack() const {
        Writer writer;
        writer.text(map).text(npc).text(group).text(party).put(type).put(mode).put(flag);
        for (const std::string& item : items) {
            writer.text(item);
        }
        writer.block(values).put<u8>(isStory).put<u8>(isLate).put(seed).put(setFlags).put(rule).put(audience).put<u8>(walk == 1);
        return writer.bytes;
    }
    bool unpack(const Bytes& bytes) {
        Reader reader(bytes);
        map = reader.text();
        npc = reader.text();
        group = reader.text();
        party = reader.text();
        type = reader.get<s32>();
        mode = reader.get<s32>();
        flag = reader.get<s32>();
        for (std::string& item : items) {
            item = reader.text();
        }
        values = reader.block();
        isStory = reader.get<u8>() != 0;
        isLate = reader.get<u8>() != 0;
        seed = reader.get<u32>();
        setFlags = reader.get<u32>();
        for (s32& value : rule) {
            value = reader.get<s32>();
        }
        for (s32& value : audience) {
            value = reader.get<s32>();
            reader.isGood = reader.isGood && value >= 0 && value <= 200;
        }
        walk = reader.left() != 0 ? reader.get<u8>() != 0 : -1;
        for (const std::string& item : items) {
            reader.isGood =
                reader.isGood && (item == pouch::ITEM_NULL || wld::fld::data::GetItemData(item.c_str()) != nullptr);
        }
        return reader.isGood;
    }
};
Invite s_Coming;

/** Whose battle set this game changed for a fight of the leader's scene, and what it was. */
struct Carrier {
    std::string npc;
    BattleSetData set;
    bool isUsed = false;
};
Carrier s_Carrier;

void GiveSetBack() {
    if (s_Carrier.isUsed) {
        s_Carrier.isUsed = false;
        if (wld::fld::npc::Npc* const npc = FindNpc(s_Carrier.npc)) {
            npc->m_BattleSetData = s_Carrier.set;
        }
    }
}

/** Somebody of this map for a fight that the leader's scene begins, or with another set than here: its enemy, or anybody when that one isn't here. */
wld::fld::npc::Npc* PrepareStoryFight(Invite* invite) {
    wld::fld::npc::Npc* npc = FindNpc(invite->npc);
    if (npc == nullptr && wld::fld::npc::g_Manager != nullptr) {
        for (wld::fld::npc::Npc* one : wld::fld::npc::g_Manager->getNpcList()) {
            npc = npc == nullptr || (npc->m_IsEnemy && !one->m_IsEnemy) ? one : npc;
        }
        invite->flag = ENCOUNTFLAG_NO_DEAD;  // he has nothing to do with it, and stays
    }
    if (npc == nullptr) {
        return nullptr;
    }
    GiveSetBack();
    s_Carrier.npc = npc->m_Name;
    s_Carrier.set = npc->m_BattleSetData;
    s_Carrier.isUsed = true;
    npc->m_BattleSetData.m_Group = nullptr;
    npc->setBattleSetIdDirect(invite->group);
    if (npc->m_BattleSetData.m_Group == nullptr || invite->group != npc->m_BattleSetData.m_Group->m_Id) {
        fprintf(stderr, "[online] battle: %s is unknown here\n", invite->group.c_str());
        GiveSetBack();
        return nullptr;
    }
    npc->m_BattleSetData.m_Flags = invite->setFlags;
    npc->m_BattleSetData.m_RuleType = invite->rule[0];
    npc->m_BattleSetData.m_RuleParam0 = invite->rule[1];
    npc->m_BattleSetData.m_RuleParam1 = invite->rule[2];
    return npc;
}

/** Whether this player can be taken into a battle now: he walks about, or looks on at the leader's scene. */
bool CanFollow(bool isStory) {
    return tools::IsFieldFree() || ((isStory || IsRiding()) && (GetWatchedScene() >= 0 || IsRiding()) && tools::IsInGame() && !tools::IsLoadingMap() && !tools::IsInBattle());
}

/** Follows the leader into the battle; false: not possible here. */
bool Follow(int leader, u32 id, Invite invite) {
    using namespace wld::fld::npc;
    if (invite.walk >= 0 && (invite.walk == 1) != IsWalk()) {
        return false;  // a map of the same name, but one of us has a mode's Mario there: he would go over the other's own
    }
    Npc* npc = invite.map != GetMapName() ? nullptr : invite.isStory ? PrepareStoryFight(&invite) : FindNpc(invite.npc);
    if (npc != nullptr && !invite.isStory && (npc->m_BattleSetData.m_Group == nullptr || invite.group != npc->m_BattleSetData.m_Group->m_Id)) {
        // The same enemy with other company: where it has several sets (the Pit's floors), each game has drawn its own. And one that
        // the leader's scene has only just made an enemy has none here yet.
        npc = PrepareStoryFight(&invite);
    }
    if (npc == nullptr || npc->m_BattleSetData.m_Group == nullptr || invite.group != npc->m_BattleSetData.m_Group->m_Id) {
        static u32 s_Told = 0;
        if (s_Told != id) {
            s_Told = id;
            fprintf(stderr, "[online] battle: not after the leader: %s of %s in %s is %s here\n", invite.group.c_str(), invite.npc.c_str(), invite.map.c_str(),
                    npc == nullptr ? "nowhere" : npc->m_BattleSetData.m_Group == nullptr ? "without a battle" : npc->m_BattleSetData.m_Group->m_Id);
        }
        return false;
    }
    fprintf(stderr, "[online] battle: after the leader into %s%s\n", invite.group.c_str(), invite.isStory ? ", of a scene" : "");
    if (!IsWalk()) {
        TellChangesNow();
    }
    Reset(leader, id);
    s_Battle.phase = PHASE_COMING;
    s_Battle.seed = invite.seed;
    s_Battle.isLate = invite.isLate;
    s_Coming = invite;
    // (in a mode's rooms everybody has the same Mario, with nothing of his own)
    s_OwnValues = IsWalk() ? Bytes() : PackParty(true);
    s_IsGuest = !IsWalk() && pce_IsGuestFile();
    TakeParty(invite.values);
    // As the enemy's own touch does it.
    wld::fld::npc::Manager* npcs = wld::fld::npc::g_Manager;
    npcs->entryBattle(npc, invite.type, invite.mode, invite.flag);
    npcs->m_BattleNpc = NpcHandle(npc);
    npc->m_BattleStarted = true;
    pouch::EncountWork& encount = pouch::g_PouchData->encount;
    encount.entry.handle = NpcHandle(npc);
    encount.entry.type = invite.type;
    encount.entry.attackMode = invite.mode;
    encount.entry.flag = invite.flag;
    encount.battleInfo.m_Result = BATTLERESULT_NO_RESULT;
    wld::fld::g_Manager->m_BattleStarting = true;
    Say(STEP_ACCEPT, Bytes(), leader);
    return true;
}

/** This game has a battle of its own before it, but not begun yet: it can still be another's. */
bool IsAboutToFight() {
    return s_Battle.phase == PHASE_NONE && IsWanted() && !IsRiding() && s_IsFieldBattle && tools::IsInBattle() && !wld::fld::g_Manager->m_InBattle;
}

/** Whether a player before this one in the room was touched as well. Of two who are touched in one moment only one may lead, and both
 * games have to say the same one. */
bool IsMetByEarlier() {
    for (int seat = 0; seat < GetOwnSeat(); seat++) {
        const Player& player = GetRoom().getPlayer(seat);
        if (player.isConnected && s_TouchedIn[seat] == GetMapName() && GetTime() - s_TouchedAt[seat] < MEET_SECONDS) {
            return true;
        }
    }
    return false;
}

/** The battle of the one who calls in the place of this game's own, whose enemy is left where it is. */
bool TakeOthersBattle() {
    if (s_InviteFrom < 0) {
        return false;
    }
    Reader reader(s_Invite);
    const u32 id = reader.get<u32>();
    Invite invite;
    const int from = s_InviteFrom;
    if (!invite.unpack(reader.rest()) || invite.isStory || invite.isLate || invite.map != GetMapName()) {
        return false;
    }
    std::vector<wld::fld::npc::NpcHandle>& entries = wld::fld::npc::g_Manager->m_BattleEntries;
    const size_t count = entries.size();
    if (!Follow(from, id, invite)) {
        return false;
    }
    s_InviteFrom = -1;
    entries.erase(entries.begin(), entries.begin() + static_cast<ptrdiff_t>(count));
    fprintf(stderr, "[online] battle: both were touched, player %d's battle it is\n", from + 1);
    return true;
}

void AnswerInvite() {
    if (s_InviteFrom < 0) {
        return;
    }
    const int from = s_InviteFrom;
    if (IsAboutToFight() && GetTime() - s_InviteAt < MEET_SECONDS) {
        return;  // (pce_SharedBattleMeets takes it as soon as the curtain is down)
    }
    Reader reader(s_Invite);
    const u32 id = reader.get<u32>();
    Invite invite;
    const bool isPossible = IsWanted() && !tools::IsInBattle() && s_Battle.phase == PHASE_NONE && invite.unpack(reader.rest());
    if (isPossible && !CanFollow(invite.isStory) && GetTime() - s_InviteAt < ANSWER_SECONDS * 0.5) {
        return;  // perhaps a jump that is about to end
    }
    s_InviteFrom = -1;
    if (!isPossible || !CanFollow(invite.isStory) || !Follow(from, id, invite)) {
        Writer writer;
        writer.put(STEP_DECLINE).put<u8>(static_cast<u8>(from)).put<u32>(id);
        GetRoom().send(MESSAGE_BATTLE, writer.bytes, from, true);
    }
}

/** Whether the whole file is about to be another, or is already: nothing of the battle belongs into it. */
bool IsFileGone() { return s_IsGuest && !IsWorldShared(); }

/** HP, FP and badges are each player's own, and back as soon as the battle is over here. */
void TakeOwnValues() {
    if (!s_OwnValues.empty() && !IsFileGone()) {
        TakeParty(s_OwnValues);
    }
    s_OwnValues.clear();
}

/** The leader's coins, items and points count for all. */
void TakeResult(const Bytes& values) {
    if (IsWalk()) {
        if (!values.empty()) {
            TakeParty(values);
        }
    } else if (!values.empty() && IsWorldShared()) {
        const Bytes own = PackParty(true);
        TakeParty(values);
        TakeParty(own);
        RestoreCounts();
    } else if (IsWorldShared()) {
        // The leader is gone. One of the others keeps what the battle brought, and tells it; it would count twice from two.
        for (int seat = 0; seat < GetOwnSeat(); seat++) {
            if (GetRoom().getPlayer(seat).isHere) {
                RestoreCounts();
                break;
            }
        }
    }
    s_Battle = Battle();
}

// ---------------------------------------------------------------------------------------------------------------------
// Messages
// ---------------------------------------------------------------------------------------------------------------------

void TakePads(Reader reader) {
    const u32 act = reader.get<u32>();
    const u8 count = reader.get<u8>();
    for (u8 i = 0; i < count; i++) {
        PadFrame pad;
        pad.frame = reader.get<s32>();
        pad.hold = reader.get<u32>();
        pad.trigger = reader.get<u32>();
        pad.stickX = reader.get<s8>();
        pad.stickY = reader.get<s8>();
        if (reader.isGood && act == s_Battle.act && s_Battle.pads.size() < 4096) {
            s_Battle.pads.push_back(pad);
        }
    }
}

// Who fights neither as Mario nor as the partner watches, and may act in the crowd (port/play_together.h).
const int WATCH_THROWS = 2;
const double WATCH_SECONDS = 40.0 / 60.0;
const paper_cut::Row s_WatchCrowd("watch_crowd", 1);

bool IsWatching(int seat) {
    if (s_Battle.hasSides) {
        return seat != s_Battle.sides[0] && seat != s_Battle.sides[1];
    }
    return seat != s_Battle.leader && seat != s_Battle.partner && seat != s_Battle.third;
}

void TakeWatch(u8 action, int from, bool isFromLeader) {
    if (!IsShared() || !coop::IsInTurn() || action >= PORT_WATCH_ACTIONS) {
        return;
    }
    if (isFromLeader) {
        // What a throw did is in the values that come before the next act.
        if (action < PORT_WATCH_GIFT) {
            coop::ActInCrowd(static_cast<coop::CrowdAct>(action));
        }
        return;
    }
    if (!IsLeader() || !IsWatching(from) || s_WatchCrowd == 0 || portLabOn("watch_crowd") == 0) {
        return;
    }
    const double now = GetTime();
    if (action < PORT_WATCH_GIFT) {
        if (now - s_Battle.watchedAt < WATCH_SECONDS) {
            return;
        }
        s_Battle.watchedAt = now;
        coop::ActInCrowd(static_cast<coop::CrowdAct>(action));
    } else if (s_Battle.watchThrows < WATCH_THROWS && s_Battle.watchTurn != g_BattleWork->m_Turn &&
               coop::ThrowFromCrowd(action == PORT_WATCH_ROCK)) {
        s_Battle.watchThrows++;
        s_Battle.watchTurn = g_BattleWork->m_Turn;
    } else {
        return;
    }
    Writer writer;
    writer.put(action);
    Say(STEP_WATCH, writer.bytes);
}

const int BEATS_IN_ACT = 200;
/** A beat by its act as well: a word may come before this game is in that act. */
int GetBeat(u32 act, int key) { return static_cast<int>(act % 1000000u) * BEATS_IN_ACT + key; }

void Take(const Room::Message& message) {
    Reader reader(message.bytes);
    const Step step = reader.get<Step>();
    const int leader = reader.get<u8>();
    const u32 id = reader.get<u32>();
    if (!reader.isGood) {
        return;
    }
    if (step == STEP_INVITE) {
        if (leader == message.from) {
            Writer writer;
            writer.put<u32>(id);
            const Bytes rest = reader.rest();
            writer.bytes.insert(writer.bytes.end(), rest.begin(), rest.end());
            s_Invite = writer.bytes;
            s_InviteFrom = message.from;
            s_InviteAt = GetTime();
            if (IsAboutToFight()) {
                // Said at once: he waits longer for one who comes than for an answer.
                Writer answer;
                answer.put(STEP_ACCEPT).put<u8>(static_cast<u8>(leader)).put<u32>(id);
                GetRoom().send(MESSAGE_BATTLE, answer.bytes, leader, true);
            }
        }
        return;
    }
    if (step == STEP_TOUCH) {
        const std::string map = reader.text();
        if (reader.isGood && leader == message.from) {
            s_TouchedAt[message.from] = GetTime();
            s_TouchedIn[message.from] = map;
        }
        return;
    }
    if (s_Battle.phase == PHASE_NONE || leader != s_Battle.leader || id != s_Battle.id) {
        if (step == STEP_LEAVE && message.from == s_InviteFrom) {
            s_InviteFrom = -1;
        }
        return;
    }
    const u32 bit = 1u << message.from;
    const bool isFromLeader = message.from == s_Battle.leader;
    switch (step) {
    case STEP_DECLINE:
        s_Battle.asked &= ~bit;
        s_Battle.accepted &= ~bit;
        s_Battle.lateAsked &= ~bit;  // (asked again after a while)
        break;
    case STEP_ACCEPT:
        s_Battle.accepted |= bit;
        break;
    case STEP_READY:
        s_Battle.ready |= bit;
        if (IsLeader() && (s_Battle.isModes || (s_Battle.lateAsked & bit) != 0) && !s_Battle.hasSides && (s_Battle.followers & bit) == 0 &&
            (s_Battle.phase == PHASE_SHARED || s_Battle.phase == PHASE_ALONE)) {
            s_Battle.joining |= bit;
        }
        break;
    case STEP_GO:
        if (isFromLeader && s_Battle.phase == PHASE_COMING) {
            const s8 partner = reader.get<s8>();
            s_Battle.partner = IsPartnerSeat(partner) ? partner : -1;
            s_Battle.seed = reader.get<u32>();
            if (const u32 act = reader.get<u32>(); reader.isGood && act > 0) {
                s_Battle.act = act - 1;  // (counted up before his first one)
                s_Battle.lateTurn = reader.get<s32>();
                s_Battle.lateValues = reader.block();
            }
            s_Battle.phase = PHASE_SHARED;
            BeginRows();
        }
        break;
    case STEP_AT:
        // (a number far ahead would let the leader go on for ever without waiting for him)
        if (const u32 act = reader.get<u32>(); reader.isGood && act <= s_Battle.act + 64) {
            s_Battle.reached[message.from] = act;
        }
        break;
    case STEP_ACT:
        if (isFromLeader) {
            const u32 act = reader.get<u32>();
            if (reader.isGood && IsNear(act)) {
                s_Battle.acts[act] = reader.rest();
            }
        }
        break;
    case STEP_COMMAND:
    case STEP_ACTION:
    case STEP_STYLISH: {
        Word word;
        word.act = reader.get<u32>();
        word.bytes = reader.rest();
        word.at = GetTime();
        if (!reader.isGood || !IsNear(word.act) || !IsFighting(message.from)) {
            break;
        }
        (step == STEP_COMMAND  ? s_Battle.commands
         : step == STEP_ACTION ? s_Battle.actions
                               : s_Battle.stylish)
            .push_back(word);
        break;
    }
    case STEP_ENEMY: {
        Word word;
        word.act = reader.get<u32>();
        word.bytes = reader.rest();
        word.at = GetTime();
        if (reader.isGood && IsNear(word.act) && message.from == s_ModeBattle.master && s_Battle.isModes) {
            s_Battle.enemies.push_back(word);
        }
        break;
    }
    case STEP_GUARD: {
        Word word;
        word.act = reader.get<u32>();
        const u8 row = reader.get<u8>();
        word.bytes = reader.rest();
        word.at = GetTime();
        if (!reader.isGood || !IsNear(word.act) || row > 2 || !IsFighting(message.from)) {
            break;
        }
        s_Battle.guards[row].push_back(word);
        break;
    }
    case STEP_MENU: {
        const u32 act = reader.get<u32>();
        MenuView view;
        if (reader.isGood && IsNear(act) && IsFighting(message.from) && UnpackMenu(&reader, &view)) {
            s_Battle.menu = view;
            s_Battle.menuAct = act;
        }
        break;
    }
    case STEP_BEAT:
    case STEP_VERDICT: {
        const u32 act = reader.get<u32>();
        const s32 key = reader.get<s32>();
        Battle::Half half;
        half.result = reader.get<u8>();
        half.presses = reader.get<u16>();
        // (one act has far fewer beats)
        if (!reader.isGood || !IsNear(act) || key < 1 || key >= BEATS_IN_ACT || half.result > 2 || half.presses > 999) {
            break;
        }
        if (step == STEP_VERDICT && isFromLeader) {
            s_Battle.verdicts[GetBeat(act, key)] = half.result;
        } else if (step == STEP_BEAT && IsLeader() && IsFighting(message.from)) {
            s_Battle.halves[message.from][GetBeat(act, key)] = half;
        }
        break;
    }
    case STEP_PING:
        s_Battle.pinged[message.from] = reader.get<s32>();
        s_Battle.pingedAt[message.from] = GetTime();
        break;
    case STEP_WATCH:
        TakeWatch(reader.get<u8>(), message.from, isFromLeader);
        break;
    case STEP_PAD:
        if (IsFighting(message.from)) {
            TakePads(reader);
        }
        break;
    case STEP_LEVEL_UP: {
        // One that isn't there would keep the cursor going to and fro for ever.
        const u8 choice = reader.get<u8>();
        s_Battle.levelUp = isFromLeader && reader.isGood && choice < LEVEL_UP_CHOICES ? choice : s_Battle.levelUp;
        break;
    }
    case STEP_OVER:
        if (isFromLeader) {
            s_Battle.isOver = true;
            s_Battle.result = reader.get<u8>();
        }
        break;
    case STEP_RESULT:
        if (isFromLeader && !IsLeader()) {
            // Kept until this game is back on the field as well.
            s_Coming.values = reader.block();
            s_Coming.map.clear();
        }
        break;
    case STEP_LEAVE:
        if (isFromLeader) {
            if (s_Battle.phase != PHASE_AFTER) {
                fprintf(stderr, "[online] battle: the leader goes on without this game\n");
                s_Battle.isMissed = s_Battle.isMissed || s_Battle.isLate;
                s_Battle.phase = PHASE_ALONE;
            }
        } else {
            s_Battle.followers &= ~bit;
            s_Battle.asked &= ~bit;
            s_Battle.accepted &= ~bit;
            s_Battle.joining &= ~bit;
            s_Battle.lateAsked |= bit;  // he has gone by himself: not called again
            s_Battle.partner = s_Battle.partner == message.from ? -1 : s_Battle.partner;
            s_Battle.third = s_Battle.third == message.from ? -1 : s_Battle.third;
        }
        break;
    default:
        break;
    }
}

// ---------------------------------------------------------------------------------------------------------------------
// Commands
// ---------------------------------------------------------------------------------------------------------------------

bool IsWeaponMenu(s32 kind) {
    return kind == seq::ACTCLASS_JUMP || kind == seq::ACTCLASS_HAMMER || kind == seq::ACTCLASS_ITEM ||
           kind == seq::ACTCLASS_SUPER_ACTION || kind == seq::ACTCLASS_PARTY_TECH;
}

/** Sets the menus as if the player had gone through them; false: this game doesn't have such a choice. */
bool TakeCommand(CommandWork* command, BTLUNIT* unit, const Bytes& bytes) {
    Reader reader(bytes);
    const s32 kind = reader.get<s32>();
    const bool isEnded = reader.get<u8>() != 0;
    const s32 operation = reader.get<s32>(), multiItem = reader.get<s32>(), monosiri = reader.get<s32>();
    const std::string party = reader.text();
    const s32 itemState = reader.get<s32>(), fp = reader.get<s32>();
    const std::string weapon = reader.text();
    const s32 slot = reader.get<s32>(), targetUnit = reader.get<s32>(), targetParts = reader.get<s32>();
    if (!reader.isGood || (kind == seq::ACTCLASS_OPERATION && operation == seq::ACT_OPERATION_CHANGE && !isEnded &&
                           !IsPartnerKind(party)) ||
        kind < seq::ACTCLASS_JUMP || kind > 11 || (!isEnded && (operation < 0 || operation > seq::ACT_OPERATION_WAKEUP) && kind == seq::ACTCLASS_OPERATION)) {
        return false;  // the game takes for granted that a change is to a partner
    }
    command->m_ActKind = kind;
    command->m_EventEnded = isEnded;
    command->m_OperationKind = operation;
    command->m_MultiItemKind = multiItem;
    command->m_MonosiriId = monosiri;
    command->m_ChangePartyKind = party;
    unit->m_MultiItemState = itemState;
    unit->m_Fp = std::max(fp, 0);
    if (IsWeaponMenu(kind) && !isEnded) {
        const s32 count = command->makeSelectWeaponTable(kind);
        s32 found = -1;
        for (s32 i = 0; i < count; i++) {
            const CommandWeapon& entry = command->m_Weapons[i];
            // Of several items of a kind the one in the same place of the pouch.
            if (entry.m_Weapon != nullptr && weapon == entry.m_Weapon->m_Name && (found < 0 || entry.m_ItemIndex == slot)) {
                found = i;
            }
        }
        if (found < 0) {
            return false;
        }
        GetMenuCursor(command, kind, unit)->m_Index = found;
        command->selectWeaponDecide(kind, found);
        WeaponTargetWork& targets = g_WeaponTargetWork;
        bool isFound = false;
        for (s32 i = 0; i < targets.m_TargetCount; i++) {
            const WeaponTarget& target = targets.m_Targets[targets.m_Order[i]];
            if (target.m_UnitId == targetUnit && target.m_PartsId == targetParts) {
                targets.m_Current = i;
                isFound = true;
            }
        }
        if (!isFound && targetUnit >= 0 && targets.m_Weapon != nullptr && (targets.m_Weapon->m_TargetFlags & data::WEAPON_TARGET_FLAG_SINGLE) != 0) {
            // He could reach it, so it is that one here as well, and never whoever happens to be first.
            BTLUNIT* const other = targetUnit < UNIT_MAX ? g_BattleWork->getUnit(targetUnit) : nullptr;
            if (other == nullptr || other->m_Parts == nullptr || other->getParts(targetParts) == nullptr) {
                return false;
            }
            fprintf(stderr, "[online] battle: unit %d is out of reach here (act %u): taken all the same\n", static_cast<int>(targetUnit), s_Battle.act);
            if (targets.m_TargetCount <= 0) {
                targets.m_TargetCount = 1;
                targets.m_Order[0] = 0;
            }
            targets.m_Current = 0;
            WeaponTarget& first = targets.m_Targets[targets.m_Order[0]];
            first.m_UnitId = targetUnit;
            first.m_PartsId = targetParts;
        }
    }
    command->m_State = COMMAND_STATE_DECIDED;
    return true;
}

Bytes PackCommand(CommandWork* command, const BTLUNIT* unit) {
    const s32 kind = command->m_ActKind;
    Writer writer;
    writer.put(kind).put<u8>(command->m_EventEnded ? 1 : 0).put(command->m_OperationKind);
    writer.put(command->m_MultiItemKind).put(command->m_MonosiriId).text(command->m_ChangePartyKind);
    writer.put(unit->m_MultiItemState).put(unit->m_Fp);
    s32 slot = -1, targetUnit = -1, targetParts = -1;
    std::string weapon;
    if (IsWeaponMenu(kind) && !command->m_EventEnded) {
        const CommandWeapon& entry =
            command->m_Weapons[GetMenuCursor(command, kind, const_cast<BTLUNIT*>(unit))->m_Index];
        weapon = entry.m_Weapon->m_Name;
        slot = entry.m_ItemIndex;
        const WeaponTargetWork& targets = g_WeaponTargetWork;
        if (targets.m_Current >= 0 && targets.m_Current < targets.m_TargetCount) {
            const WeaponTarget& target = targets.m_Targets[targets.m_Order[targets.m_Current]];
            targetUnit = target.m_UnitId;
            targetParts = target.m_PartsId;
        }
    }
    writer.text(weapon).put(slot).put(targetUnit).put(targetParts);
    return writer.bytes;
}

// ---------------------------------------------------------------------------------------------------------------------
// Buttons
// ---------------------------------------------------------------------------------------------------------------------

/** Sends this player's buttons while his unit attacks, each time they change. */
void TellPad(const BtlPad& pad) {
    PadFrame now;
    now.frame = static_cast<s32>(s_Battle.frame);
    now.hold = pad.m_Hold[0];
    now.trigger = pad.m_Trigger[0];
    now.stickX = std::clamp<s32>(pad.m_Data[0].stickX, -127, 127);
    now.stickY = std::clamp<s32>(pad.m_Data[0].stickY, -127, 127);
    const PadFrame& last = s_Battle.held;
    if (now.hold == last.hold && (now.trigger == 0 || now.trigger == last.trigger) &&
        abs(now.stickX - last.stickX) < STICK_STEP && abs(now.stickY - last.stickY) < STICK_STEP) {
        return;
    }
    s_Battle.held = now;
    Writer writer;
    writer.put<u8>(1).put(now.frame).put(now.hold).put(now.trigger);
    writer.put<s8>(static_cast<s8>(now.stickX)).put<s8>(static_cast<s8>(now.stickY));
    SayInAct(STEP_PAD, writer);
}

/** The controller of a player who isn't here, as far as it is known for this frame of the act. */
void PutPad(BtlPad* pad) {
    u32 trigger = 0;
    while (!s_Battle.pads.empty() && s_Battle.pads.front().frame <= static_cast<s32>(s_Battle.frame)) {
        s_Battle.held = s_Battle.pads.front();
        trigger |= s_Battle.held.trigger;
        s_Battle.pads.pop_front();
    }
    pad->m_Trigger[0] = trigger;
    pad->m_Hold[0] = s_Battle.held.hold;
    pad->m_Repeat[0] = 0;
    pad->m_Up[0] = 0;
    BtlPad::Data& data = pad->m_Data[0];
    data = BtlPad::Data();
    data.buttons = s_Battle.held.hold;
    data.stickX = s_Battle.held.stickX;
    data.stickY = s_Battle.held.stickY;
}

void ClearPad(BtlPad* pad) {
    pad->m_Data[0] = BtlPad::Data();
    pad->m_Trigger[0] = pad->m_Hold[0] = pad->m_Repeat[0] = pad->m_Up[0] = 0;
}

/** A level-up is the leader's to choose: the follower's cursor goes to the same place. */
void PutLevelUp(BtlPad* pad) {
    const s32 cursor = g_BattleWork->m_Command->m_LvupStatusCursor;
    const bool isPressed = s_Battle.isLevelUpPressed;
    ClearPad(pad);
    // One press in two frames.
    s_Battle.isLevelUpPressed = !isPressed;
    if (s_Battle.levelUp >= 0 && !isPressed) {
        pad->m_Trigger[0] = cursor < s_Battle.levelUp   ? BTLPAD_PAD_RIGHT
                            : cursor > s_Battle.levelUp ? BTLPAD_PAD_LEFT
                                                        : BTLPAD_A;
    }
}

// ---------------------------------------------------------------------------------------------------------------------
// Every frame
// ---------------------------------------------------------------------------------------------------------------------

/** He is in the battle no longer. Whoever was his unit's player before (the leader) has it again, with the menu as it stands. */
void Forget(int seat) {
    const u32 bit = 1u << seat;
    s_Battle.followers &= ~bit;
    s_Battle.asked &= ~bit;
    s_Battle.accepted &= ~bit;
    s_Battle.joining &= ~bit;
    s_Battle.entering &= ~bit;
    s_Battle.lateAsked &= ~bit;
    if (s_Battle.partner == seat || s_Battle.third == seat) {
        s_Battle.isCopying = false;
    }
    s_Battle.partner = s_Battle.partner == seat ? -1 : s_Battle.partner;
    s_Battle.third = s_Battle.third == seat ? -1 : s_Battle.third;
}

/** Whether nothing has been heard of a player for so long: his line is gone, or his phone shows something else. */
bool IsSilent(int seat, double seconds) {
    return seat >= 0 && seat < MAX_PLAYERS && seat != GetOwnSeat() && GetTime() - s_Battle.heardAt[seat] > seconds;
}

/** Leaves out the followers who are not in the room any more, and ends it when the leader isn't. */
void CheckRoster() {
    if (!IsRoomSame()) {
        if (s_Battle.phase != PHASE_ALONE && s_Battle.phase != PHASE_AFTER) {
            GoAlone("the room has another host");
        }
        return;
    }
    for (int seat = 0; seat < MAX_PLAYERS; seat++) {
        const Player& player = GetRoom().getPlayer(seat);
        if (player.isConnected && !player.isAway) {
            s_Battle.heardAt[seat] = GetTime();
        }
        // (a game that was closed and started again has its place in the room, but knows nothing of the battle: CallLate calls it in)
        const bool isSame = player.id == s_Battle.ids[seat];
        if (GetRoom().isInRoom() && (seat == GetOwnSeat() || (player.isHere && isSame))) {
            continue;
        }
        s_Battle.ids[seat] = player.id;
        s_Battle.ready &= ~(IsLeader() ? 1u << seat : 0u);
        s_Battle.reached[seat] = 0;
        Forget(seat);
        if (seat == s_Battle.leader && s_Battle.phase != PHASE_ALONE && s_Battle.phase != PHASE_AFTER) {
            GoAlone("the leader is gone");
        }
    }
}

void UpdateLeader() {
    if (!IsLeader()) {
        return;  // (a follower knows of no others, and would fight on alone)
    }
    if (IsShared() && s_Battle.followers == 0) {
        s_Battle.phase = PHASE_ALONE;
    }
    if (!IsShared() || g_BattleWork == nullptr || !tools::IsInBattle()) {
        return;
    }
    if (!s_Battle.hasSides && g_BattleWork->m_SeqStage == BATTLE_STAGE_TURN && g_BattleWork->m_SeqMove == BTLSEQ_MOVE_ACT &&
        g_BattleWork->m_SeqAct == BTLSEQ_ACT_COMMAND_INPUT) {
        // Everybody waits for a choice: not for ever for one who can't make it.
        const int seat = GetSeatOf(GetActing());
        if (seat != GetOwnSeat() && IsSilent(seat, GetRoom().getPlayer(seat).isAway ? ACT_SECONDS : BACK_SECONDS)) {
            fprintf(stderr, "[online] battle: player %d doesn't choose in act %u\n", seat + 1, s_Battle.act);
            Say(STEP_LEAVE, Bytes(), seat);
            Forget(seat);
        }
    }
    if (!s_Battle.isOverTold && g_BattleWork->m_SeqStage == BATTLE_STAGE_END &&
        g_BattleWork->m_SeqEnd > BTLSEQ_END_JUDGE_RESULT) {
        s_Battle.isOverTold = true;
        const s32 result = g_BattleWork->m_FieldBattleInfo->m_Result;
        Say(STEP_OVER, Bytes(1, result == BATTLERESULT_WIN    ? OVER_WON
                                : result == BATTLERESULT_LOSE ? OVER_LOST
                                                              : OVER_ESCAPED));
    }
    if (s_Battle.isOverTold && !s_Battle.isLevelUpTold && g_BattleWork->m_SeqEnd == BTLSEQ_END_LEVEL_UP_JUMP_WAIT) {
        s_Battle.isLevelUpTold = true;
        Say(STEP_LEVEL_UP, Bytes(1, static_cast<u8>(g_BattleWork->m_Command->m_LvupStatusCursor)));
    }
}

void Leave() {
    if (s_Battle.phase == PHASE_NONE) {
        return;
    }
    if (s_Battle.isModes) {
        s_Battle = Battle();  // (the mode gives everybody his own file back)
        return;
    }
    GiveSetBack();
    if (IsLeader()) {
        for (int seat = 0; seat < MAX_PLAYERS; seat++) {
            if ((s_Battle.lateAsked & ~s_Battle.followers & (1u << seat)) != 0) {
                Say(STEP_LEAVE, Bytes(), seat);  // (he is still on the way)
            }
        }
        // Also to those who fought on alone: their coins and items are to be the leader's again.
        Writer writer;
        writer.block(PackParty(false));
        Say(STEP_RESULT, writer.bytes);
        s_Battle = Battle();
        return;
    }
    if (s_Battle.phase != PHASE_AFTER) {
        if (s_Battle.phase == PHASE_SHARED && !s_Battle.isOver) {
            Say(STEP_LEAVE, Bytes());
        }
        s_Battle.phase = PHASE_AFTER;
        s_Battle.since = GetTime();
        TakeOwnValues();
    }
    const bool isLeaderHere = GetRoom().isInRoom() && IsRoomSame() && GetRoom().getPlayer(s_Battle.leader).isHere;
    if (s_Coming.map.empty()) {
        TakeResult(s_Coming.values);
    } else if (!isLeaderHere || !(IsWorldShared() || IsWalk()) || GetTime() - s_Battle.since > AFTER_SECONDS) {
        TakeResult(Bytes());
    }
}

tools::Task s_Task([] {
    static const bool s_IsListening = [] {
        Listen(MESSAGE_BATTLE, Take);
        return true;
    }();
    (void)s_IsListening;
    if (tools::IsFieldFree()) {
        s_FreeAt = GetTime();
    }
    static bool s_WasBattle = false;
    const bool isBattle = tools::IsInGame() && wld::fld::g_Manager->isBattle();
    if (isBattle && !s_WasBattle) {
        s_IsFieldBattle = GetTime() - s_FreeAt < FREE_SECONDS;
        if (IsAboutToFight()) {
            Writer writer;
            writer.put(STEP_TOUCH).put<u8>(static_cast<u8>(GetOwnSeat())).put<u32>(0).text(GetMapName());
            GetRoom().send(MESSAGE_BATTLE, writer.bytes, EVERYONE, true);
        }
    }
    s_WasBattle = isBattle;
    s_IsRoomWalk = s_IsRoomWalk && features::IsModeOn();  // (one that was left in the middle of a room)
    AnswerInvite();
    if (s_Battle.phase == PHASE_NONE) {
        return;
    }
    if (!tools::IsInGame()) {
        // Back at the title: the file with this player's own values is loaded anew.
        s_OwnValues.clear();
        s_Battle = Battle();
        return;
    }
    CheckRoster();
    UpdateLeader();
    if (s_Battle.isModes) {
        if (!features::IsModeOn() || (!tools::IsInBattle() && s_Battle.act > 0)) {
            Leave();
        }
        return;
    }
    // A battle that didn't begin at all is over as well.
    const bool isBeginning = s_Battle.phase == PHASE_COMING && !tools::IsInBattle() && GetTime() - s_Battle.since < GO_SECONDS;
    // (after a boss the leader's scene goes on, and is seen here at once)
    const bool isBack = tools::IsFieldFree() || (!tools::IsInBattle() && !tools::IsLoadingMap() && (GetWatchedScene() >= 0 || IsRiding()) && s_Battle.act > 0);
    if (isBack || (s_Battle.phase == PHASE_AFTER && !tools::IsInBattle())) {
        if (!isBeginning || s_Battle.phase == PHASE_AFTER) {
            Leave();
        }
    }
});

bool IsTarget(const BTLUNIT* unit) {
    return unit != nullptr && unit->m_Belong == unit::BTL_BELONG_MONSTER && unit->m_Hp > 0 &&
           (unit->m_Attribute & (unit::UNITATTR_Hide | unit::UNITATTR_Trans)) == 0;
}

/** Each click points at the enemy after the last one; after a while without a click it begins with the first again. */
void UpdatePings() {
    if (!IsShared() || !tools::IsInBattle() || portPingsOn() == 0 || !GetControls().isPingPressed) {
        return;
    }
    const int seat = GetOwnSeat();
    const double now = GetTime();
    const s32 last = now - s_Battle.pingedAt[seat] < PING_SECONDS ? s_Battle.pinged[seat] : -1;
    for (s32 i = 1; i <= UNIT_MAX; i++) {
        const s32 id = (last + i) % UNIT_MAX;
        if (IsTarget(g_BattleWork->m_Units[id])) {
            s_Battle.pinged[seat] = id;
            s_Battle.pingedAt[seat] = now;
            Writer writer;
            writer.put(id);
            Say(STEP_PING, writer.bytes);
            return;
        }
    }
}
tools::Task s_PingTask(UpdatePings);

/** A watcher's own buttons do in the crowd what the keys on the picture do. */
tools::Task s_WatchTask([] {
    if (!portWatchCrowdMine()) {
        return;
    }
    const u32 pressed = hid::g_Manager != nullptr ? hid::g_Manager->m_Pads.m_JoyPad.m_Trigger : 0;
    const u32 buttons[PORT_WATCH_ACTIONS] = {hid::PAD_A, hid::PAD_B, hid::PAD_X, hid::PAD_Y, hid::PAD_L, hid::PAD_R};
    for (int action = 0; action < PORT_WATCH_ACTIONS; action++) {
        if ((pressed & buttons[action]) != 0) {
            portWatchCrowdAct(action);
        }
    }
});

void DrawPings(hud::Canvas& canvas) {
    for (int seat = 0; seat < MAX_PLAYERS; seat++) {
        const BTLUNIT* unit = g_BattleWork->getUnit(s_Battle.pinged[seat]);
        const f32 age = static_cast<f32>(GetTime() - s_Battle.pingedAt[seat]);
        if (age > PING_SECONDS || !IsTarget(unit)) {
            continue;
        }
        const math::Vec3& foot = unit->m_Position;
        hud::Point point;
        if (hud::ProjectBattle(math::Vec3(foot.get_x(), foot.get_y() + static_cast<f32>(unit->m_Height), foot.get_z()),
                               &point)) {
            DrawPlayersArrow(canvas, point, age, seat);
        }
    }
}

hud::Painter s_Painter([](hud::Canvas& canvas) {
    if (pce::paper_cut::IsPageOpen()) {
        return;
    }
    if (!IsShared() || g_BattleWork == nullptr || !tools::IsInBattle() || g_BattleWork->m_SeqStage != BATTLE_STAGE_TURN) {
        return;
    }
    DrawPings(canvas);
    const BTLUNIT* unit = GetActing();
    if (g_BattleWork->m_SeqMove != BTLSEQ_MOVE_ACT) {
        return;
    }
    if (s_Battle.isWaiting && GetTime() - s_Battle.waitsSince > 1.0) {
        canvas.text(hud::WIDTH * 0.5f, 90.0f, hud::GetText("ONLINE_BATTLE_WAIT"),
                    {.size = 34, .align = hud::ALIGN_CENTER, .outline = hud::INK});
    } else if (IsOthers(unit) && g_BattleWork->m_SeqAct == BTLSEQ_ACT_COMMAND_INPUT) {
        const int seat = GetSeatOf(unit);
        // (in a fight of two sides the other side's bar lies there)
        canvas.text(hud::WIDTH * 0.5f, s_Battle.hasSides ? 172.0f : 90.0f, hud::GetText("ONLINE_BATTLE_CHOOSES", {GetShownName(seat)}),
                    {.size = 34, .color = GetSeatColor(seat), .align = hud::ALIGN_CENTER, .outline = hud::INK});
    }
});

/** Waits for the others before the curtain, as the leader. */
bool LeaderWaits() {
    const double time = GetTime() - s_Battle.since;
    const u32 silent = s_Battle.asked & ~s_Battle.accepted;
    const u32 coming = s_Battle.accepted & ~s_Battle.ready;
    if ((silent != 0 && time < ANSWER_SECONDS) || (coming != 0 && time < (s_Battle.isModes ? MODE_SECONDS : ARRIVAL_SECONDS))) {
        return true;
    }
    s_Battle.followers = s_Battle.accepted & s_Battle.ready;
    if (s_Battle.followers == 0) {
        GoAlone("nobody came");
        return false;
    }
    DealFighters();
    s_Battle.phase = PHASE_SHARED;
    Writer writer;
    writer.put<s8>(static_cast<s8>(s_Battle.partner)).put<u32>(s_Battle.seed).put<u32>(0);
    BeginRows();
    for (int seat = 0; seat < MAX_PLAYERS; seat++) {
        if ((s_Battle.followers & (1u << seat)) != 0) {
            Say(STEP_GO, writer.bytes, seat);
        } else if ((s_Battle.asked & (1u << seat)) != 0) {
            Say(STEP_LEAVE, Bytes(), seat);
        }
    }
    return false;
}

/**
 * The leader, before the first act of a turn: whoever has come to a mode's battle since it began comes in with it. In his game
 * the battle is at its own first turn, so there the same side is about to act and nobody has yet.
 */
void LetIn() {
    const bool isNewTurn = s_Battle.begunTurn != g_BattleWork->m_Turn;
    s_Battle.begunTurn = g_BattleWork->m_Turn;
    if (!isNewTurn || s_Battle.joining == 0 || !IsRoomSame() || g_BattleWork->m_Phase != seq::BTLSEQ_PHASE_PLAYER) {
        return;
    }
    s_Battle.phase = PHASE_SHARED;
    for (int seat = 0; seat < MAX_PLAYERS; seat++) {
        const u32 bit = 1u << seat;
        if ((s_Battle.joining & bit) == 0 || !GetRoom().getPlayer(seat).isHere) {
            continue;
        }
        s_Battle.followers |= bit;
        s_Battle.entering |= bit;
        s_Battle.lateAsked &= ~bit;
        s_Battle.reached[seat] = 0;
        Writer writer;
        writer.put<s8>(static_cast<s8>(s_Battle.partner)).put<u32>(s_Battle.seed).put<u32>(s_Battle.act + 1).put<s32>(g_BattleWork->m_Turn);
        writer.block(s_Battle.isModes && s_ModeBattle.pack != nullptr ? s_ModeBattle.pack() : Bytes());
        Say(STEP_GO, writer.bytes, seat);
        fprintf(stderr, "[online] battle: player %d comes in at turn %d\n", seat + 1, g_BattleWork->m_Turn);
    }
    s_Battle.joining = 0;
}

/** The leader: whoever is on the map now, and was not when the battle began, is called into it (docs/STATE_SYNC.md, 1462). */
void CallLate() {
    const double now = GetTime();
    if (!IsLeader() || s_Battle.isModes || s_OwnInvite.empty() || now < s_Battle.lateAt || !IsRoomSame() || !IsWanted() ||
        (s_Battle.phase != PHASE_SHARED && s_Battle.phase != PHASE_ALONE) || s_Battle.isOverTold || !tools::IsInBattle() ||
        g_BattleWork == nullptr || g_BattleWork->m_SeqStage != BATTLE_STAGE_TURN) {
        return;
    }
    s_Battle.lateAt = now + LATE_LOOK_SECONDS;
    for (int seat = 0; seat < MAX_PLAYERS; seat++) {
        const u32 bit = 1u << seat;
        const Player& player = GetRoom().getPlayer(seat);
        if (seat == GetOwnSeat() || ((s_Battle.followers | s_Battle.lateAsked) & bit) != 0 || !player.isConnected || player.isAway) {
            continue;
        }
        Invite invite;
        if (!invite.unpack(s_OwnInvite) || GetFigureMap(seat) != invite.map || IsOnOtherFloor(seat)) {
            continue;
        }
        const BTLUNIT* const partner = g_BattleWork->getParty();
        invite.party = partner != nullptr ? partner->m_Kind : invite.party;
        invite.isLate = true;
        // Nobody has struck first any more: in his game the battle is to stand still at the first turn.
        invite.type = ENCOUNTTYPE_NORMAL;
        invite.mode = 0;
        s_Battle.lateAsked |= bit;
        fprintf(stderr, "[online] battle: player %d is called into it\n", seat + 1);
        Say(STEP_INVITE, invite.pack(), seat);
    }
}

/** The act that is about to begin. */
void BeginAct() {
    s_Battle.isWaiting = false;
    s_Battle.isStateTaken = false;
    s_Battle.isAttacking = false;
    s_Battle.frame = 0.0f;
    s_Battle.held = PadFrame();
    s_Battle.resultSince = 0.0;
    s_Battle.beatSince.clear();
    s_Battle.isCopying = s_Battle.isCopyShut = false;
    s_Battle.menuWait = 0;
    BeginRows();
}

tools::Task s_LateTask(CallLate);

}  // namespace

void PrepareModeBattle(const ModeBattle& battle) {
    s_ModeBattle = battle;
    s_HasModeBattle = true;
}

void DropModeBattle() {
    s_HasModeBattle = false;
    if (s_Battle.isModes) {
        s_Battle = Battle();
    }
}

bool IsModeBattle() { return s_Battle.isModes && s_Battle.phase != PHASE_ALONE; }

bool IsModeBattleAbandoned() { return s_Battle.isModes && s_Battle.phase == PHASE_ALONE; }

void TellTeamBeat(int key, int result, int presses) {
    Battle::Half half;
    half.result = std::clamp(result, 0, 2);
    half.presses = std::clamp(presses, 0, 999);
    s_Battle.halves[GetOwnSeat()][GetBeat(s_Battle.act, key)] = half;
    if (!IsLeader()) {
        Writer writer;
        writer.put<s32>(key).put<u8>(static_cast<u8>(half.result)).put<u16>(static_cast<u16>(half.presses));
        SayInAct(STEP_BEAT, writer);
    }
}

bool TakeTeamBeat(int key, const int (&seats)[2], int good, int perfect, int* result) {
    const int beat = GetBeat(s_Battle.act, key);
    const auto known = s_Battle.verdicts.find(beat);
    if (known != s_Battle.verdicts.end()) {
        *result = known->second;
        return true;
    }
    const double now = GetTime();
    const double since = s_Battle.beatSince.emplace(beat, now).first->second;
    if (!IsLeader()) {
        if (now - since > LEADER_SECONDS) {
            GoAlone("no word of a duo move's beat");
        }
        return false;
    }
    const bool isMash = seats[1] >= 0, isLate = now - since > BEAT_SECONDS;
    int presses = 0, one = 0;
    for (int i = 0; i < 2; i++) {
        if (seats[i] < 0 || seats[i] >= MAX_PLAYERS || (i == 1 && seats[1] == seats[0])) {
            continue;
        }
        const auto half = s_Battle.halves[seats[i]].find(beat);
        if (half == s_Battle.halves[seats[i]].end()) {
            if (!isLate) {
                return false;
            }
            fprintf(stderr, "[online] battle: player %d's half of beat %d never came: a miss\n", seats[i] + 1, key);
            continue;
        }
        presses += half->second.presses;
        one = half->second.result;
    }
    *result = !isMash ? one : presses >= perfect ? 2 : presses >= good ? 1 : 0;
    s_Battle.verdicts[beat] = *result;
    fprintf(stderr, "[online] battle: act %u, beat %d: %d\n", s_Battle.act, key, *result);
    Writer writer;
    writer.put<s32>(key).put<u8>(static_cast<u8>(*result)).put<u16>(static_cast<u16>(std::min(presses, 999)));
    SayInAct(STEP_VERDICT, writer);
    return true;
}

int GetBattleSeat(const BTLUNIT* unit) { return IsShared() ? GetSeatOf(unit) : -1; }

int GetEnemiesSeat() {
    const int seat = s_Battle.isModes && IsShared() ? s_ModeBattle.master : -1;
    // (a follower knows only that the player is in the room)
    const bool isIn = seat >= 0 && (seat == GetOwnSeat() || (IsLeader() ? (s_Battle.followers & (1u << seat)) != 0 : GetRoom().getPlayer(seat).isHere));
    return isIn ? seat : -1;
}

void TellEnemyChoice(const Bytes& move) {
    Writer writer;
    writer.bytes = move;
    SayInAct(STEP_ENEMY, writer);
}

EnemyChoice TakeEnemyChoice(Bytes* move) {
    Word word;
    if (GetEnemiesSeat() < 0) {
        s_Battle.masterSince = 0.0;
        return ENEMY_NONE;
    }
    if (TakeWord(&s_Battle.enemies, &word)) {
        s_Battle.masterSince = 0.0;
        *move = word.bytes;
        return ENEMY_CHOSEN;
    }
    const double now = GetTime();
    s_Battle.masterSince = s_Battle.masterSince == 0.0 ? now : s_Battle.masterSince;
    if (now - s_Battle.masterSince > MASTER_SECONDS) {
        s_Battle.masterSince = 0.0;
        return ENEMY_NONE;
    }
    return ENEMY_WAIT;
}

u32 GetModeBattleSeats() { return s_Battle.isModes && IsLeader() ? s_Battle.followers : 0; }

void SetRoomWalk(bool isOn) { s_IsRoomWalk = isOn; }
bool IsRoomWalk() { return IsWalk(); }

bool IsBattleShared() { return IsShared(); }
bool IsInOthersBattle() { return s_Battle.phase != PHASE_NONE && !IsLeader(); }

}  // namespace online
}  // namespace pce

using namespace pce::online;
using namespace wld::btl;

bool pce_SharedBattleMeets() {
    if (s_HasModeBattle || !IsAboutToFight() || TakeOthersBattle()) {
        return false;
    }
    // (his word can still be on its way; with none this game begins its own battle, as before)
    return IsMetByEarlier();
}

void pce_SharedBattleBegins(FieldBattleInfo* info) {
    if (s_HasModeBattle) {
        s_HasModeBattle = false;
        Reset(0, s_ModeBattle.id);
        s_Battle.isModes = true;
        s_Battle.hasSides = s_ModeBattle.hasSides;
        s_Battle.seed = s_ModeBattle.seed;
        std::copy(std::begin(s_ModeBattle.seats), std::end(s_ModeBattle.seats), std::begin(s_Battle.sides));
        s_Battle.phase = IsLeader() ? PHASE_CALLING : PHASE_COMING;
        for (int seat = 1; IsLeader() && seat < MAX_PLAYERS; seat++) {
            s_Battle.accepted |= GetRoom().getPlayer(seat).isHere ? 1u << seat : 0;
        }
        s_Battle.accepted &= ~s_ModeBattle.absent;
        s_Battle.asked = s_Battle.accepted;
        BeginRows();
        return;
    }
    if (s_Battle.phase == PHASE_COMING) {
        info->m_PartyKind = s_Coming.party;
        for (int i = 0; i < 8 && info->m_SetData != nullptr; i++) {
            info->m_SetData->m_PossessionItem[i] = s_Coming.items[i];
        }
        if (info->m_SetData != nullptr) {
            // The same people in the seats: how many of each kind come was drawn when each game made its map.
            info->m_SetData->m_AudienceMode = s_Coming.audience[0];
            std::copy(s_Coming.audience + 1, s_Coming.audience + 15, info->m_SetData->m_AudienceKindNum);
        }
        BeginRows();
        return;
    }
    if (s_Battle.phase != PHASE_NONE || !IsWanted() || info->m_SetData == nullptr || info->m_SetData->m_Group == nullptr ||
        pouch::g_PouchData->side != pouch::SIDE_MARIO) {
        return;
    }
    const pouch::EncountEntry& entry = pouch::g_PouchData->encount.entry;
    wld::fld::npc::Npc* npc = entry.handle.get();
    const std::string map = GetMapName();
    if (npc == nullptr) {
        return;
    }
    Invite invite;
    invite.map = map;
    invite.npc = npc->m_Name;
    invite.group = info->m_SetData->m_Group->m_Id;
    invite.party = info->m_PartyKind;
    invite.type = entry.type;
    invite.mode = entry.attackMode;
    invite.flag = entry.flag;
    for (int i = 0; i < 8; i++) {
        invite.items[i] = info->m_SetData->m_PossessionItem[i];
    }
    if (!IsWalk()) {
        TellChangesNow();
    }
    invite.values = PackParty(false);
    invite.isStory = !s_IsFieldBattle;
    invite.walk = IsWalk() ? 1 : 0;
    invite.seed = math::g_RandomDevice();
    invite.setFlags = info->m_SetData->m_Flags;
    invite.rule[0] = info->m_SetData->m_RuleType;
    invite.rule[1] = info->m_SetData->m_RuleParam0;
    invite.rule[2] = info->m_SetData->m_RuleParam1;
    invite.audience[0] = info->m_SetData->m_AudienceMode;
    for (int i = 0; i < 14; i++) {
        invite.audience[i + 1] = std::clamp(info->m_SetData->m_AudienceKindNum[i], 0, 200);
    }
    Reset(GetOwnSeat(), ++s_LastId);
    s_OwnInvite = invite.pack();
    for (int seat = 0; seat < MAX_PLAYERS; seat++) {
        if (seat != GetOwnSeat() && GetRoom().getPlayer(seat).isHere && !map.empty() && GetFigureMap(seat) == map && !IsOnOtherFloor(seat)) {
            s_Battle.asked |= 1u << seat;
            Say(STEP_INVITE, invite.pack(), seat);
        }
    }
    if (s_Battle.asked != 0) {
        s_Battle.phase = PHASE_CALLING;
        s_Battle.seed = invite.seed;
        BeginRows();
    } else {
        s_Battle.phase = PHASE_ALONE;  // until somebody comes
        s_Battle.seed = invite.seed;
    }
}

bool pce_SharedBattleWaits() {
    if (s_Battle.phase == PHASE_CALLING) {
        return LeaderWaits();
    }
    if (s_Battle.phase != PHASE_COMING) {
        return false;
    }
    if ((s_Battle.ready & 1) == 0 || ((s_Battle.isModes || s_Battle.isLate) && GetTime() - s_Battle.readyAt > READY_SECONDS)) {
        s_Battle.ready |= 1;
        s_Battle.readyAt = GetTime();
        Say(STEP_READY, Bytes(), s_Battle.leader);
    }
    if (GetTime() - s_Battle.since > (s_Battle.isLate ? LATE_SECONDS : s_Battle.isModes ? (s_ModeBattle.isLate ? LATE_SECONDS : MODE_SECONDS) : GO_SECONDS)) {
        GoAlone("no word from the leader");
        return false;
    }
    return true;
}

bool pce_SharedActWaits(unit::BTLUNIT* unit) {
    if (s_Battle.isMissed) {
        s_Battle.isOver = true;
        s_Battle.result = OVER_ESCAPED;
        FinishBattle();
        return true;
    }
    if (IsLeader() && !s_Battle.isWaiting && (s_Battle.phase == PHASE_SHARED || s_Battle.phase == PHASE_ALONE)) {
        LetIn();
    }
    if (!IsShared()) {
        return false;
    }
    if (!s_Battle.isWaiting) {
        s_Battle.isWaiting = true;
        s_Battle.waitsSince = GetTime();
        s_Battle.act++;
        if (!IsLeader()) {
            Writer writer;
            writer.put<u32>(s_Battle.act);
            Say(STEP_AT, writer.bytes, s_Battle.leader);
        }
    }
    const double time = GetTime() - s_Battle.waitsSince;
    if (IsLeader()) {
        for (int seat = 0; seat < MAX_PLAYERS; seat++) {
            const u32 bit = 1u << seat;
            if ((s_Battle.followers & bit) == 0 || s_Battle.reached[seat] >= s_Battle.act) {
                s_Battle.entering &= ~bit;
                continue;
            }
            const Player& player = GetRoom().getPlayer(seat);
            const double most = (s_Battle.entering & bit) != 0 ? ENTRY_SECONDS : ACT_SECONDS;
            const bool isLost = player.isHere && !player.isConnected;
            if (isLost) {
                s_Battle.lostAt[seat] = GetTime();
            }
            // (one whose line is back has as long for the act from then on: his word is still on its way)
            const double since = isLost ? s_Battle.waitsSince : std::max(s_Battle.waitsSince, s_Battle.lostAt[seat]);
            if (GetTime() - since < (player.isAway ? 0.0 : isLost ? BACK_SECONDS : most)) {
                return true;
            }
            fprintf(stderr, "[online] battle: player %d didn't come to act %u\n", seat + 1, s_Battle.act);
            Say(STEP_LEAVE, Bytes(), seat);
            s_Battle.followers &= ~bit;
            s_Battle.partner = s_Battle.partner == seat ? -1 : s_Battle.partner;
            s_Battle.third = s_Battle.third == seat ? -1 : s_Battle.third;
        }
        DealFighters();
        s_Battle.seed = s_Battle.seed * 1664525u + 1013904223u;
        Writer writer;
        writer.bytes = PackState(unit);
        SayInAct(STEP_ACT, writer);
        BeginAct();
        return false;
    }
    if (s_Battle.isStateTaken) {
        if (IsAnyFalling()) {
            return true;
        }
        BeginAct();
        return false;
    }
    const auto word = s_Battle.acts.find(s_Battle.act);
    if (word == s_Battle.acts.end()) {
        if (s_Battle.isOver) {
            FinishBattle();
            return true;
        }
        if (time > LEADER_SECONDS) {
            GoAlone("no word from the leader");
            return false;
        }
        return true;
    }
    const Bytes state = word->second;
    const bool isLate = s_Battle.lateTurn >= 0;
    if (isLate) {
        g_BattleWork->m_Turn = s_Battle.lateTurn;
        s_Battle.lateTurn = -1;
    }
    s_Battle.acts.erase(s_Battle.acts.begin(), s_Battle.acts.upper_bound(s_Battle.act));
    if (!TakeState(state)) {
        GoAlone("the battles differ");  // (whoever has just come in is out again: it is the others' fight)
        return s_Battle.isMissed;
    }
    s_Battle.isLate = false;
    if (isLate && s_Battle.isModes && s_ModeBattle.take != nullptr && !s_Battle.lateValues.empty()) {
        Reader values(s_Battle.lateValues);
        s_ModeBattle.take(values);
    }
    s_Battle.stateTakenAt = GetTime();
    if (IsAnyFalling()) {
        s_Battle.isStateTaken = true;  // (what the others do meanwhile is kept by its act)
        return true;
    }
    BeginAct();
    // It may be another unit's act now: the game looks up whose it is after this.
    return false;
}

/** Whether the menu goes on here as a copy of the one that its player has open. In a battle of two sides each keeps his to himself. */
static bool CopiesMenu(CommandWork* command) {
    const AudienceWork* const audience = g_BattleWork->m_Audience;
    // What the crowd of this game does would choose for him.
    const bool hasPresent = audience->m_PresentItem != nullptr && static_cast<u32>(audience->m_PresentTargetId + 1) <= 0x40 &&
                            strcmp(audience->m_PresentItem, "ITEM_NULL") != 0;
    const bool isDisturbed = hasPresent || (audience->m_BaseFlags & audience::BATTLE_AUDIENCEBASE_FLAG_COMMAND_CANCEL) != 0;
    if (s_Battle.hasSides || s_Battle.isCopyShut || s_Battle.menuAct != s_Battle.act || isDisturbed) {
        return false;
    }
    command->m_EventStarted = 0;  // (a list would take its entry by itself)
    s_Battle.isCopying = true;
    return true;
}

bool pce_IsCopiedMenu() { return IsShared() && s_Battle.isCopying; }

bool pce_DropCopiedCommand(CommandWork* command) {
    if (!IsShared() || !IsOthers(GetActing()) || s_Battle.commandAct == s_Battle.act) {
        return false;
    }
    fprintf(stderr, "[online] battle: the copied menu chose by itself (act %u): not taken\n", s_Battle.act);
    CloseMenu(command);
    s_Battle.isCopying = false;
    s_Battle.isCopyShut = true;
    return true;
}

bool pce_SharedCommandWaits(CommandWork* command) {
    if (!IsShared()) {
        return false;
    }
    unit::BTLUNIT* unit = GetActing();
    if (!IsOthers(unit) || command->m_State == COMMAND_STATE_DECIDED) {
        return false;
    }
    Word word;
    const bool isSoon = !s_Battle.commands.empty() && s_Battle.commands.front().act == s_Battle.act &&
                        GetTime() - s_Battle.commands.front().at < COMMAND_DELAY;
    if (isSoon || !TakeWord(&s_Battle.commands, &word)) {
        return !CopiesMenu(command);
    }
    if (s_Battle.isCopying) {
        CloseMenu(command);
        s_Battle.isCopying = false;
    }
    s_Battle.commandAct = s_Battle.act;
    if (!TakeCommand(command, unit, word.bytes)) {
        // From the menu on, as if nobody else were there.
        command->m_State = COMMAND_STATE_START;
        GoAlone("a command that is unknown here");
    }
    return false;
}

void pce_TellSharedCommand(CommandWork* command) {
    const unit::BTLUNIT* unit = GetActing();
    if (IsOwn(unit)) {
        Writer writer;
        writer.bytes = PackCommand(command, unit);
        SayInAct(STEP_COMMAND, writer);
    }
}

void pce_SharedPad(BtlPad* pad) {
    if (!IsShared() || g_BattleWork == nullptr) {
        return;
    }
    if (g_BattleWork->m_SeqStage == BATTLE_STAGE_END) {
        if (!IsLeader() && g_BattleWork->m_SeqEnd == BTLSEQ_END_LEVEL_UP_SELECT) {
            PutLevelUp(pad);
        }
        return;
    }
    if (g_BattleWork->m_SeqStage != BATTLE_STAGE_TURN || g_BattleWork->m_SeqMove != BTLSEQ_MOVE_ACT) {
        return;
    }
    const unit::BTLUNIT* unit = GetActing();
    const bool isOthers = IsOthers(unit);
    if (g_BattleWork->m_SeqAct == BTLSEQ_ACT_COMMAND_INPUT) {
        s_Battle.isAttacking = false;
        // The audience's presents stay out of it, and so does the strike at who throws them.
        pad->m_Trigger[0] &= ~BTLPAD_X;
        if (isOthers) {
            ClearPad(pad);
            if (s_Battle.isCopying && --s_Battle.menuWait <= 0) {
                pad->m_Trigger[0] = pad->m_Repeat[0] = GetMenuKey(g_BattleWork->m_Command, GetActing(), s_Battle.menu);
                s_Battle.menuWait = pad->m_Trigger[0] != 0 ? MENU_KEY_FRAMES : 0;
            }
        } else if (IsOwn(unit) && !s_Battle.hasSides && GetTime() - s_Battle.menuToldAt > MENU_SECONDS) {
            const MenuView view = ReadMenu(g_BattleWork->m_Command, GetActing());
            if (view.state != COMMAND_STATE_START && view.state < COMMAND_STATE_DECIDED && (s_Battle.toldMenuAct != s_Battle.act || !(view == s_Battle.toldMenu))) {
                s_Battle.toldMenu = view;
                s_Battle.toldMenuAct = s_Battle.act;
                s_Battle.menuToldAt = GetTime();
                Writer writer;
                PackMenu(view, &writer);
                SayInAct(STEP_MENU, writer);
            }
        }
    } else if (g_BattleWork->m_SeqAct == BTLSEQ_ACT_ATTACK_WAIT) {
        if (!s_Battle.isAttacking) {
            s_Battle.isAttacking = true;
            s_Battle.frame = 0.0f;
            s_Battle.held = PadFrame();
        }
        if (isOthers) {
            if (IsSilent(GetSeatOf(unit), RELEASE_SECONDS)) {
                s_Battle.held = PadFrame();
            }
            PutPad(pad);
        } else if (IsOwn(unit)) {
            TellPad(*pad);
        }
        s_Battle.frame += pouch::g_PouchData->fieldTimeStep;
        s_Clocks[pce_SharedChance::ACTION].frame += pouch::g_PouchData->fieldTimeStep;
        s_Clocks[pce_SharedChance::ATTACK].frame += pouch::g_PouchData->fieldTimeStep;
    }
}

pce_SharedAnswer pce_TakeSharedAction(ACWork* ac) {
    if (!IsOthers(ac->m_Unit)) {
        return PCE_SHARED_OWN;
    }
    Word word;
    if (!TakeWord(&s_Battle.actions, &word)) {
        const double now = GetTime();
        s_Battle.resultSince = s_Battle.resultSince == 0.0 ? now : s_Battle.resultSince;
        if (now - s_Battle.resultSince > RESULT_SECONDS) {
            GoAlone("an action command's result never came");
            return PCE_SHARED_OWN;
        }
        return PCE_SHARED_WAIT;
    }
    s_Battle.resultSince = 0.0;
    Reader reader(word.bytes);
    ac->m_Result = reader.get<s32>();
    ac->m_ResultAC = reader.get<s32>();
    ac->m_ResultCountAC = reader.get<s32>();
    for (size_t i = 0; i < RESULT_PARAMS; i++) {
        ac->m_OutputParams[i] = reader.get<s32>();
    }
    NextPart(pce_SharedChance::ATTACK);
    return PCE_SHARED_TAKEN;
}

void pce_TellSharedAction(const ACWork* ac) {
    if (!IsOwn(ac->m_Unit)) {
        return;
    }
    Writer writer;
    writer.put(ac->m_Result).put(ac->m_ResultAC).put(ac->m_ResultCountAC);
    for (size_t i = 0; i < RESULT_PARAMS; i++) {
        writer.put(ac->m_OutputParams[i]);
    }
    SayInAct(STEP_ACTION, writer);
    NextPart(pce_SharedChance::ATTACK);
}

bool pce_TakeSharedGuard(const unit::BTLUNIT* unit, s32* result) {
    if (!IsOthers(unit)) {
        return false;
    }
    std::deque<Word>& words = s_Battle.guards[GetGuardRow(unit)];
    Word word;
    const double end = GetTime() + GUARD_SECONDS;
    while (!TakeWord(&words, &word)) {
        if (GetTime() >= end || !IsOthers(unit)) {
            // (a far or slow line alone is no reason to part: what it cost is set right before the next act)
            const int seat = GetSeatOf(unit);
            const bool isGone = seat < 0 || !GetRoom().getPlayer(seat).isHere || !GetRoom().getPlayer(seat).isConnected;
            if (IsShared() && ++s_Battle.lostGuards >= LOST_GUARDS && isGone) {
                GoAlone("guards never came");
            }
            // Not guarded; the leader's word before the next act sets it right.
            *result = ac::DFACRESULT_FAILED_LATE;
            return true;
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(2));
        PumpRoom(MESSAGE_BATTLE);
    }
    s_Battle.lostGuards = 0;
    *result = Reader(word.bytes).get<s32>();
    return true;
}

void pce_TellSharedGuard(const unit::BTLUNIT* unit, s32 result) {
    if (!IsOwn(unit)) {
        return;
    }
    Writer writer;
    writer.put<u8>(GetGuardRow(unit)).put(result);
    SayInAct(STEP_GUARD, writer);
    // Out as soon as the relay takes it: the other games stand still for it.
    PumpRoom(MESSAGE_BATTLE);
}

bool pce_SharedStylishWaits(ACWork* ac) {
    if (!IsShared() || g_BattleWork == nullptr || !IsOthers(g_BattleWork->getUnit(ac->m_AcrobatUnit))) {
        return false;
    }
    Word word;
    if (!TakeWord(&s_Battle.stylish, &word)) {
        const double now = GetTime();
        s_Battle.resultSince = s_Battle.resultSince == 0.0 ? now : s_Battle.resultSince;
        if (now - s_Battle.resultSince > RESULT_SECONDS) {
            GoAlone("a Stylish move's result never came");
            return false;
        }
        return true;
    }
    s_Battle.resultSince = 0.0;
    // The move is judged by this game's own code, at the frame and with the button that the player had.
    const s32 result = Reader(word.bytes).get<s32>();
    const bool isPressed = result != acrobat::ACROBAT_NOTRY && result != acrobat::ACROBAT_PROGRESS;
    const s32 frame = result == acrobat::ACROBAT_SUCCESS            ? ac->m_AcrobatStart
                      : result == acrobat::ACROBAT_FAILED_PREMATURE ? ac->m_AcrobatStart - 1
                      : result == acrobat::ACROBAT_FAILED_LATER     ? ac->m_AcrobatEnd + 1
                                                                    : ac->m_AcrobatFrameMax;
    // Half a frame more, so that rounding doesn't fall short of it; and never zero, which is the first frame's check.
    const f32 before = static_cast<f32>(frame) + 0.5f - pouch::g_PouchData->fieldTimeStep;
    ac->m_AcrobatFrame = before == 0.0f ? 0.01f : before;
    u32& trigger = g_BtlPads[0].m_Trigger[0];
    trigger = isPressed ? trigger | BTLPAD_A : trigger & ~BTLPAD_A;
    return false;
}

void pce_TellSharedStylish(const ACWork* ac) {
    if (IsShared() && IsOwn(g_BattleWork->getUnit(ac->m_AcrobatUnit))) {
        Writer writer;
        writer.put(ac->m_AcrobatResult);
        SayInAct(STEP_STYLISH, writer);
    }
}

bool pce_KeepsPresents() { return IsShared(); }

pce_SharedChance::pce_SharedChance(Row row) {
    // Before the curtain the units and the audience are made, from the seed that came with the invitation.
    const bool isBeginning = (s_Battle.phase == PHASE_CALLING || s_Battle.phase == PHASE_COMING) && IsRoomSame() && row == SEQUENCE;
    if (IsShared() || isBeginning) {
        if (row == ACTION && g_BattleWork->m_AC->m_Step == AC_STEP_INIT) {
            NextPart(ACTION);
        }
        begin(row);
    }
}

pce_SharedChance::pce_SharedChance(const as::Context* context) {
    if (IsShared() && g_BattleWork != nullptr && context->m_BattleUnitId == g_BattleWork->m_AttackUnitId &&
        g_BattleWork->m_SeqMove == BTLSEQ_MOVE_ACT) {
        begin(ATTACK);
    }
}

void pce_SharedChance::begin(Row row) {
    // A script run from within another piece of the battle goes on with that one's row.
    if (s_RowOn != nullptr) {
        return;
    }
    if (row != SEQUENCE) {
        SeedForFrame(row);
    }
    s_RowOn = m_Row = &s_Rows[row];
    std::swap(*m_Row, math::g_RandomEngine);
}

pce_SharedChance::~pce_SharedChance() {
    if (m_Row != nullptr) {
        std::swap(*m_Row, math::g_RandomEngine);
        s_RowOn = nullptr;
    }
}

// --- What Paper Cut's row of a watcher's keys asks (extern/paper_cut/settings/features/watch_crowd.cpp) ---

extern "C" int portWatchCrowdMine(void) {
    using namespace pce::online;
    return IsShared() && pce::tools::IsInBattle() && pce::coop::IsInTurn() && GetOwnSeat() >= 0 && IsWatching(GetOwnSeat()) &&
                   s_WatchCrowd != 0 && portLabOn("watch_crowd") != 0
               ? 1
               : 0;
}
extern "C" int portWatchCrowdCan(int action) {
    // The leader counts the throws; here only whether it is the time for one.
    return portWatchCrowdMine() && (action < PORT_WATCH_GIFT || pce::coop::IsChoosingCommand()) ? 1 : 0;
}
extern "C" void portWatchCrowdAct(int action) {
    using namespace pce::online;
    if (portWatchCrowdCan(action)) {
        Writer writer;
        writer.put(static_cast<u8>(action));
        Say(STEP_WATCH, writer.bytes, s_Battle.leader);
    }
}
