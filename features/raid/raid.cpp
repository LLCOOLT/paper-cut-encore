// Paper Cut's raid boss (extern/paper_cut/include/port/raid.h): a stronger boss for one to four players. Its page, bosses,
// weeks, HP, box over the picture and results are Paper Cut's; here are the fight, what is lent for it, what the acts (or,
// with "Raid acts" off, the four phases) make of each hit, and what a win pays.

#include <math.h>
#include <stdio.h>
#include <string.h>

#include <algorithm>
#include <iterator>
#include <string>

#include "battle_kit/battle_kit.h"
#include "coop/coop.h"
#include "encore/duo_moves.h"
#include "encore/raid.h"
#include "framework/kit.h"
#include "framework/mode.h"
#include "hud/hud.h"
#include "online/room_mode.h"
#include "owed_prizes/owed_prizes.h"
#include "paper_cut/own_foes.h"
#include "paper_cut/runs_start.h"
#include "port/achievements.h"
#include "port/battlex.h"
#include "port/date_seed.h"
#include "port/gameplus.h"
#include "port/labs.h"
#include "port/playbill.h"
#include "port/raid.h"
#include "port/raid_week.h"
#include "port/results.h"
#include "port/statesync.h"
#include "port/tattles_log.h"
#include "port/tattles_plus.h"
#include "port/tr.h"
#include "port/ui_kit.h"
#include "pouch/pouch.h"
#include "wld/btl/ac.h"
#include "wld/btl/audience.h"
#include "wld/btl/battle.h"
#include "wld/btl/constants.h"
#include "wld/btl/data/unit_data.h"
#include "wld/btl/unit/btlunit.h"
#include "wld/btl/unit/constants.h"

