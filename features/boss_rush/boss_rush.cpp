// Paper Cut's boss rush, boss refights and endless Glitz Pit (extern/paper_cut/include/port/modes.h) in this game's
// battles. Paper Cut has the pages, the choices, the records, the medals and the results; here is what
// port/src/aurora/modes_aurora.c is there: which battles come, how strong, what happens between them, and the run's
// numbers. One mode ("boss_rush") plays all three.
#include <stdio.h>
#include <string.h>

#include <algorithm>
#include <string>
#include <vector>

#include "framework/kit.h"
#include "framework/mode.h"
#include "hud/hud.h"
#include "online/room_mode.h"
#include "mode_kit/kit.h"
#include "paper_cut/linked_boss.h"
#include "paper_cut/linked_fights.h"
#include "paper_cut/linked_members.h"
#include "paper_cut/runs_start.h"
#include "port/boss_rush2.h"
#include "port/modes.h"
#include "port/pit1000.h"
#include "port/playbill.h"
#include "port/pm64.h"
#include "port/pm64_foes.h"
#include "port/replay.h"
#include "port/results.h"
#include "port/statesync.h"
#include "port/tr.h"
#include "pouch/pouch.h"
#include "remix.h"
#include "shared/shared.h"
#include "wld/btl/unit/btlunit.h"

extern "C" {
// (settings/features/modes.cpp, which only its GameCube half declares)
void portModeV2Left(const PortModeStatus* status);
unsigned long long portModesRushBest(int loadout, int remix);
}

