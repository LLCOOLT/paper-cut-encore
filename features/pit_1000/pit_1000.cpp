// Paper Cut's Pit of 1000 (extern/paper_cut/include/port/pit1000.h) in this game's battles: a rest every ten floors, a boss
// every fifty, a new rule every hundred, enemies that grow with the depth, and a run that is kept every ten floors. Every
// floor follows from the seed and its number alone, so a kept run goes on as it would have. The numbers are those of the
// GameCube version (port/src/aurora/pit1000_aurora.c and pit1000_rules_aurora.c); which battles there are is this game's.
//
// The rest's rewards and Mario's things are the Roguelike's (features/roguelike/stops.cpp), as there; the battles' strength,
// the rules and the kept belongings are features/runs'.
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <algorithm>
#include <iterator>
#include <string>
#include <vector>

#include "battle_kit/battle_kit.h"
#include "battle_kit/setup.h"
#include "boss_rush/remix.h"
#include "framework/kit.h"
#include "framework/mode.h"
#include "hud/hud.h"
#include "paper_cut/fights_rules.h"
#include "paper_cut/runs_start.h"
#include "port/achievements.h"
#include "port/date_seed.h"
#include "port/pit1000.h"
#include "port/playbill.h"
#include "port/playmodes.h"
#include "port/replay.h"
#include "port/results.h"
#include "port/rogue.h"
#include "port/run_history.h"
#include "port/settings.h"
#include "port/tr.h"
#include "pouch/pouch.h"
#include "replays/replays.h"
#include "roguelike/run.h"
#include "runs/runs.h"
#include "wld/btl/unit/btlunit.h"

extern "C" void portDifficultyOverride(int hpPercent, int attackPercent);  // features/paper_cut/fights_rules.cpp