namespace {

using namespace wld::btl;
using data::WEAPON;
using unit::BTLUNIT;

const char MODE[] = "raid";

// The bosses' battles, in the order of Paper Cut's list (its raid_week_aurora.c); each is that boss alone in the game's data.
const char* const BATTLES[PORT_RAID_BOSSES] = {"jon_100_01_off_1", "gon_11_01_off_1", "aji_mbmkII", "las_bunbaba", "tou_boss", "rsh_06_01_off_1"};

/** An attack of another boss, as what it adds to the raid boss's own: more strength, or a status. */
struct Borrow {
    s32 WEAPON::*rate;  // null: no status
    s32 WEAPON::*turn;
    s32 chance, turns;
    s32 attack;
    bool isPiercing;
};
const Borrow BORROWS[PORT_RAID_BORROWS] = {
    {&WEAPON::m_FireRate, &WEAPON::m_FireTurn, 50, 2, 0, false},
    {&WEAPON::m_PoisonRate, &WEAPON::m_PoisonTurn, 60, 3, 0, false},
    {&WEAPON::m_SleepRate, &WEAPON::m_SleepTurn, 35, 2, 0, false},
    {nullptr, nullptr, 0, 0, 2, false},
    {&WEAPON::m_GuruguruRate, &WEAPON::m_GuruguruTurn, 40, 2, 0, false},
    {nullptr, nullptr, 0, 0, 0, true},
    {&WEAPON::m_FreezeRate, &WEAPON::m_FreezeTurn, 30, 1, 0, false},
    {&WEAPON::m_KonranRate, &WEAPON::m_KonranTurn, 40, 2, 0, false},
    {&WEAPON::m_StopRate, &WEAPON::m_StopTurn, 25, 1, 0, false},
    {&WEAPON::m_SizeChangeRate, &WEAPON::m_SizeChangeTurn, 50, 3, 0, false},
};

// The four phases.
const int PHASES = PORT_RAID_PHASES;
const s32 PHASE_ATTACK[PHASES] = {1, 2, 3, 2};  // added to each hit of the boss's side
const int SHELL_HITS = 10;                      // break it when there are no duo moves
const int COINS = 50;

// The three acts.
const int ACTS = PORT_RAID_ACTS;
const s32 ACT_ATTACK[ACTS] = {1, 1, 2};
const int APPLAUSE_ALONE = 8, APPLAUSE_EACH = 3;     // the applause meter: for one player, and for each more
const int RESTLESS_FROM = 18, RESTLESS_MAX = 5;      // from this turn on the boss's hits get stronger every turn
const int LIFE_SHROOMS = 2;                          // the crowd throws one while there are fewer
const char LIFE_SHROOM[] = "ITEM_USE_KINKYUU_KINOKO";

/** The boss's next attack, from the week, the act and the turn: the same for everybody. */
int DrawCue(int week, int act, int turn) {
    static const int s_First[] = {PORT_RAID_CUE_HEAVY, PORT_RAID_CUE_BORROW_A, PORT_RAID_CUE_HEAVY, PORT_RAID_CUE_WINDED};
    static const int s_Second[] = {PORT_RAID_CUE_BORROW_A, PORT_RAID_CUE_PIERCE, PORT_RAID_CUE_HEAVY, PORT_RAID_CUE_WINDED,
                                   PORT_RAID_CUE_BORROW_A};
    static const int s_Third[] = {PORT_RAID_CUE_BORROW_A, PORT_RAID_CUE_BORROW_B, PORT_RAID_CUE_COMBO, PORT_RAID_CUE_PIERCE,
                                  PORT_RAID_CUE_HEAVY};
    if (turn <= 1) {
        return PORT_RAID_CUE_HEAVY;  // the plainest one first
    }
    PortSeedRand draw;
    portSeedRandInit(&draw, static_cast<unsigned>(week) * 131u + static_cast<unsigned>(turn) * 17u + static_cast<unsigned>(act) * 7919u + 0x5332u);
    if (act <= 1) {
        return s_First[portSeedRandNext(&draw, std::size(s_First))];
    }
    return act == 2 ? s_Second[portSeedRandNext(&draw, std::size(s_Second))] : s_Third[portSeedRandNext(&draw, std::size(s_Third))];
}

/** What only the fight itself knows; the rest is in s_Status. */
struct Raid {
    bool isOn = false;  // its battle is on
    s32 bossId = -1;
    bool isShellBroken = false, isStaggered = false;
    u64 guarded = 0;  // the units that landed a Superguard in the third phase
    int guards = 0;
    int cueTurn = 0;
    int style[3] = {};  // the Stylish moves, Superguards and guards that are applauded already
    bool isDuoCounted = false;
    int ovationTurn = -10;
    unsigned actFrames[ACTS + 1] = {};
    int dealt = 0;
};
Raid s_Raid;
PortRaidStatus s_Status = {};
PortRaidResult s_Last = {};
int s_AskedWeek = -1, s_LastWeek = -1;
int s_IsHostsV2 = -1;  // the kind of raid that the host of the room has; -1: this player's own
int s_Outcome = 0;  // of the raid that is over, until the player's file is back
bool s_HasBegun = false;

BTLUNIT* GetBoss() {
    return s_Raid.isOn && s_Raid.bossId >= 0 && g_BattleWork != nullptr && g_BattleWork->m_Active ? g_BattleWork->m_Units[s_Raid.bossId]
                                                                                                 : nullptr;
}

/** Goombella on the boss: who it is, then this raid's numbers and its two borrowed moves. */
const pce::paper_cut::OwnFoe* FindRaidBoss(const BTLUNIT* unit) {
    if (unit == nullptr || unit != GetBoss() || portLabOn("tattles_plus") == 0) {
        return nullptr;
    }
    const char* const name = portRaidBossName(s_Status.boss);
    const char* const intro = portTattlesPlusRaidIntro(name);
    if (intro == nullptr) {
        return nullptr;
    }
    static std::string s_Key, s_Words;
    static pce::paper_cut::OwnFoe s_Foe;
    const std::string rules = portTrMessage(
        "In a raid, {BOSS} has {HP} max HP for this party, and every phase makes its attacks stronger.<p>This week's raid borrows {MOVE1} and "
        "{MOVE2}.<p>Phase 2 brings a shell, and duo moves crack it fastest. In phase 3, everybody Superguard the fury together!<k>");
    const std::string boss = portTr(name), first = portTr(portRaidBorrowName(s_Status.borrowA)), second = portTr(portRaidBorrowName(s_Status.borrowB));
    char text[1200];
    portTattlesFillTokens(text, sizeof(text), rules.c_str(), boss.c_str(), unit->m_MaxHp, 0, 0, first.c_str(), second.c_str(), 0);
    s_Key = std::string("raid ") + name;
    s_Words = std::string(portTrMessage(intro)) + "<p>" + text;
    s_Foe = {s_Key.c_str(), name, s_Words.c_str(), "tattles_plus"};
    return &s_Foe;
}
const pce::paper_cut::OwnFoes s_RaidFoes(nullptr, 0, FindRaidBoss);
const bool s_IsInLog = [] {
    portTattlesPlusAddRaids([](const char* english, int players) {
        for (int i = 0; i < portRaidBossCount(); i++) {
            if (strcmp(portRaidBossName(i), english) == 0) {
                return portRaidHp(i, players);
            }
        }
        return 0;
    });
    return true;
}();

/** The HP at which a phase or an act ends. */
s32 GetLine(const BTLUNIT* boss, int phase) {
    const int phases = s_Status.v2 != 0 ? ACTS : PHASES;
    return boss->m_MaxHp * std::max(phases - phase, 0) / phases;
}

bool IsHero(const BTLUNIT* unit) {
    return unit != nullptr && unit->m_Belong == unit::BTL_BELONG_PLAYER && unit->m_Hp > 0 &&
           (unit->m_KindId == UNITKIND_MARIO || unit->m_KindId == UNITKIND_PARTY);
}

int CountHeroes(bool hasGuarded) {
    int count = 0;
    for (int i = 0; i < UNIT_MAX; i++) {
        count += IsHero(g_BattleWork->m_Units[i]) && (!hasGuarded || ((s_Raid.guarded >> i) & 1) != 0);
    }
    return count;
}

void Advance(const BTLUNIT* boss, s32 hp) {
    const int phases = s_Status.v2 != 0 ? ACTS : PHASES;
    while (s_Status.phase < phases && hp <= GetLine(boss, s_Status.phase) &&
           (s_Status.v2 != 0 || ((s_Status.phase != 2 || s_Raid.isShellBroken) && (s_Status.phase != 3 || s_Raid.isStaggered)))) {
        s_Status.phase++;
        if (s_Status.v2 != 0) {
            s_Raid.actFrames[s_Status.phase] = s_Status.frames;
        }
        fprintf(stderr, "[raid] phase %d at %d HP\n", s_Status.phase, hp);
    }
}

/** Lends what a late game has; the mode's end takes it all back. The badges stay. */
void Lend() {
    static const char* const GEAR[] = {"ITEM_KEY_BOOTS_LV1",  "ITEM_KEY_BOOTS_LV2",     "ITEM_KEY_BELLOWS",
                                       "ITEM_KEY_HAMMER_LV1", "ITEM_KEY_KAITEN_HAMMER", "ITEM_KEY_HAMMER_LV3"};
    static const char* const ITEMS[] = {"ITEM_USE_ULTRA_KINOKO", "ITEM_USE_ULTRA_KINOKO", "ITEM_USE_ULTRA_KINOKO", LIFE_SHROOM,
                                        "ITEM_USE_ROYAL_JELLY",  "ITEM_USE_ROYAL_JELLY",  "ITEM_USE_MAPLE_SYRUP",  "ITEM_USE_KAMINARI_DOKKAN"};
    pouch::PouchData* pouch = pouch::g_PouchData;
    for (const char* gear : GEAR) {
        while (pouch->removeItem(gear)) {
        }
        pouch->getItem(gear);
    }
    pouch->getBootsLv();
    pouch->getHammerLv();
    pouch->level = 30;
    pouch->maxHpBase = 60;
    pouch->maxFpBase = 50;
    pouch->maxBp = 51;
    pouch->starStones = 0xff;
    pouch->maxAp = 800;
    for (s32 i = 1; i < pouch::PARTY_COUNT; i++) {
        pouch->party[i].joined = true;
        pouch->party[i].away = false;
        pouch->party[i].lv = 2;
    }
    pouch->reviseMarioParam();
    pouch->revisePartyParam();
    pouch->hp = pouch->maxHp;
    pouch->fp = pouch->maxFp;
    pouch->ap = pouch->maxAp;
    for (s32 i = 1; i < pouch::PARTY_COUNT; i++) {
        pouch->party[i].hp = pouch->party[i].maxHp;
    }
    const s32 itemCount = static_cast<s32>(std::size(ITEMS));
    for (s32 i = 0; i < pouch::HAVE_ITEM_COUNT; i++) {
        pouch->haveItems[i] = i < itemCount ? ITEMS[i] : "ITEM_NULL";
    }
    if (pouch->followingParty <= 0) {
        pouch->followingParty = pouch::PARTY_CHRISTINE;
        pouch->followerPartyId = pouch::PARTY_CHRISTINE;
    }
}

/** One frame of the acts: the turn's cue, the applause, and the standing ovation once it is full. */
void PlayAct() {
    s_Raid.isDuoCounted = s_Raid.isDuoCounted && pce_IsDuoMovePlaying();
    int style[3] = {};
    portBattlexStyleCounts(&style[0], &style[1], &style[2]);
    const int stylish = std::max(style[0] - s_Raid.style[0], 0), superguards = std::max(style[1] - s_Raid.style[1], 0);
    s_Status.applause += 2 * stylish + 3 * superguards + std::max(style[2] - s_Raid.style[2], 0);
    s_Status.stylish += stylish;
    s_Status.superguards += superguards;
    std::copy(std::begin(style), std::end(style), std::begin(s_Raid.style));
    const int turn = s_Status.turns;
    if (turn != s_Raid.cueTurn && turn >= 1) {
        s_Raid.cueTurn = turn;
        s_Status.cue = DrawCue(s_Status.week, s_Status.phase, turn);
        s_Status.restless = std::clamp(turn - RESTLESS_FROM + 1, 0, RESTLESS_MAX);
        fprintf(stderr, "[raid] turn %d: cue %d, applause %d of %d\n", turn, s_Status.cue, s_Status.applause, s_Status.applauseNeed);
    }
    s_Status.ovation = turn <= s_Raid.ovationTurn + 1 ? 1 : 0;
    if (s_Status.ovation == 0 && s_Status.applause >= s_Status.applauseNeed) {
        s_Raid.ovationTurn = turn;
        s_Status.ovation = 1;
        s_Status.ovations++;
        s_Status.applause = 0;
        pouch::PouchData* const pouch = pouch::g_PouchData;
        pouch->ap = std::min(pouch->ap + 100, static_cast<int>(pouch->maxAp));
        s32 shrooms = 0, room = -1;
        for (s32 i = 0; i < pouch::HAVE_ITEM_COUNT; i++) {
            shrooms += pouch->haveItems[i] == LIFE_SHROOM ? 1 : 0;
            room = room < 0 && pouch->haveItems[i] == "ITEM_NULL" ? i : room;
        }
        if (shrooms < LIFE_SHROOMS && room >= 0) {
            pouch->haveItems[room] = LIFE_SHROOM;
        }
        if (g_BattleWork->m_Audience != nullptr) {
            g_BattleWork->m_Audience->joyEnding(3);
        }
        fprintf(stderr, "[raid] standing ovation %d at turn %d\n", s_Status.ovations, turn);
    }
    s_Status.applause = std::min(s_Status.applause, s_Status.applauseNeed);
}

class RaidMode : public pce::kit::Mode {
public:
    void Begin() override {
        s_Status = PortRaidStatus();
        s_Raid = Raid();
        s_Outcome = 0;
        s_HasBegun = true;
        s_Status.active = 1;
        s_Status.v2 = (s_IsHostsV2 >= 0 ? s_IsHostsV2 : portRaidV2On()) != 0 ? 1 : 0;
        s_IsHostsV2 = -1;
        s_Status.week = s_LastWeek = s_AskedWeek >= 0 ? s_AskedWeek : portRaidWeek();
        s_AskedWeek = -1;
        s_Status.boss = portRaidOfWeek(s_Status.week, &s_Status.borrowA, &s_Status.borrowB);
        s_Status.players = std::clamp<int>(std::max(pce::coop::GetPlayerCount(), pce::online::GetRoomModePlayers()), 1, 4);
        s_Status.phase = 1;
        s_Status.shellNeeded = SHELL_HITS;
        s_Status.par = portRaidParV2();
        s_Status.applauseNeed = APPLAUSE_ALONE + APPLAUSE_EACH * (s_Status.players - 1);
        portRunStatsBegin();
        Lend();
        fprintf(stderr, "[raid] week %d: %s, %d players\n", s_Status.week, portRaidBossName(s_Status.boss), s_Status.players);
    }