namespace pce {
namespace {

using namespace kit;

const char MODE[] = "boss_rush";
const int RUSH_BOSSES = static_cast<int>(STORY_BOSSES);  // the refights have more
int CountOwnBosses() { return static_cast<int>(BOSSES.size()); }

// Behind this game's own come Paper Mario 64's (paper_cut/linked_fights.h), while they are switched on. The last of them, the
// Koopa Bros.' rematch, is only ever asked for by itself.
const int PM64_RUSH_BOSSES = 10, PM64_FIGHTS = 11;
int CountBosses() { return CountOwnBosses() + (portPm64BossesOn() ? PM64_RUSH_BOSSES : 0); }
/** The fight of a boss that is Paper Mario 64's, -1: he is this game's. */
int GetPm64Fight(int boss) { return boss >= CountOwnBosses() && boss < CountOwnBosses() + PM64_FIGHTS ? boss - CountOwnBosses() : -1; }
/** A rush has fewer of this game's bosses than the refights: the boss at a place of it, and his place. */
int GetRushBoss(int place) { return place < RUSH_BOSSES ? place : CountOwnBosses() + place - RUSH_BOSSES; }
int GetRushPlace(int boss) { return boss < RUSH_BOSSES ? boss : boss - CountOwnBosses() + RUSH_BOSSES; }
const int PM64_PAR = 5;

/** A boss's name as UTF-8, for Paper Cut's pages. */
const char* GetNameOf(int boss) {
    static std::vector<std::string> s_Names(BOSSES.size() + PM64_FIGHTS);
    std::string& name = s_Names[static_cast<size_t>(boss)];
    const int fight = GetPm64Fight(boss);
    const std::string now = fight >= 0 ? linked::fights::GetName(fight) : shared::ToUtf8(GetBossName(static_cast<size_t>(boss)));
    if (name != now) {
        name = now;
    }
    return name.c_str();
}

const int REMIX_PAR = 2;  // rounds more for the two added phases

/** The teams of the endless Pit from the weakest to the strongest, by their place in TEAMS. */
const size_t LADDER[] = {19, 18, 17, 16, 15, 14, 13, 12, 11, 10, 9, 8, 7, 6, 5, 4, 3, 2, 1, 20, 21, 0};
const int LADDER_LENGTH = sizeof(LADDER) / sizeof(LADDER[0]);
const size_t IRON_TWINS = 10;

enum How { HOW_NONE, HOW_WON, HOW_LOST, HOW_LEFT };

/** What was asked for; the mode takes it when it begins. */
struct Asked {
    int mode = PORT_MODE_NONE;
    int loadout = PORT_LOADOUT_OWN;
    int remix = 0;
    int first = 0;  // of the bosses: where a rush starts, or the one to fight again
    int kit = 0, rest = 0, twists = 0;
    bool isV2 = false;
    bool isEarly = false;  // Jr. Troopa as he was the first time
};
Asked s_Asked, s_Queued, s_Last;
bool s_IsSecondHalf = false;  // of the Shadow Queen

PortModeStatus s_Status = {};
std::string s_Next, s_Condition;  // what s_Status points to
std::vector<PortModeFight> s_Fights;
unsigned long long s_Splits[RUSH_BOSSES + PM64_RUSH_BOSSES];
int s_RushFrom = 0;
int s_Began = 0;          // GetTime
How s_How = HOW_NONE;     // the run is over; its results come once the player's file is back
bool s_IsStopped = false;  // the player left it
bool s_HasBegun = false;  // the mode has: the end of modes is its end
int s_TeamPlace = 0;
std::string s_Phase;      // of a remixed boss, what it does now

bool IsRunning() { return s_Status.mode != PORT_MODE_NONE && s_Status.finished == 0; }

class BossModes : public Mode {
public:
    void Begin() override {
        m_Ask = s_Asked;
        s_Last = s_Asked;
        s_Asked = Asked();
        if (m_Ask.mode == PORT_MODE_NONE) {
            return;
        }
        s_Status = PortModeStatus();
        s_Status.mode = m_Ask.mode;
        s_Status.loadout = m_Ask.loadout;
        s_Status.remix = m_Ask.remix;
        s_Status.v2 = m_Ask.isV2 ? 1 : 0;
        s_Fights.clear();
        std::fill(std::begin(s_Splits), std::end(s_Splits), 0);
        s_How = HOW_NONE;
        s_IsStopped = false;
        s_HasBegun = true;
        portRunStatsBegin();
        const bool isRush = m_Ask.mode == PORT_MODE_BOSS_RUSH;
        if (isRush && m_Ask.isV2) {
            s_Status.kit = m_Ask.kit;
            s_Status.rest = m_Ask.rest;
            s_Status.twists = m_Ask.twists;
        }
        // Practice: with the player's own things nothing is filled up, and nothing that is used is lost.
        if (m_Ask.loadout != PORT_LOADOUT_OWN || s_Status.kit != 0) {
            Dress(m_Ask.loadout, s_Status.kit);
        }
        if ((s_Status.twists & PORT_TWIST_NO_ITEMS) != 0) {
            SetItems({});
        }
        if (m_Ask.mode == PORT_MODE_ENDLESS_PIT) {
            s_Status.step = 1;
            ChooseTeam();
            ChooseCondition();
        } else {
            const bool hasPm64 = m_Ask.remix == 0 && !online::IsRoomModeOn() && (portPm64BossesOn() || (m_Ask.first >= RUSH_BOSSES && portPm64BossesReady()));
            s_Status.steps = isRush ? RUSH_BOSSES + (hasPm64 ? PM64_RUSH_BOSSES : 0) : 1;
            s_Status.from = isRush ? m_Ask.first + 1 : 0;
            m_Boss = static_cast<size_t>(isRush ? GetRushBoss(m_Ask.first) : m_Ask.first);
            NameBoss();
        }
        s_Began = m_FightBegan = GetTime();
        fprintf(stderr, "[modes] begun: mode %d, loadout %d, remix %d, from %s\n", m_Ask.mode, m_Ask.loadout, m_Ask.remix, s_Next.c_str());
    }

    void Next() override {
        if (m_Ask.mode == PORT_MODE_NONE || s_How != HOW_NONE) {
            return;  // nothing more to show: the mode is over
        }
        if (s_IsStopped) {
            Finish(HOW_LEFT);
            return;
        }
        Battle battle;
        if (m_Ask.mode == PORT_MODE_ENDLESS_PIT) {
            const int won = s_Status.step - 1;
            battle.name = m_Battle;
            battle.hp = m_Ask.isV2 ? std::min(400, 100 + 8 * won) : std::min(300, 100 + 10 * won);
            battle.attack = m_Ask.isV2 ? std::min(250, 100 + 4 * won) : std::min(300, 100 + 5 * won);
            if (m_Condition != nullptr) {
                SetCondition(&battle, *m_Condition);
            }
        } else if (GetPm64Fight(GetBoss()) >= 0) {
            linked::fights::Options options;
            options.isScaled = m_Ask.mode == PORT_MODE_REFIGHT && linked::GetSetting("pm64_boss_scale", 1, 0, 1) != 0;
            options.isFirst = m_Ask.isEarly;
            battle.name = linked::fights::GetBattleName(GetPm64Fight(GetBoss()), options);
            battle.attack = (s_Status.twists & PORT_TWIST_DOUBLE_PAIN) != 0 ? 200 : 100;
        } else {
            const Boss& boss = BOSSES[m_Boss];
            battle.name = s_IsSecondHalf ? boss.secondHalf : boss.battle;
            battle.attack = (s_Status.twists & PORT_TWIST_DOUBLE_PAIN) != 0 ? 200 : 100;
            if (IsRemixed()) {
                Remix::Strengthen(&battle, m_Ask.remix - 1);
            }
        }
        Fight(battle);
    }