namespace pce {
namespace {

using namespace kit;

const char MODE[] = "pit_1000";
const char KEPT[] = "pit_1000";               // Mario's things of the kept run (features/runs), its next floor and its seed
const char KEPT_NUMBERS[] = "pit_1000_run.txt";  // what else there is to keep
const int REST_FLOORS = 10, BOSS_FLOORS = 50, RULE_FLOORS = 100;
const int DEEPEST_CHAPTER = 9;                // Bonetail's

/** Where the enemies past floor 100 come from: the area of the map names, and the chapter whose strength they have. */
struct Area {
    const char* name;
    int chapter;
};
const Area AREAS[] = {{"jon", -1}, {"tik", 2}, {"hei", 1}, {"gon", 1}, {"win", 2}, {"mri", 2}, {"tou", 3}, {"jin", 4},
                      {"gra", 4},  {"dou", 5}, {"muj", 5}, {"eki", 6}, {"bom", 6}, {"moo", 7}, {"aji", 7}, {"las", 8}};
const size_t IRON_TWINS = 10;  // in kit::TEAMS: only Yoshi can hurt them
const int PIT_SETS = 10;  // of the Pit's own battles, one for every ten floors

// The boss floors have the remixed bosses of the boss rush; which chapters each stands for, in the order of kit::BOSSES. Its last,
// the Shadow Queen, isn't one: her fight is two battles.
const int BOSS_CHAPTERS[] = {0, 0, 1, 1, 2, 2, 3, 4, 5, 5, 6, 7, 8, 8, 8};
const char BONETAIL[] = "jon_100_01_off_1";

// The bits of runs::SetFoes, which are in the order of Paper Cut's rules; these two are also in the strength it shows.
const int RULE_DOUBLE_DAMAGE = 3, RULE_DOUBLE_HP = 7;

enum Start { START_NEW, START_CONTINUE, START_BOARD };
Start s_Start = START_NEW;

struct Run {
    bool isOn = false, isBoard = false;
    unsigned seed = 0;
    int floor = 1, first = 1, deepest = 0;
    int kind = PIT1000_BATTLE;
    int chapter = 0;
    unsigned long long timeBefore = 0;  // played on other days
    int began = 0;
    std::string cause;  // the first enemy of the last battle
} s_Run;

/** The last run that ended, or was left. */
struct Ending {
    Run run;
    int result = PIT1000_LEFT, level = 0;
    unsigned long long time = 0;
    bool isNew = false;   // told of once the player's file is back
    bool isOver = false;  // it can't be continued
} s_Ending;
int s_EndCount = 0;
bool s_HasBegun = false;
int s_KeptFloor = -1;  // where the kept run goes on; 0: none is kept; -1: not looked yet

unsigned long long GetRunTime() { return s_Run.timeBefore + static_cast<unsigned long long>(std::max(GetTime() - s_Run.began, 0)); }

int GetKeptFloor() {
    if (s_KeptFloor < 0) {
        const int floor = runs::GetKept(KEPT, 0);
        s_KeptFloor = floor >= 1 && floor <= PIT1000_FLOORS && runs::GetKept(KEPT, 1) > 0 ? floor : 0;
    }
    return s_KeptFloor;
}

// ---------------------------------------------------------------------------------------------------------------------
// The floors
// ---------------------------------------------------------------------------------------------------------------------

/** What is on a floor: a rest has no battle. */
struct Floor {
    int kind = PIT1000_BATTLE;
    int chapter = 0;
    std::string battle;
    int boss = -1;  // the remixed one, by its place in kit::BOSSES
};

/** Which boss is on a floor: one within a chapter of the depth. The same seed has the same one as in Paper Cut. */
int ChooseBoss(unsigned seed, int number) {
    const int chapter = number < 100 ? 1 : std::min(1 + (number - 100) / 100, 8);
    std::vector<int> near;
    for (size_t i = 0; i < std::size(BOSS_CHAPTERS); i++) {
        if (abs(BOSS_CHAPTERS[i] - chapter) <= 1) {
            near.push_back(static_cast<int>(i));
        }
    }
    unsigned hash = 0x811C9DC5u;
    hash = (hash ^ seed) * 16777619u;
    hash = (hash ^ static_cast<unsigned>(number)) * 16777619u;
    hash ^= hash >> 15;
    return near[hash % near.size()];
}

/** How strong the remix is, 0 to 2. */
int GetBossStrength(int number) { return number < 300 ? 0 : number < 700 ? 1 : 2; }

Floor PlanFloor(unsigned seed, int number) {
    Floor floor;
    PortSeedRand random;
    portSeedRandInit(&random, seed ^ (static_cast<unsigned>(number) * 0x9E3779B1u));
    const auto draw = [&random](size_t count) { return static_cast<int>(portSeedRandNext(&random, static_cast<unsigned>(count))); };
    const auto chooseInPit = [&](int set) {
        floor.chapter = set;
        floor.battle = runs::ChooseBattle("jon", set == 0 ? "jon_01_" : "jon_" + std::to_string(set) + "1_", draw(10000));
    };
    if (number % BOSS_FLOORS == 0) {
        floor.kind = PIT1000_BOSS;
        floor.battle = BONETAIL;
        floor.chapter = DEEPEST_CHAPTER;
        if (number != 100 && number != PIT1000_FLOORS) {
            floor.boss = ChooseBoss(seed, number);
            floor.battle = BOSSES[static_cast<size_t>(floor.boss)].battle;
            floor.chapter = BOSS_CHAPTERS[floor.boss];
        }
    } else if (number % REST_FLOORS == 0) {
        floor.kind = PIT1000_REST;
        floor.chapter = std::min((number - 1) / 10, DEEPEST_CHAPTER);
    } else if (number < 100) {
        chooseInPit((number - 1) / 10);
    } else {
        const Area& area = AREAS[draw(std::size(AREAS))];
        if (area.chapter < 0) {
            chooseInPit(draw(PIT_SETS));
        } else if (strcmp(area.name, "tou") == 0) {
            // The Glitz Pit's are its teams, without the champion.
            size_t team;
            do {
                team = 1 + static_cast<size_t>(draw(19));
            } while (team == IRON_TWINS);
            floor.chapter = area.chapter;
            floor.battle = TEAMS[team].battle;
        } else {
            floor.chapter = area.chapter;
            floor.battle = runs::ChooseBattle(area.name, std::string(area.name) + "_", draw(10000));
        }
    }
    return floor;
}

/** The enemies' HP and attack on a floor in percent, without the doubles of the rules; 0 before floor 100: as they are. */
void GetStrength(int number, int chapter, int* hp, int* attack) {
    *hp = *attack = 0;
    if (number < 100) {
        return;
    }
    const int depth = (number - 100) / 10, before = DEEPEST_CHAPTER - std::clamp(chapter, 0, DEEPEST_CHAPTER);
    // A Mario who may keep growing meets enemies that do: twice the limit with doubled stat caps, none with those up to 999.
    const int caps = std::clamp(fights::GetRule("stat_caps"), 0, 2);
    const int mostHp = caps == 0 ? 400 : caps == 1 ? 800 : 100000, mostAttack = caps == 0 ? 250 : caps == 1 ? 400 : 100000;
    *hp = std::min(100 + 10 * depth, mostHp) * (100 + 40 * before) / 100;
    *attack = std::min(100 + 5 * depth, mostAttack) * (100 + 30 * before) / 100;
}

void ApplyRules() {
    int hp, attack;
    GetStrength(s_Run.floor, s_Run.chapter, &hp, &attack);
    portDifficultyOverride(hp, attack);
    runs::SetFoes(100, 100, (1u << portPit1000RulesAt(s_Run.floor)) - 1);
}

// ---------------------------------------------------------------------------------------------------------------------
// The run
// ---------------------------------------------------------------------------------------------------------------------

void DropRun() {
    if (portReplayPlaying() != 0) {
        return;  // (the kept run is the player's, not the replay's)
    }
    runs::DropKept(KEPT);
    WriteLines(KEPT_NUMBERS, {});
    s_KeptFloor = 0;
}

/** From here the run can go on another day, with floor `next`. */
void KeepRun(int next) {
    if (s_Run.isBoard || portReplayPlaying() != 0) {
        return;
    }
    const std::string numbers = std::to_string(s_Run.first) + " " + std::to_string(s_Run.deepest) + " " + std::to_string(GetRunTime()) + " " +
                                std::to_string(pouch::g_PouchData->level);
    if (WriteLines(KEPT_NUMBERS, {numbers}) && runs::KeepRun(KEPT, next, static_cast<int>(s_Run.seed))) {
        s_KeptFloor = next;
    }
}

struct KeptNumbers {
    int first = 1, deepest = 0, level = 0;
    unsigned long long time = 0;
};
KeptNumbers ReadKeptNumbers() {
    KeptNumbers kept;
    for (const std::string& line : ReadLines(KEPT_NUMBERS)) {
        sscanf(line.c_str(), "%d %d %llu %d", &kept.first, &kept.deepest, &kept.time, &kept.level);
    }
    return kept;
}

/** A new run takes the place of the kept one, which is over with this. */
void GiveUpKept() {
    if (GetKeptFloor() > 0) {
        const KeptNumbers kept = ReadKeptNumbers();
        PortPit1000Run run = {};
        run.day = portLocalDay();
        run.seed = static_cast<unsigned>(runs::GetKept(KEPT, 1));
        run.start = kept.first;
        run.reached = std::max(kept.deepest, 1);
        run.result = PIT1000_LEFT;
        run.level = kept.level;
        run.ms = kept.time;
        portPit1000HistoryAdd(&run);
    }
    DropRun();
}

void EndRun(int result) {
    if (!s_Run.isOn) {
        return;
    }
    s_Ending.run = s_Run;
    s_Ending.result = result;
    s_Ending.level = pouch::g_PouchData->level;
    s_Ending.time = GetRunTime();
    s_Ending.isOver = result != PIT1000_LEFT || s_Run.isBoard;
    const bool isTold = !replays::IsEnding();  // (a replay that was stopped has no end to tell)
    s_Ending.isNew = isTold;
    if (result != PIT1000_LOST) {
        s_Ending.run.cause.clear();
    }
    s_EndCount += isTold ? 1 : 0;
    s_Run.isOn = false;
    if (s_Ending.isOver && !s_Run.isBoard) {
        DropRun();
    }
    const char* const WORDS[] = {"left", "won", "lost"};
    fprintf(stderr, "[mode] pit of 1000: %s on floor %d\n", WORDS[result], s_Ending.run.floor);
}

/** One of the Roguelike's windows as this kit's page. */
void ShowWindow(const rogue::Window& window) {
    std::vector<Row> rows;
    for (const rogue::Window::Row& row : window.rows) {
        rows.push_back({row.text, row.choose});
    }
    rows.push_back({window.last, window.leave});
    Ask(window.text, rows);
}

class Pit : public Mode {
public:
    void Begin() override {
        const Start start = s_Start;
        s_Start = START_NEW;
        s_Run = Run();
        s_Run.isBoard = start == START_BOARD;
        portRunStatsBegin();
        if (start == START_CONTINUE && GetKeptFloor() > 0 && runs::TakeKept(KEPT)) {
            const KeptNumbers kept = ReadKeptNumbers();
            s_Run.seed = static_cast<unsigned>(runs::GetKept(KEPT, 1));
            s_Run.floor = GetKeptFloor();
            s_Run.first = kept.first;
            s_Run.deepest = kept.deepest;
            s_Run.timeBefore = kept.time;
        } else {
            const int* const seed = portSettingsFind("pit1000_seed");
            s_Run.seed = s_Run.isBoard ? PIT1000_BOARD_SEED : seed != nullptr && *seed != 0 ? static_cast<unsigned>(*seed) : 1u + static_cast<unsigned>(Draw(99999));
            if (!s_Run.isBoard) {
                GiveUpKept();
            }
        }
        s_Run.isOn = s_HasBegun = true;
        s_Run.began = GetTime();
        if (s_Run.floor == 1) {
            KeepRun(1);
        }
        fprintf(stderr, "[mode] pit of 1000: floor %d, seed %u\n", s_Run.floor, s_Run.seed);
        BeginFloor();
    }