    void Next() override {
        if (s_Outcome != 0) {
            return;
        }
        pce::kit::Battle battle;
        battle.name = BATTLES[s_Status.boss];
        Fight(battle);
    }

    /** The boss is the enemy with the most HP; it gets the raid's. */
    void Setup() override {
        BTLUNIT* boss = nullptr;
        for (BTLUNIT* unit : g_BattleWork->m_Units) {
            if (unit != nullptr && unit->m_Belong == unit::BTL_BELONG_MONSTER && (boss == nullptr || unit->m_MaxHp > boss->m_MaxHp)) {
                boss = unit;
            }
        }
        if (boss == nullptr) {
            return;
        }
        s_Raid.isOn = true;
        s_Raid.bossId = boss->m_Id;
        s_Status.inFight = 1;
        boss->m_BaseMaxHp = boss->m_MaxHp = boss->m_Hp =
            s_Status.v2 != 0 ? portRaidHpV2(s_Status.boss, s_Status.players) : portRaidHp(s_Status.boss, s_Status.players);
    }

    void Frame() override {
        const BTLUNIT* const boss = GetBoss();
        if (boss == nullptr) {
            return;
        }
        s_Status.frames += 2;  // (Paper Cut's are half as long)
        s_Status.turns = std::max(s_Status.turns, static_cast<int>(g_BattleWork->m_Turn));
        s_Status.hp = boss->m_Hp;
        s_Status.maxHp = boss->m_MaxHp;
        s_Status.line = GetLine(boss, s_Status.phase);
        s_Status.gateOpen = s_Status.v2 != 0 || (s_Status.phase == 2 && s_Raid.isShellBroken) || (s_Status.phase == 3 && s_Raid.isStaggered);
        if (s_Status.v2 != 0) {
            PlayAct();
        } else if (s_Status.phase == 3) {
            s_Status.guards = CountHeroes(true);
            s_Status.guardsNeeded = CountHeroes(false);
        }
    }