    void Setup() override {
        s_Phase.clear();
        m_Dealt = 0;
        if (IsRemixed()) {
            m_Remix.Begin(m_Boss, m_Ask.remix - 1);
        }
    }

    void Frame() override {
        s_Status.rounds = m_Rounds + GetResult().rounds;
        if (IsRemixed()) {
            m_Remix.Frame();
            s_Phase = m_Remix.GetPhaseText();
        }
    }

    void Hit(wld::btl::unit::BTLUNIT* attacker, wld::btl::unit::BTLUNIT* target) override {
        if (IsRemixed()) {
            m_Remix.Hit(attacker, target);
        }
    }

    int Strike(wld::btl::unit::BTLUNIT* target, int damage) override {
        const int kept = IsRemixed() ? m_Remix.Strike(target, damage) : damage;
        m_Dealt += kept;
        return kept;
    }

    void End() override {
        if (IsRemixed()) {
            m_Remix.FinishBattle();
        }
        s_Phase.clear();
        const Result& result = GetResult();
        runs::TellBattle(result, m_Dealt);
        m_Rounds += result.rounds;
        m_Damage += result.damageTaken;
        if (s_IsStopped) {
            return;  // Next ends it
        }
        if (m_Ask.mode == PORT_MODE_ENDLESS_PIT) {
            EndMatch(result);
            return;
        }
        // The Shadow Queen's first battle ends by itself; between the two everybody is healed, as in the story.
        if (!s_IsSecondHalf && GetPm64Fight(GetBoss()) < 0 && BOSSES[m_Boss].secondHalf != nullptr && (result.isInterrupted || result.isWon)) {
            s_IsSecondHalf = true;
            Rest(100);
            return;
        }
        if (result.isFled && m_Ask.mode == PORT_MODE_BOSS_RUSH) {
            return;  // the same battle again
        }
        AddFight(GetNameOf(static_cast<int>(m_Boss)), static_cast<int>(m_Boss), result.isWon ? 1 : 2, result);
        if (!result.isWon) {
            Finish(HOW_LOST);
            return;
        }
        if (m_Ask.mode == PORT_MODE_BOSS_RUSH) {
            s_Splits[GetRushPlace(GetBoss())] = static_cast<unsigned long long>(GetTime() - s_Began);
        }
        if (m_Ask.mode == PORT_MODE_REFIGHT || s_Status.step >= s_Status.steps) {
            Finish(HOW_WON);
            return;
        }
        m_Boss = static_cast<size_t>(GetRushBoss(s_Status.step));
        NameBoss();
        if (m_Ask.isV2 && s_Status.rest != PORT_REST_NONE) {
            Rest(s_Status.rest == PORT_REST_FULL ? 100 : 50);
        }
    }

private:
    int GetBoss() const { return static_cast<int>(m_Boss); }

    /** The Shadow Queen's first battle ends by the story after a few rounds and gets no phases. */
    bool IsRemixed() const {
        return m_Ask.remix > 0 && m_Ask.mode == PORT_MODE_BOSS_RUSH && GetPm64Fight(GetBoss()) < 0 && (BOSSES[m_Boss].secondHalf == nullptr || s_IsSecondHalf);
    }

    void NameBoss() {
        s_IsSecondHalf = false;
        s_Next = GetNameOf(static_cast<int>(m_Boss));
        s_Status.next = s_Next.c_str();
        s_Status.step = (m_Ask.mode == PORT_MODE_BOSS_RUSH ? GetRushPlace(GetBoss()) : GetBoss()) + 1;  // (of a refight too: the pages read the boss from it)
        s_Status.par = GetPm64Fight(GetBoss()) >= 0 ? PM64_PAR : BOSSES[m_Boss].par + (m_Ask.remix > 0 ? REMIX_PAR : 0);
        BeginFight();
    }