    void Next() override {
        if (!s_Run.isOn) {
            return;  // nothing more to show: the mode is over
        }
        if (m_IsDone) {
            LeaveFloor();
            return;
        }
        if (const int partner = rogue::TakeGuestPartner()) {
            SetPartner(partner);
        }
        ApplyRules();
        if (s_Run.kind == PIT1000_REST || m_Battle.empty()) {
            m_IsDone = true;
            if (s_Run.kind == PIT1000_REST) {
                GiveRest();
            }
            LeaveFloorWithoutPage();
            return;
        }
        kit::Battle battle;
        battle.name = m_Battle;
        if (m_Boss >= 0) {
            Remix::Strengthen(&battle, GetBossStrength(s_Run.floor));
        }
        Fight(battle);
    }

    // (the floor and its kind are in the run's box over the picture)
    void Setup() override {
        m_Dealt = 0;
        s_Run.cause = rogue::GetFirstFoe();
        if (m_Boss >= 0) {
            m_Remix.Begin(static_cast<size_t>(m_Boss), GetBossStrength(s_Run.floor));
        }
    }

    void Frame() override {
        if (m_Boss >= 0) {
            m_Remix.Frame();
        }
    }

    void Hit(wld::btl::unit::BTLUNIT* attacker, wld::btl::unit::BTLUNIT* target) override {
        if (m_Boss >= 0) {
            m_Remix.Hit(attacker, target);
        }
    }