    int Strike(BTLUNIT*, int damage) override {
        s_Raid.dealt += damage;
        return damage;
    }

    void End() override {
        s_Raid.isOn = false;
        s_Status.inFight = 0;
        pce::runs::TellBattle(pce::kit::GetResult(), s_Raid.dealt);
        s_Outcome = pce::kit::GetResult().isWon ? PORT_RESULTS_WON : PORT_RESULTS_LOST;
    }
};
// In a room: everybody fights the host's boss, by the host's rules.
const pce::online::RoomMode s_RoomMode(
    MODE,
    [](bool isUnderWay) {
        if (isUnderWay && (s_Status.active == 0 || s_Outcome != 0)) {
            return pce::online::Bytes();  // it is as good as over
        }
        pce::online::Writer writer;
        const int week = isUnderWay ? s_Status.week : s_AskedWeek >= 0 ? s_AskedWeek : portRaidWeek();
        writer.put<s32>(week).put<u8>((isUnderWay ? s_Status.v2 : portRaidV2On()) != 0 ? 1 : 0);
        return writer.bytes;
    },
    [](pce::online::Reader& reader) {
        s_AskedWeek = reader.get<s32>();
        s_IsHostsV2 = reader.get<u8>();
    },
    [] {
        pce::online::Writer writer;
        writer.put(s_Status).put(s_Raid);
        return writer.bytes;
    },
    [](pce::online::Reader& reader) {
        PortRaidStatus status = reader.get<PortRaidStatus>();
        const Raid raid = reader.get<Raid>();
        const bool isSame = reader.isGood && status.boss == s_Status.boss && status.week == s_Status.week && status.phase >= 1 && status.phase <= PHASES &&
                            raid.bossId == s_Raid.bossId;
        if (isSame) {
            status.players = s_Status.players;
            status.borrowA = s_Status.borrowA;
            status.borrowB = s_Status.borrowB;
            status.cue = std::clamp<int>(status.cue, PORT_RAID_CUE_NONE, PORT_RAID_CUE_COMBO);
            s_Status = status;
            s_Raid = raid;
        }
    });
const pce::kit::ModeEntry s_Entry(MODE, [] { return static_cast<pce::kit::Mode*>(new RaidMode); });

// ---------------------------------------------------------------------------------------------------------------------
// The end: the player's file is back
// ---------------------------------------------------------------------------------------------------------------------

int Retry(unsigned action) {
    if (action != PORT_RESULTS_RETRY) {
        return 0;
    }
    if (portRaidLobby()->state != PORT_RAID_LOBBY_OFF) {
        portRaidLobbyStartNow();
    } else if (const char* why = portRaidRefusal()) {
        fprintf(stderr, "[raid] the retry was refused: %s\n", why);
    } else {
        s_AskedWeek = s_LastWeek;
        pce::runs::AskStart(MODE);
    }
    return 1;
}

void ShowResults() {
    static const char* const s_Reviews[] = {"The show must go on", "Mixed reviews", "Good reviews", "Rave reviews"};
    static const char* const s_Acts[ACTS] = {"Act I", "Act II", "Act III"};
    char key[32];
    snprintf(key, sizeof(key), "raid.%d.%dp", s_Status.boss, s_Status.players);
    portResultsBegin(key, "Raid boss", s_Outcome, 0);
    portResultsSubtitle(portRaidBossName(s_Status.boss));
    portResultsTime(s_Status.frames * 1000ull / 60ull, s_Outcome == PORT_RESULTS_WON ? PORT_RESULTS_AUTO : 0);
    for (int act = 1; act <= ACTS && act <= s_Status.phase; act++) {
        const unsigned end = act < s_Status.phase ? s_Raid.actFrames[act + 1] : s_Status.frames;
        portResultsSplit(s_Acts[act - 1], (end - s_Raid.actFrames[act]) * 1000ull / 60ull, act < s_Status.phase || s_Outcome == PORT_RESULTS_WON);
    }
    portResultsStat("Reviews", s_Reviews[std::clamp(s_Last.stars, 0, 3)]);
    portResultsStatInt("Turns", s_Status.turns, PORT_RESULTS_LOWER);
    portResultsStatInt("Par", s_Status.par, PORT_RESULTS_PLAIN);
    portResultsStatInt("Standing ovations", s_Status.ovations, PORT_RESULTS_HIGHER);
    portResultsBattleStats(nullptr);
    if (s_Last.coins > 0) {
        portResultsRewardMade(-1, portUiGameFormat("%d coins", s_Last.coins));
    }
    if (s_Last.starPiece != 0) {
        portResultsReward(-1, "A Star Piece");
    }
    portResultsActions(PORT_RESULTS_RETRY | PORT_RESULTS_MODES | PORT_RESULTS_LEAVE, Retry);
    portResultsRetryLabel("Raid again");
    portResultsShow(PORT_RESULTS_IN_FIELD);
}

/** What the Playbill pays (port/playbill.h). */
void PayPlaybill(bool isWon) {
    portModePlayed(PB_RAID);
    portModeGoal(PB_RAID, "played");
    if (!isWon) {
        return;
    }
    const int wins = portAchievementCounter("raid_wins");
    portModeGoal(PB_RAID, "won");
    if (wins >= 4) {
        portModeGoal(PB_RAID, "four");
    }
    portModeReward(PB_RAID, PB_REWARD_BONUS, 10, portRaidBossName(s_Status.boss));
    const int rank = portAchievementCounter("raid_kinds") >= PORT_RAID_BOSSES ? 5
                     : s_Status.v2 != 0 && s_Last.stars >= 3                  ? 4
                     : wins >= 4                                              ? 3
                                                                              : std::min(wins, 2);
    for (int i = 1; i <= rank; i++) {
        if (i > 3 || wins >= (i == 3 ? 4 : i)) {
            portModeRank(PB_RAID, i);
        }
    }
}

/** The file was never saved with a week's Star Piece, and the week pays only once: the same file gets it again. */
bool GiveAgain(int count, unsigned, bool isSameFile) {
    if (!isSameFile) {
        return false;
    }
    pouch::g_PouchData->starPiece = static_cast<s16>(std::min(pouch::g_PouchData->starPiece + count, 999));
    pce::owed_prizes::Pay("RAID", count, 0);
    return true;
}
const pce::owed_prizes::Kind s_Owed("RAID", GiveAgain);

void Finish() {
    const bool isWon = s_Outcome == PORT_RESULTS_WON;
    s_Last.result = isWon ? 1 : 2;
    s_Last.week = s_Status.week;
    s_Last.boss = s_Status.boss;
    s_Last.players = s_Status.players;
    s_Last.turns = s_Status.turns;
    s_Last.phase = s_Status.phase;
    s_Last.frames = s_Status.frames;
    s_Last.serial++;
    s_Last.v2 = s_Status.v2;
    s_Last.par = s_Status.par;
    s_Last.ovations = s_Status.ovations;
    s_Last.stylish = s_Status.stylish;
    s_Last.superguards = s_Status.superguards;
    s_Last.stars = s_Last.coins = s_Last.starPiece = 0;
    if (isWon) {
        s_Last.coins = COINS;
        if (s_Status.v2 != 0) {
            static const int s_Coins[] = {0, 30, 60, 100};
            s_Last.stars = std::clamp(portRaidStarsV2(s_Status.turns, s_Status.par), 0, 3);
            s_Last.coins = s_Coins[s_Last.stars];
            // The first win of a week.
            if (portAchievementCounter("raid_v2_week") < s_Status.week + 1) {
                portAchievementCounterMax("raid_v2_week", s_Status.week + 1);
                pouch::g_PouchData->getItem("ITEM_USE_STARPIECE");
                pce::owed_prizes::Pay("RAID", 1, 0);
                s_Last.starPiece = 1;
            }
            if (s_Last.stars >= 3) {
                portAchievementCounterAdd("raid_v2_raves", 1);
            }
            if (s_Status.players == 1) {
                portAchievementCounterAdd("raid_v2_solo", 1);
            }
        }
        s16& coins = pouch::g_PouchData->coin;
        coins = static_cast<s16>(std::min<int>(coins + s_Last.coins, pouch::COIN_MAX));
        portAchievementCounterAdd("raid_wins", 1);
        portAchievementCounterBit("raid_bosses", s_Status.boss);
        const int bosses = portAchievementCounter("raid_bosses");
        int kinds = 0;
        for (int boss = 0; boss < PORT_RAID_BOSSES; boss++) {
            kinds += bosses >> boss & 1;
        }
        portAchievementCounterMax("raid_kinds", kinds);
        if (s_Status.players >= 4) {
            portAchievementCounterMax("raid_full", 1);
        }
    }
    if (s_Status.v2 != 0) {
        ShowResults();
    }
    PayPlaybill(isWon);
    fprintf(stderr, "[raid] %s: week %d, %d turns\n", isWon ? "won" : "over", s_Status.week, s_Status.turns);
}

pce::features::EachFrame s_Frame([] {
    if (!s_HasBegun || pce::features::IsModeOn()) {
        return;
    }
    s_HasBegun = false;
    if (s_Outcome != 0 && !pce::online::IsRoomModeMissed() && pce::hud::IsInGame()) {
        Finish();
    }
    // (left in another way, such as a return to the title: nothing of it counts)
    s_Outcome = 0;
    s_Status = PortRaidStatus();
    s_Raid = Raid();
});

/** The cue as it holds now: none on the turn in which the boss is dazed. */
int GetCue() { return s_Status.ovation != 0 && s_Raid.ovationTurn == s_Status.turns ? PORT_RAID_CUE_NONE : s_Status.cue; }

/** Which of the two borrowed attacks the boss's hits carry now. */
bool IsBorrowed(int which) {
    if (s_Status.v2 != 0) {
        const int cue = GetCue();
        return cue == PORT_RAID_CUE_COMBO || cue == (which == 0 ? PORT_RAID_CUE_BORROW_A : PORT_RAID_CUE_BORROW_B);
    }
    return s_Status.phase == 4 || (which == 0 && s_Status.phase == 2);
}

const Borrow& GetBorrow(int which) { return BORROWS[which == 0 ? s_Status.borrowA : s_Status.borrowB]; }

}  // namespace