    void BeginFight() {
        s_Status.rounds = m_Rounds = m_Damage = 0;
        m_FightBegan = GetTime();
    }

    PortModeFight& AddFight(const std::string& name, int boss, int how, const Result& result) {
        PortModeFight fight = {};
        snprintf(fight.name, sizeof(fight.name), "%s", name.c_str());
        fight.boss = boss;
        fight.ms = static_cast<unsigned long long>(GetTime() - m_FightBegan);
        fight.at = static_cast<unsigned long long>(GetTime() - s_Began);
        fight.rounds = m_Rounds;
        fight.par = s_Status.par;
        fight.damage = m_Damage;
        fight.crowd = result.crowd;
        fight.result = how;
        fight.condition = -1;
        if (how == 1 && boss >= 0 && m_Rounds > 0) {
            fight.medals = (m_Rounds <= fight.par ? PORT_MEDAL_PAR : 0) | (m_Damage == 0 ? PORT_MEDAL_UNTOUCHED : 0) |
                           (result.crowd >= 75 ? PORT_MEDAL_ENCORE : 0);
        }
        s_Fights.push_back(fight);
        return s_Fights.back();
    }

    void EndMatch(const Result& result) {
        if (result.isFled) {
            BeginFight();
            return;  // the same match again
        }
        if (!result.isWon) {
            AddFight(s_Next, -1, 2, result);
            Finish(HOW_LOST);
            return;
        }
        const bool isKept = m_Condition == nullptr || result.isRuleKept;
        PortModeFight& fight = AddFight(s_Next, -1, isKept || !m_Ask.isV2 ? 1 : 3, result);
        fight.condition = m_Condition == nullptr ? -1 : isKept ? 1 : 0;
        if (m_Ask.isV2 && !isKept) {
            s_Status.strikes++;
            if (s_Status.strikes >= PORT_PIT_STRIKES) {
                Finish(HOW_LOST);
                return;
            }
            ChooseCondition();  // a rematch
            BeginFight();
            return;
        }
        if (m_Ask.isV2) {
            fight.fans = 10 + (m_Condition != nullptr ? 5 : 0) + (result.crowd >= 75 ? 5 : 0) + (s_Status.title != 0 ? 20 : 0);
            s_Status.fans += fight.fans;
            m_Coins += 10 + s_Status.step + (s_Status.title != 0 ? 30 : 0);
            if (s_Status.title != 0) {
                Rest(100);
            }
        }
        s_Status.step++;
        ChooseTeam();
        ChooseCondition();
        BeginFight();
    }

    void ChooseTeam() {
        const int round = s_Status.step;
        // Boss modes 2.0: the champion every fifth round, and every tenth the owner himself.
        s_Status.title = !m_Ask.isV2 ? 0 : round % 10 == 0 ? 2 : round % 5 == 0 ? 1 : 0;
        if (s_Status.title == 2) {
            s_Next = GetNameOf(6);
            m_Battle = "tou_boss";
            s_TeamPlace = 0;
        } else {
            size_t team = 0;
            if (s_Status.title == 0) {
                do {
                    const int step = round <= LADDER_LENGTH ? round - 1 + Draw(3) : 13 + Draw(LADDER_LENGTH - 13);
                    team = LADDER[std::min(step, LADDER_LENGTH - 1)];
                    // Nothing but Yoshi's attack can hurt the Iron Adonis Twins.
                } while (team == IRON_TWINS && !pouch::g_PouchData->party[pouch::PARTY_YOSHI].joined);
            }
            s_Next = shared::ToUtf8(GetTeamName(team));
            m_Battle = TEAMS[team].battle;
            s_TeamPlace = static_cast<int>(team);
        }
        s_Status.next = s_Next.c_str();
    }