    int Strike(wld::btl::unit::BTLUNIT* target, int damage) override {
        const int kept = m_Boss >= 0 ? m_Remix.Strike(target, damage) : damage;
        m_Dealt += kept;
        return kept;
    }

    void End() override {
        if (m_Boss >= 0) {
            m_Remix.FinishBattle();
        }
        const Result& result = GetResult();
        runs::TellBattle(result, m_Dealt);
        if (!s_Run.isOn || result.isFled) {
            return;  // (who runs away meets the same enemies again)
        }
        if (!result.isWon) {
            EndRun(result.isInterrupted ? PIT1000_LEFT : PIT1000_LOST);
            return;
        }
        m_IsDone = true;
        if (s_Run.kind == PIT1000_BOSS && s_Run.floor < PIT1000_FLOORS) {
            GiveRest();
        }
    }

private:
    void BeginFloor() {
        const Floor floor = PlanFloor(s_Run.seed, s_Run.floor);
        s_Run.kind = floor.kind;
        s_Run.chapter = floor.chapter;
        m_Battle = floor.battle;
        m_Boss = floor.boss;
        m_IsDone = false;
        if (s_Run.floor % RULE_FLOORS == 0) {
            const int rule = portPit1000RulesAt(s_Run.floor) - 1;
            Show(Say("PIT_1000_NEW_RULE", {Number(s_Run.floor), Plain(portTr(portPit1000RuleName(rule))), Plain(portTr(portPit1000RuleAbout(rule)))}));
        }
    }

    rogue::Guest GetGuest() const {
        rogue::Guest guest;
        guest.seed = s_Run.seed ^ 0x1000u;
        guest.floor = s_Run.floor;
        guest.open = ShowWindow;
        return guest;
    }

    /** Everybody is healed, and Mario may take one of three things. */
    void GiveRest() {
        Rest(100);
        rogue::OpenGuestDraft(GetGuest());
    }