WEAPON* pce_RaidWeapon(const BTLUNIT* attacker, const BTLUNIT* target, WEAPON* weapon) {
    const BTLUNIT* boss = GetBoss();
    if (boss == nullptr || attacker == nullptr || weapon == nullptr || attacker->m_Belong != unit::BTL_BELONG_MONSTER || !IsHero(target)) {
        return weapon;
    }
    // The guard was judged just before the hit. A unit that cannot act cannot have guarded.
    if (s_Status.v2 == 0 && s_Status.phase == 3 && !s_Raid.isStaggered && target->canAct() &&
        (weapon->m_SpecialFlags & data::WEAPON_SPECIAL_FLAG_UNGUARDABLE) == 0 &&
        g_BattleWork->m_AC->m_ResultACDefence == ac::DFACRESULT_COUNTER) {
        s_Raid.guarded |= 1ull << target->m_Id;
        s_Raid.guards++;
        // Everyone who stands, or twice as many by whoever it picks on.
        const int heroes = CountHeroes(false);
        if (CountHeroes(true) >= heroes || s_Raid.guards >= heroes * 2) {
            s_Raid.isStaggered = true;
            fprintf(stderr, "[raid] the fury is stopped\n");
            Advance(boss, boss->m_Hp);
        }
    }
    const bool isPiercing = s_Status.v2 != 0 ? GetCue() == PORT_RAID_CUE_PIERCE : s_Status.phase == 3;
    if (weapon->m_DamageFunction == nullptr || (!isPiercing && !IsBorrowed(0) && !IsBorrowed(1))) {
        return weapon;
    }
    // A changed copy, as the game's own data stays. Several, because a hit can bring on another one.
    static WEAPON s_Copies[8];
    static int s_Next = 0;
    WEAPON& copy = s_Copies[s_Next++ % 8];
    copy = *weapon;
    if (isPiercing) {
        copy.m_SpecialFlags |= data::WEAPON_SPECIAL_FLAG_PIERCE_DEFENCE;
    }
    for (int i = 0; i < 2; i++) {
        if (!IsBorrowed(i)) {
            continue;
        }
        const Borrow& borrow = GetBorrow(i);
        if (borrow.isPiercing) {
            copy.m_SpecialFlags |= data::WEAPON_SPECIAL_FLAG_PIERCE_DEFENCE;
        }
        if (borrow.rate != nullptr && copy.*borrow.rate < borrow.chance) {
            copy.*borrow.rate = borrow.chance;
            copy.*borrow.turn = borrow.turns;
            if (borrow.rate == &WEAPON::m_PoisonRate) {
                copy.m_PoisonTurnMin = borrow.turns;
                copy.m_PoisonStrength = 1;
            } else if (borrow.rate == &WEAPON::m_SizeChangeRate) {
                copy.m_SizeChangeStrength = -1;
            }
        }
    }
    return &copy;
}