    void ChooseCondition() {
        const bool hasOne = !m_Ask.isV2 || s_Status.step > 10 || s_Status.step % 2 == 1 || s_Status.title != 0;
        m_Condition = hasOne ? &MAJOR_CONDITIONS[static_cast<size_t>(Draw(static_cast<int>(MAJOR_CONDITIONS.size())))] : nullptr;
        s_Condition = m_Condition != nullptr ? shared::ToUtf8(GetConditionText(*m_Condition)) : "";
        s_Status.condition = m_Condition != nullptr ? s_Condition.c_str() : nullptr;
    }

    void Finish(How how) {
        s_How = how;
        s_Status.ms = static_cast<unsigned long long>(GetTime() - s_Began);
        if (m_Coins > 0) {
            SendHome(m_Coins);
        }
        fprintf(stderr, "[modes] mode %d %s at step %d\n", m_Ask.mode, how == HOW_WON ? "won" : how == HOW_LOST ? "lost" : "left", s_Status.step);
    }

    Asked m_Ask;
    size_t m_Boss = 0;
    int m_FightBegan = 0;
    int m_Rounds = 0, m_Damage = 0, m_Dealt = 0;  // of this fight; m_Dealt of this battle
    int m_Coins = 0;
    std::string m_Battle;
    const Condition* m_Condition = nullptr;
    Remix m_Remix;
};

// In a room: the host's rush, or his one boss.
const online::RoomMode s_RoomMode(
    MODE,
    [](bool isUnderWay) {
        Asked asked = isUnderWay ? s_Last : s_Asked;
        if (isUnderWay) {
            if (s_Status.mode != PORT_MODE_BOSS_RUSH || s_IsSecondHalf) {
                return online::Bytes();
            }
            asked.first = s_Status.step - 1;  // the boss that comes next
        }
        online::Writer writer;
        for (const int value : {asked.mode, asked.loadout, asked.remix, asked.first, asked.kit, asked.rest, asked.twists, asked.isV2 ? 1 : 0}) {
            writer.put<s32>(value);
        }
        return writer.bytes;
    },
    [](online::Reader& reader) {
        Asked asked;
        for (int* const value : {&asked.mode, &asked.loadout, &asked.remix, &asked.first, &asked.kit, &asked.rest, &asked.twists}) {
            *value = reader.get<s32>();
        }
        asked.isV2 = reader.get<s32>() != 0;
        const bool isRush = asked.mode == PORT_MODE_BOSS_RUSH;
        const bool isKnown = reader.isGood && (isRush || asked.mode == PORT_MODE_REFIGHT) && asked.first >= 0 &&
                             asked.first < (isRush ? RUSH_BOSSES : CountOwnBosses()) && asked.remix >= 0 && asked.remix <= PORT_BR2_TIERS;
        s_Asked = isKnown ? asked : Asked();
    });
const ModeEntry s_Entry(MODE, [] { return static_cast<Mode*>(new BossModes); });

// ---------------------------------------------------------------------------------------------------------------------
// The start and the end
// ---------------------------------------------------------------------------------------------------------------------

void Ask(const Asked& asked) {
    s_Asked = asked;
    s_Asked.isV2 = portModeV2On() != 0;
    s_Asked.kit = portModeV2Kit();
    s_Asked.rest = portModeV2Rest();
    s_Asked.twists = portModeV2Twists();
    runs::AskStart(MODE);
}

/** 0 and why, or 1. */
int TryAsk(const Asked& asked, const char** why) {
    if ((*why = runs::GetStartRefusal(MODE)) != nullptr) {
        return 0;
    }
    if (online::IsRoomMode(MODE) &&
        ((asked.mode != PORT_MODE_BOSS_RUSH && asked.mode != PORT_MODE_REFIGHT) || asked.first >= (asked.mode == PORT_MODE_BOSS_RUSH ? RUSH_BOSSES : CountOwnBosses()))) {
        *why = "Leave the room first.";  // the matches of the endless pit are drawn by chance, and the others may have no Paper Mario 64
        return 0;
    }
    Ask(asked);
    return 1;
}

int Retry(unsigned action) {
    if (action != PORT_RESULTS_RETRY) {
        return 0;
    }
    const char* why = nullptr;
    if (TryAsk(s_Last, &why) == 0) {
        fprintf(stderr, "[modes] the retry was refused: %s\n", why);
    }
    return 1;
}

const char* const LOADOUT_KEYS[PORT_LOADOUT_COUNT] = {"own", "mid", "late"};
const char* const LOADOUT_NAMES[PORT_LOADOUT_COUNT] = {"As you are", "Mid-game", "Late game"};

int GetOutcome(How how) { return how == HOW_WON ? PORT_RESULTS_WON : how == HOW_LEFT ? PORT_RESULTS_LEFT : PORT_RESULTS_LOST; }

/** The results without Boss modes 2.0, which makes its own (settings/features/modes.cpp). */
void ShowResults(How how) {
    char text[64];
    const PortModeStatus& run = s_Status;
    if (run.mode == PORT_MODE_BOSS_RUSH) {
        const bool isWhole = run.from == 1 && (how != HOW_WON || run.step >= run.steps);
        static const char* const s_Titles[] = {"Boss rush", "Boss rush (Remixed, Normal)", "Boss rush (Remixed, Hard)",
                                               "Boss rush (Remixed, Expert)"};
        if (run.remix > 0) {
            snprintf(text, sizeof(text), "boss_rush2.%d.%s", run.remix, LOADOUT_KEYS[run.loadout]);
        } else {
            snprintf(text, sizeof(text), "boss_rush.%s", LOADOUT_KEYS[run.loadout]);
        }
        portResultsBegin(text, s_Titles[run.remix], GetOutcome(how), isWhole ? 0 : PORT_RESULTS_NO_RECORDS);
        portResultsTime(run.ms, portModesRushBest(run.loadout, run.remix));
        unsigned long long before = 0;
        for (int i = run.from; i <= run.step; i++) {
            const unsigned long long at = s_Splits[i - 1];
            portResultsSplit(GetNameOf(GetRushBoss(i - 1)), at > before ? at - before : 0, at != 0 ? 1 : 0);
            before = at != 0 ? at : before;
        }
        snprintf(text, sizeof(text), "%d/%d", run.step - run.from + (how == HOW_WON ? 1 : 0), run.steps - run.from + 1);
        portResultsStat("Bosses beaten", text);
        portResultsStat("Loadout", LOADOUT_NAMES[run.loadout]);
        if (run.from > 1) {
            portResultsStat("Start at", GetNameOf(GetRushBoss(run.from - 1)));
        }
        portResultsBattleStats(nullptr);
        if (how != HOW_WON) {
            snprintf(text, sizeof(text), "%d/%d", run.step, run.steps);
            portResultsFell(text, run.next);
        }
    } else if (run.mode == PORT_MODE_ENDLESS_PIT) {
        portResultsBegin("endless_pit", "Endless Glitz Pit", GetOutcome(how), 0);
        portResultsSubtitleInts("Round %d", run.step, 0);
        portResultsTime(run.ms, 0);
        portResultsStatInt("Rounds won", run.step - 1, PORT_RESULTS_HIGHER);
        portResultsBattleStats(nullptr);
        if (how != HOW_LEFT) {
            snprintf(text, sizeof(text), portTr("Round %d"), run.step);
            portResultsFell(text, run.next);
        }
    } else {
        snprintf(text, sizeof(text), "refight.%d.%d", run.step - 1, run.loadout);
        portResultsBegin(text, "Boss refights", GetOutcome(how), 0);
        portResultsSubtitle(run.next);
        portResultsTime(run.ms, how == HOW_WON ? PORT_RESULTS_AUTO : 0);
        portResultsBattleStats(nullptr);
        if (how == HOW_LOST) {
            portResultsFell(nullptr, run.next);
        }
    }
    portResultsActions(PORT_RESULTS_RETRY | PORT_RESULTS_MODES | PORT_RESULTS_LEAVE, Retry);
    portResultsShow(PORT_RESULTS_IN_FIELD);
}

/** What the Playbill pays for the run (port/playbill.h). */
void PayPlaybill(How how) {
    const PortModeStatus& run = s_Status;
    if (run.mode == PORT_MODE_ENDLESS_PIT) {
        const int rounds = run.step - 1;
        portModePlayed(PB_PIT);
        if (rounds >= 50) {
            portModeGoal(PB_PIT, "floor50");
        }
        if (rounds >= 100) {
            portModeGoal(PB_PIT, "floor100");
        }
        if (rounds >= 25) {
            portModeRank(PB_PIT, std::min(4, rounds / 25));
        }
        return;
    }
    portModePlayed(PB_BOSSES);
    if (run.mode == PORT_MODE_REFIGHT) {
        if (how == HOW_WON && run.v2 != 0 && !s_Fights.empty()) {
            const PortModeFight& fight = s_Fights.back();
            if ((fight.medals & PORT_MEDAL_UNTOUCHED) != 0) {
                portModeGoal(PB_BOSSES, "no_damage");
                portModeRank(PB_BOSSES, 3);
            }
            if ((fight.medals & PORT_MEDAL_PAR) != 0) {
                char key[24];
                snprintf(key, sizeof(key), "boss%d_par", fight.boss);
                portModeReward(PB_BOSSES, PB_REWARD_BONUS, 5, key);
            }
        }
        return;
    }
    // Only a whole rush counts, from the first boss to the last.
    if (how != HOW_WON || run.from > 1 || run.step < run.steps) {
        return;
    }
    if (run.remix > 0) {
        portModeGoal(PB_BOSSES, "rush2");
        portModeRank(PB_BOSSES, run.v2 != 0 && (run.twists & PORT_TWIST_NO_ITEMS) != 0 ? 5 : 4);
    } else {
        const bool isAllPar = run.v2 != 0 && std::all_of(s_Fights.begin(), s_Fights.end(), [](const PortModeFight& fight) {
            return (fight.medals & PORT_MEDAL_PAR) != 0;
        });
        portModeGoal(PB_BOSSES, "rush");
        portModeRank(PB_BOSSES, isAllPar ? 2 : 1);
    }
}

features::EachFrame s_Frame([] {
    if (!hud::IsInGame() && !features::IsModeOn()) {
        s_Asked = Asked();  // the file it was asked in is gone
        if (s_HasBegun) {
            // The player went to the title in the middle of it: nothing of it counts.
            s_HasBegun = false;
            s_How = HOW_NONE;
        }
        s_Status = PortModeStatus();  // (a run won in one file would count in the next one that is loaded)
        return;
    }
    if (s_HasBegun && !features::IsModeOn()) {
        // The player's file is back, and what the run pays goes into it.
        s_HasBegun = false;
        const How how = s_How == HOW_NONE ? HOW_LOST : s_How;
        s_How = HOW_NONE;
        if (online::IsRoomModeMissed()) {
            s_Status = PortModeStatus();
            return;
        }
        if (how == HOW_LEFT) {
            s_Status.finished = 3;
            if (s_Status.v2 != 0) {
                portModeV2Left(&s_Status);
            } else {
                ShowResults(how);
            }
            s_Status = PortModeStatus();
            return;
        }
        s_Status.finished = how == HOW_WON ? 1 : 2;
        PayPlaybill(how);
        if (s_Status.v2 == 0) {
            ShowResults(how);
        }
    }
    if (s_Queued.mode != PORT_MODE_NONE && features::IsFieldFree() && !features::IsModeOn()) {
        // (a leaderboard's run, asked for at start-up)
        const Asked asked = s_Queued;
        s_Queued = Asked();
        Ask(asked);
    }
});

}  // namespace
}  // namespace pce