    /** The floor is done: the next, or after every tenth the question whether Mario goes on, since here he can't use a menu. */
    void LeaveFloor() {
        s_Run.deepest = std::max(s_Run.deepest, s_Run.floor);
        if (s_Run.floor >= PIT1000_FLOORS) {
            EndRun(PIT1000_WON);
            return;
        }
        if (s_Run.floor % REST_FLOORS == 0 && !m_IsAsked) {
            KeepRun(s_Run.floor + 1);
            AskOn();
            return;
        }
        m_IsAsked = false;
        s_Run.floor++;
        BeginFloor();
        // (the floor's card, if there is one, comes first; then Next is asked again)
        if (s_Run.floor % RULE_FLOORS != 0) {
            Next();
        }
    }
    void LeaveFloorWithoutPage() {
        if (s_Run.kind != PIT1000_REST) {
            fprintf(stderr, "[mode] pit of 1000: no battle on floor %d\n", s_Run.floor);
            LeaveFloor();
        }
    }

    void AskOn() {
        std::vector<Row> rows;
        rows.push_back({Say("PIT_1000_YES"), [this] { m_IsAsked = true; }});
        rows.push_back({rogue::Say("THINGS_OPEN"), [this] {
            rogue::Guest guest = GetGuest();
            guest.back = [this] { AskOn(); };
            rogue::OpenGuestThings(guest);
        }});
        rows.push_back({Say("PIT_1000_STOP"), [] { EndRun(PIT1000_LEFT); }});
        Ask(Say(s_Run.isBoard ? "PIT_1000_DEEPER_BOARD" : "PIT_1000_DEEPER", {Number(s_Run.floor)}), rows);
    }

    int m_Boss = -1;  // the remixed boss of the floor, by its place in kit::BOSSES
    Remix m_Remix;
    std::string m_Battle;
    bool m_IsDone = false;   // with this floor
    bool m_IsAsked = false;  // and goes on
    int m_Dealt = 0;
};

const ModeEntry s_Entry(MODE, [] { return static_cast<Mode*>(new Pit); });

// ---------------------------------------------------------------------------------------------------------------------
// The start and the end
// ---------------------------------------------------------------------------------------------------------------------

bool TryStart(Start start, const char** why) {
    *why = runs::GetStartRefusal(MODE);
    if (*why == nullptr && s_Run.isOn) {
        *why = "A run is under way.";
    }
    if (*why == nullptr && portPitCoopUnlocked() == 0) {
        *why = "The Pit of 100 Trials opens once this file has found it (or after chapter 2).";
    }
    if (*why == nullptr && start == START_CONTINUE && GetKeptFloor() == 0) {
        *why = "No run is kept to continue.";
    }
    if (*why != nullptr) {
        return false;
    }
    s_Start = start;
    runs::AskStart(MODE);
    return true;
}

/** The buttons of the results page; those that aren't a start are its own. */
int Retry(unsigned action) {
    const char* why = nullptr;
    if (action != PORT_RESULTS_RETRY && action != PORT_RESULTS_NEXT) {
        return 0;
    }
    if (!TryStart(action == PORT_RESULTS_NEXT ? START_CONTINUE : s_Ending.run.isBoard ? START_BOARD : START_NEW, &why)) {
        fprintf(stderr, "[mode] pit of 1000: not again: %s\n", why);
    }
    return 1;
}

void ShowResults(int reached) {
    const Run& run = s_Ending.run;
    char text[64];
    const bool isWon = s_Ending.result == PIT1000_WON;
    portResultsBegin(run.isBoard ? "pit1000.board" : "pit1000", "Pit of 1000",
                     isWon ? PORT_RESULTS_WON : s_Ending.result == PIT1000_LOST ? PORT_RESULTS_LOST : PORT_RESULTS_LEFT, 0);
    portResultsSubtitleInts("Floor %d", run.floor, 0);
    portResultsTime(s_Ending.time, isWon ? PORT_RESULTS_AUTO : 0);
    portResultsStatInt("Deepest floor", reached, PORT_RESULTS_HIGHER);
    portResultsStatInt("Level", s_Ending.level, PORT_RESULTS_PLAIN);
    portResultsBattleStats(nullptr);
    if (s_Ending.result == PIT1000_LOST) {
        snprintf(text, sizeof(text), portTr("Floor %d"), run.floor);
        portResultsFell(text, run.cause.empty() ? nullptr : run.cause.c_str());
    }
    snprintf(text, sizeof(text), "%u", run.seed);
    portResultsCode("Seed", text);
    portResultsActions(PORT_RESULTS_RETRY | (s_Ending.isOver ? 0u : PORT_RESULTS_NEXT) | PORT_RESULTS_MODES | PORT_RESULTS_LEAVE, Retry);
    if (!s_Ending.isOver) {
        portResultsNextLabel("Continue");
    }
    portResultsRetryLabel("New run");
    portResultsShow(PORT_RESULTS_IN_FIELD);
}

void TellEnding() {
    const Run& run = s_Ending.run;
    s_Ending.isNew = false;
    const int reached = std::max(run.deepest, run.floor);
    if (s_Ending.isOver) {
        PortPit1000Run line = {};
        line.day = portLocalDay();
        line.seed = run.seed;
        line.start = run.first;
        line.reached = reached;
        line.result = s_Ending.result;
        line.level = s_Ending.level;
        line.ms = s_Ending.time;
        snprintf(line.cause, sizeof(line.cause), "%s", run.cause.c_str());
        portPit1000HistoryAdd(&line);
        portModePlayed(PB_PIT);
        if (run.first == 1) {
            portAchievementCounterMax("pit1000_floor", reached);
        }
        if (s_Ending.result == PIT1000_WON) {
            portAchievementCounterMax("pit1000_won", 1);
        }
        if (reached >= 50) {
            portModeGoal(PB_PIT, "floor50");
        }
        if (reached >= 100) {
            portModeGoal(PB_PIT, "floor100");
        }
        if (reached >= 25) {
            portModeRank(PB_PIT, reached >= 200 ? 5 : reached >= 100 ? 4 : reached / 25);
        }
    }
    ShowResults(reached);
}

features::EachFrame s_Frame([] {
    if (features::IsModeOn()) {
        return;
    }
    if (s_HasBegun) {
        s_HasBegun = false;
        portDifficultyOverride(0, 0);
        EndRun(PIT1000_LEFT);  // (if it wasn't over: the player went to the title)
    }
    if (s_Ending.isNew && hud::IsInGame()) {
        // The player's file is back, and what the run pays goes into it.
        TellEnding();
    }
});

}  // namespace

/** For the tests: another run was kept past this file. */
void LookForKeptPit() { s_KeptFloor = -1; }

}  // namespace pce