s32 pce_RaidDamage(const BTLUNIT* attacker, const BTLUNIT* target, s32 damage) {
    const BTLUNIT* boss = GetBoss();
    if (boss == nullptr || damage <= 0 || attacker == nullptr) {
        return damage;
    }
    if (attacker->m_Belong == unit::BTL_BELONG_MONSTER && target->m_Belong == unit::BTL_BELONG_PLAYER) {
        for (int i = 0; i < 2; i++) {
            damage += IsBorrowed(i) ? GetBorrow(i).attack : 0;
        }
        if (s_Status.v2 == 0) {
            return damage + PHASE_ATTACK[s_Status.phase - 1];
        }
        const int cue = GetCue();
        damage += ACT_ATTACK[s_Status.phase - 1] + (cue == PORT_RAID_CUE_HEAVY ? 2 : 0) - (cue == PORT_RAID_CUE_WINDED ? 1 : 0) + s_Status.restless;
        if (s_Status.ovation != 0 && s_Raid.ovationTurn == s_Status.turns) {
            damage = (damage + 1) / 2;
        }
        return std::max(damage, 1);
    }
    if (target != boss || attacker->m_Belong != unit::BTL_BELONG_PLAYER) {
        return damage;
    }
    const bool isDuo = pce_IsDuoMovePlaying();
    if (s_Status.v2 != 0) {
        if (isDuo && !s_Raid.isDuoCounted) {
            s_Raid.isDuoCounted = true;
            s_Status.applause += 4;
        }
        damage *= isDuo && s_Status.phase == ACTS ? 2 : 1;
        damage = s_Status.ovation != 0 ? (damage * 3 + 1) / 2 : damage;
        Advance(boss, boss->m_Hp - damage);
        return damage;
    }
    if (s_Status.phase == 2 && !s_Raid.isShellBroken) {
        if (isDuo) {
            s_Raid.isShellBroken = true;  // and this hit lands whole
        } else {
            damage = 1;
            s_Status.shellHits++;
            s_Raid.isShellBroken = !pce_AreDuoMovesOn() && s_Status.shellHits >= SHELL_HITS;
        }
    } else if (s_Status.phase == 3) {
        damage = s_Raid.isStaggered ? (damage * 3 + 1) / 2 : (damage + 1) / 2;
    } else if (s_Status.phase == PHASES && isDuo) {
        damage *= 2;
    }
    if (s_Status.phase < PHASES) {  // never past the phase's end, so that none is left out
        damage = std::min(damage, std::max(boss->m_Hp - GetLine(boss, s_Status.phase), 0));
    }
    Advance(boss, boss->m_Hp - damage);
    return damage;
}