using namespace pce;

extern "C" {

const PortModeStatus* portModeStatus(void) {
    if (IsRunning() && s_How == HOW_NONE) {
        s_Status.ms = static_cast<unsigned long long>(GetTime() - s_Began);
    }
    return &s_Status;
}

int portModeStart(int mode, int loadout, const char** why) {
    if (mode == PORT_MODE_ENDLESS_PIT && hud::IsInGame() && portModePitUnlocked() == 0) {
        *why = "The endless Glitz Pit opens once the story's Glitz Pit is done.";
        return 0;
    }
    Asked asked;
    asked.mode = mode;
    asked.loadout = loadout;
    asked.first = mode == PORT_MODE_BOSS_RUSH ? portModeRushStart() : 0;
    return TryAsk(asked, why);
}

int portModeStartRemix(int tier, int loadout, const char** why) {
    if (portStateSyncOn() != 0) {
        *why = "Remixed bosses are off during online play.";
        return 0;
    }
    Asked asked;
    asked.mode = PORT_MODE_BOSS_RUSH;
    asked.loadout = loadout;
    asked.remix = std::clamp(tier, 1, static_cast<int>(PORT_BR2_TIERS));
    asked.first = portModeRushStart();
    return TryAsk(asked, why);
}

int portModeRefight(int boss, int loadout, const char** why) {
    if (boss < 0 || boss >= CountBosses()) {
        *why = "No such boss.";
        return 0;
    }
    if (hud::IsInGame() && portModeBossBeaten(boss) == 0) {
        *why = "Beat this boss in the story first.";
        return 0;
    }
    Asked asked;
    asked.mode = PORT_MODE_REFIGHT;
    asked.loadout = loadout;
    asked.first = boss;
    return TryAsk(asked, why);
}

int portModePm64Fight(int fight, int loadout, const char** why) { return portModePm64FightAs(fight, loadout, 0, why); }
int portModePm64FightAs(int fight, int loadout, int early, const char** why) {
    if (fight < 0 || fight >= PM64_FIGHTS) {
        *why = "No such boss.";
        return 0;
    }
    if (!portPm64BossesReady()) {
        *why = portPm64Linked() == PM64_NONE ? "Link your Paper Mario ROM first." : "Not during online play or a replay.";
        return 0;
    }
    Asked asked;
    asked.mode = PORT_MODE_REFIGHT;
    asked.loadout = loadout;
    asked.first = CountOwnBosses() + fight;
    asked.isEarly = early != 0 && portPm64FightHasEarly(fight) != 0;
    return TryAsk(asked, why);
}

void portModeQueue(int mode, int loadout) {
    s_Queued = Asked();
    s_Queued.mode = mode;
    s_Queued.loadout = loadout;
}
void portModeQueueRemix(int tier, int loadout) {
    portModeQueue(PORT_MODE_BOSS_RUSH, loadout);
    s_Queued.remix = std::clamp(tier, 1, static_cast<int>(PORT_BR2_TIERS));
}

void portModeStop(void) {
    if (s_Asked.mode != PORT_MODE_NONE) {
        s_Asked = Asked();
        runs::CancelStart(MODE);
    } else if (IsRunning()) {
        s_IsStopped = true;
        StopBattle();
    }
}

int portModeFightCount(void) { return static_cast<int>(s_Fights.size()); }
const PortModeFight* portModeFightAt(int i) {
    return i >= 0 && i < portModeFightCount() ? &s_Fights[static_cast<size_t>(i)] : nullptr;
}
unsigned long long portModeRemixSplit(int boss) { return boss >= 0 && boss < RUSH_BOSSES ? s_Splits[boss] : 0; }
const char* portModeStepName(int step) { 
    if (s_Status.mode == PORT_MODE_BOSS_RUSH) {
        return step >= 1 && step <= s_Status.steps ? GetNameOf(GetRushBoss(step - 1)) : nullptr;
    }
    return step >= 1 && step <= CountOwnBosses() + PM64_FIGHTS ? GetNameOf(step - 1) : nullptr;
}

int portModeBossCount(void) { return CountBosses(); }
const char* portModeBossName(int boss) { return boss >= 0 && boss < CountBosses() ? GetNameOf(boss) : ""; }
int portModeBossBeaten(int boss) {
    if (GetPm64Fight(boss) >= 0) {
        return 1;  // (these are open from the start)
    }
    return boss >= 0 && boss < CountBosses() && hud::IsInGame() && kit::IsBossBeaten(static_cast<size_t>(boss)) ? 1 : 0;
}
int portModeBossPar(int boss) { return GetPm64Fight(boss) >= 0 ? PM64_PAR : boss >= 0 && boss < CountBosses() ? BOSSES[static_cast<size_t>(boss)].par : 0; }

int portModeRushStartCount(void) { return RUSH_BOSSES + (portPm64BossesReady() ? 1 : 0); }
const char* portModeRushStartName(int choice) { return choice == RUSH_BOSSES ? "Paper Mario 64 bosses only" : portModeBossName(choice); }
int portModeRushStart(void) { return __atomic_load_n(&s_RushFrom, __ATOMIC_SEQ_CST); }
void portModeRushStartSet(int choice) { __atomic_store_n(&s_RushFrom, choice >= 0 && choice < portModeRushStartCount() ? choice : 0, __ATOMIC_SEQ_CST); }

int portModePitUnlocked(void) { return hud::IsInGame() && kit::IsPitOpen() ? 1 : 0; }

const char* portBossRush2Telegraph(void) { return s_Phase.empty() ? nullptr : s_Phase.c_str(); }

}  // extern "C"