using namespace pce;

extern "C" {

int portPit1000Start(const char** why) { return TryStart(START_NEW, why) ? 1 : 0; }
int portPit1000StartBoard(const char** why) { return TryStart(START_BOARD, why) ? 1 : 0; }
int portPit1000Continue(const char** why) { return TryStart(START_CONTINUE, why) ? 1 : 0; }
int portPit1000CanContinue(void) { return !s_Run.isOn && GetKeptFloor() > 0 ? 1 : 0; }
int portPit1000KeptFloor(void) { return portPit1000CanContinue() != 0 ? GetKeptFloor() : 0; }

void portPit1000Stop(void) {
    if (s_Run.isOn) {
        EndRun(PIT1000_LEFT);
        features::LeaveMode();
    }
}

int portPit1000Active(void) { return s_Run.isOn ? 1 : 0; }
int portPit1000Floor(void) { return s_Run.isOn ? s_Run.floor : 0; }
int portPit1000FloorKind(void) { return s_Run.isOn ? s_Run.kind : PIT1000_BATTLE; }
unsigned portPit1000Seed(void) { return s_Run.seed; }
unsigned long long portPit1000Elapsed(void) { return s_Run.isOn ? GetRunTime() : 0; }

void portPit1000Scale(int* hpPercent, int* attackPercent) {
    const int rules = portPit1000RulesAt(s_Run.floor);
    GetStrength(s_Run.floor, s_Run.chapter, hpPercent, attackPercent);
    *hpPercent *= rules > RULE_DOUBLE_HP ? 2 : 1;
    *attackPercent *= rules > RULE_DOUBLE_DAMAGE ? 2 : 1;
}

int portPit1000Result(int* result, int* floor, unsigned long long* ms) {
    *result = s_Ending.result;
    *floor = s_Ending.run.floor;
    *ms = s_Ending.time;
    return s_EndCount;
}
const char* portPit1000ResultCause(void) { return s_Ending.run.cause.c_str(); }

}  // extern "C"