// ---------------------------------------------------------------------------------------------------------------------
// What Paper Cut's pages ask
// ---------------------------------------------------------------------------------------------------------------------

namespace {
const char* s_AskRefusal = nullptr;
}

extern "C" {

const char* portRaidRefusal(void) {
    if (s_Status.active != 0 || pce::runs::IsAsked(MODE)) {
        return "A raid is already on.";
    }
    if (const char* why = pce::runs::GetStartRefusal(MODE)) {
        return why;
    }
    return portRaidV2On() == 0 && pce::coop::GetPlayerCount() < 2 && !pce::online::IsRoomMode(MODE)
               ? "A raid needs two players or more: online, a second controller, or Brothers mode's Luigi."
               : nullptr;
}

int portRaidStart(const char** why) {
    if ((*why = portRaidRefusal()) != nullptr) {
        return 0;
    }
    s_AskedWeek = -1;
    pce::runs::AskStart(MODE);
    return 1;
}

int portRaidStartBoss(int boss, const char** why) {
    if (boss < 0 || boss >= PORT_RAID_BOSSES) {
        *why = "Not now.";
        return 0;
    }
    if (portRaidStart(why) == 0) {
        return 0;
    }
    // The latest week that had this boss.
    s_AskedWeek = portRaidWeek();
    for (int i = 1; i < PORT_RAID_BOSSES && portRaidOfWeek(s_AskedWeek, nullptr, nullptr) != boss; i++) {
        s_AskedWeek--;
    }
    return 1;
}

void portRaidAsk(void) { portRaidStart(&s_AskRefusal); }
const char* portRaidAskRefusal(void) { return s_AskRefusal; }
int portRaidActive(void) { return s_Status.active; }
const PortRaidStatus* portRaidStatus(void) { return &s_Status; }
const PortRaidResult* portRaidLast(void) { return &s_Last; }

}  // extern "C"
