// The run: what Mario has in it, where he is on the tour, and the run that is kept in the save folder to go on another day.
// The player's own file is put back by the framework, as after every mode. How a run is started and what its pages show is
// Paper Cut's (port/rogue.h, rogue_meta.h); at the end is what they ask.
#include "encore/steady.h"
#include "roguelike/run.h"
#include "roguelike/shared_run.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <algorithm>
#include <memory>
#include <random>
#include <sstream>
#include <string>
#include <utility>

#include "as/context.h"
#include "as/register.h"
#include "as/string.h"
#include "encore/pilot_battle.h"
#include "framework/kit.h"
#include "framework/mode.h"
#include "framework/package.h"
#include "framework/settings.h"
#include "msg/manager.h"
#include "nn/os/os_Tick.h"
#include "nn/util/util_CharacterEncoding.h"
#include "paper_cut/linked_members.h"
#include "online/online.h"
#include "online/room_mode.h"
#include "paper_cut/runs_start.h"
#include "port/date_seed.h"
#include "port/labs.h"
#include "port/replay.h"
#include "port/results.h"
#include "port/rogue.h"
#include "port/rogue_meta.h"
#include "port/rogue_profile.h"
#include "port/run_history.h"
#include "port/settings.h"
#include "port/statesync.h"
#include "port/tr.h"
#include "port/ui_kit.h"
#include "pouch/gsw_event.h"
#include "pouch/pouch.h"
#include "pouch/switch.h"
#include "replays/replays.h"
#include "../pm64_guests/pm64_guests.h"
#include "wld/btl/battle.h"
#include "wld/btl/data/unit_data.h"
#include "wld/btl/unit/btlunit.h"
#include "wld/btl/unit/unit_fix_data.h"
#include "wld/fld/manager.h"
#include "wld/fld/maplink/manager.h"
#include "wld/fld/npc/manager.h"
#include "wld/fld/npc/npc.h"
#include "wld/fld/player/player.h"

namespace pce {
namespace rogue {
namespace {

const char RUN_FILE[] = "roguelike_run.txt";
const char RUN_VERSION[] = "1";

extern "C" void portDifficultyOverride(int hpPercent, int attackPercent);  // features/paper_cut/fights_rules.cpp

const char MODE[] = "roguelike";
const unsigned SEED_MAX = 99999;

/** How the mode begins the next time it is started. */
enum Start { START_NEW, START_CONTINUE, START_DAILY, START_AGAIN, START_NEW_SEED, START_ROOM };
Plan s_RoomPlan;  // of START_ROOM

int GetSetting(const char* key, int fallback) {
    const int* const value = portSettingsFind(key);
    return value != nullptr ? *value : fallback;
}

Run s_Run;
std::unique_ptr<Window> s_Window;
unsigned s_WindowCount = 0;
bool s_IsHostsPm64 = false;  // the host's setting, in a run together
int s_HostsPm64 = 0;
Guest s_Guest;  // while another run has the windows
Start s_Start = START_NEW;
bool s_MustTakeKept = false;  // the script has to give Mario the kept belongings
int s_KeptState = -1;            // whether there is a kept run; -1: not looked yet
int s_Revived = 0;            // how often Mario got up again, since the game was started
bool s_HasBegun = false;      // a run was on in the mode
int s_LastEncoreOpen = 0;     // before the last run ended
// The last run that ended. The seed is 0 before the first.
struct Ending {
    Run run;
    int result = RESULT_LEFT, level = 0;
    unsigned long long time = 0;
    bool isNew = false;  // the profile and the results page haven't had it yet
} s_Ending;
int s_EndCount = 0;     // how many ended
int s_ShownCount = -1;  // the one whose end the results page has

// ---------------------------------------------------------------------------------------------------------------------
// The battles there are
// ---------------------------------------------------------------------------------------------------------------------

struct Boss {
    const char* battle;
    int strength;
};
// The bosses of the story, by the names of their battles.
const Boss BOSSES[] = {
    {"tik_gesso", 0},           // Blooper
    {"hei_10_01_off_1", 0},     // Gold Fuzzy
    {"gon_11_01_off_1", 1},     // Hooktail
    {"win_00_04_off_1", 1},     // the Three Shadows
    {"mri_mb", 2},              // Magnus von Grapple
    {"tou_boss", 2},            // Macho Grubba
    {"jin_04_ramper", 2},       // Doopliss, in his second fight: in the first he gets up again until the story goes on
    {"muj_cortez", 3},          // Cortez
    {"rsh_06_01_off_1", 3},     // Smorg
    {"aji_mbmkII", 3},          // Magnus von Grapple 2.0
    {"las_bunbaba", 4},         // Gloomtail
    {"jon_100_01_off_1", 4},    // Bonetail
};

/** A chapter's place: a battle with its enemies in each of its rooms, and then its boss in the last. */
struct Room {
    const char* map;
    const char *in = "", *out = "";  // the ways of a room that Mario walks across, past its own enemies; none: a battle awaits him there
};
struct Area {
    const char* name;  // its text is ROGUELIKE_AREA_NAME
    Choices::Depths depths;
    std::vector<Room> rooms;
    const char* boss;
};
const Area AREAS[] = {
    {"MEADOWS", {0, 3}, {{"hei_05", "e_bero", "w_bero"}, {"hei_04", "e_bero", "w_bero"}, {"hei_03", "e_bero", "w_bero"}}, "hei_10_01_off_1"},
    {"CASTLE", {1, 4}, {{"gon_02"}, {"gon_03", "w_bero", "e_bero"}}, "gon_11_01_off_1"},
    {"WOODS", {2, 5}, {{"win_00", "w_bero", "e_bero"}, {"win_04", "w_bero", "e_bero"}}, "win_00_04_off_1"},
    {"TREE", {3, 6}, {{"mri_08", "e_bero", "w_bero"}, {"mri_11", "w_bero", "e_bero"}}, "mri_mb"},
    {"GLITZ", {4, 7}, {{"tou_03"}, {"tou_03"}}, "tou_boss"},
    {"TRAIL", {4, 7}, {{"gra_00", "w_bero", "e_bero"}, {"jin_00"}}, "jin_04_ramper"},
    {"KEY", {5, 8}, {{"dou_00", "e_bero", "w_bero"}, {"muj_05", "e_bero", "w_bero"}, {"muj_03", "e_bero", "w_bero"}}, "muj_cortez"},
    {"STATION", {6, 9}, {{"eki_02"}, {"eki_03"}}, "rsh_06_01_off_1"},
    {"FORTRESS", {7, 9}, {{"moo_01", "w_bero", "e_bero"}, {"aji_00", "w_bero", "e_bero"}, {"aji_16", "w_bero", "e_bero"}}, "aji_mbmkII"},
    {"PALACE", {8, 9}, {{"las_00", "w_bero", "e_bero"}, {"las_01", "w_bero", "e_bero"}, {"las_04", "w_bero", "e_bero"}}, "las_bunbaba"},
};

Choices GetChoices() {
    Choices choices;
    for (const Boss& boss : BOSSES) {
        choices.bosses.push_back(boss.strength);
    }
    for (const Area& area : AREAS) {
        choices.areas.push_back(area.depths);
    }
    return choices;
}

/** One battle of a floor: a boss by his battle's name, or one of the area's whose name begins with `start`. */
struct Battle {
    std::string map;      // where it is; nothing: where Mario stands
    std::string in, out;  // of a room to walk across
    std::string boss;
    std::string area, start;
    int number = 0;
};

std::vector<Battle> GetBattles() {
    std::vector<Battle> battles;
    if (!s_Run.isOn) {
        return battles;
    }
    const Floor& floor = s_Run.here();
    Battle battle;
    switch (s_Run.stop()) {
    case STOP_FIGHT:
    case STOP_TOUGH: {
        // The Pit's battles have a set for every ten floors, named by the first of them: jon_01_, jon_11_ and so on.
        const int set = std::min(floor.set + (s_Run.stop() == STOP_TOUGH ? 2 : 0), 9);
        battle.area = "jon";
        battle.start = set == 0 ? "jon_01_" : "jon_" + std::to_string(set) + "1_";
        battle.number = floor.battle;
        battles.push_back(battle);
        break;
    }
    case STOP_BOSS:
        battle.boss = BOSSES[floor.boss].battle;
        battles.push_back(battle);
        break;
    case STOP_AREA: {
        const Area& area = AREAS[floor.area];
        Random random = MakeRandom(s_Run.seed, s_Run.floor, 0xa7ea);
        for (const Room& room : area.rooms) {
            battle.map = room.map;
            battle.in = room.in;
            battle.out = room.out;
            battle.area = std::string(room.map, 3);
            battle.start = battle.area + (battle.area == "tou" ? "_rank_" : "_");
            battle.number = random.next(10000);
            battles.push_back(battle);
        }
        battle = Battle();
        battle.boss = area.boss;
        battles.push_back(battle);
        break;
    }
    default:
        break;
    }
    return battles;
}

Battle GetBattle(s32 index) {
    const std::vector<Battle> battles = GetBattles();
    return index >= 0 && static_cast<size_t>(index) < battles.size() ? battles[index] : Battle();
}

// ---------------------------------------------------------------------------------------------------------------------
// Mario at the start
// ---------------------------------------------------------------------------------------------------------------------

/** Level 1, alone, with the first boots and the first hammer; a little more on easy. */
void GiveStart(int difficulty) {
    pouch::PouchData& pouch = *pouch::g_PouchData;
    const bool isEasy = difficulty == EASY;
    for (const char* item : {"ITEM_KEY_BOOTS_LV2", "ITEM_KEY_BELLOWS", "ITEM_KEY_KAITEN_HAMMER", "ITEM_KEY_HAMMER_LV3", "ITEM_KEY_POUCH"}) {
        while (pouch.removeItem(item)) {
        }
    }
    for (const char* item : {"ITEM_KEY_BOOTS_LV1", "ITEM_KEY_HAMMER_LV1"}) {
        if (pouch.checkItem(item) == 0) {
            pouch.getItem(item);
        }
    }
    pouch.getBootsLv();  // these two also store the level
    pouch.getHammerLv();
    std::fill(std::begin(pouch.haveItems), std::end(pouch.haveItems), pouch::ITEM_NULL);
    std::fill(std::begin(pouch.haveBadges), std::end(pouch.haveBadges), pouch::ITEM_NULL);
    std::fill(std::begin(pouch.equipBadges), std::end(pouch.equipBadges), pouch::ITEM_NULL);
    std::fill(std::begin(pouch.newBadge), std::end(pouch.newBadge), false);
    pouch.level = 1;
    pouch.starPoint = 0;
    pouch.starRank = 0;
    pouch.batStageSet = 0;
    pouch.audienceCount = 0.0f;
    pouch.starStones = 0;
    pouch.ap = pouch.maxAp = pouch.pp = 0;
    pouch.coin = 0;
    pouch.starPiece = 0;
    pouch.superCoin = 0;
    pouch.majinaiCount = 0;
    pouch.majinaiLeft = 0;
    pouch.majinaiEffect = 0;
    pouch.maxHpBase = isEasy ? 15 : 10;
    pouch.maxFpBase = isEasy ? 10 : 5;
    pouch.maxBp = isEasy ? 6 : 3;
    for (pouch::PouchParty& member : pouch.party) {
        member.joined = member.away = false;
        member.lv = 0;
    }
    for (int id = 1; id < pouch::PARTY_COUNT; id++) {
        linked::PutInParty(id, id);  // (a friend stands in a place once he is picked)
    }
    pouch.reviseMarioParam();
    pouch.revisePartyParam();
    pouch.hp = pouch.maxHp;
    pouch.fp = pouch.maxFp;
    for (pouch::PouchParty& member : pouch.party) {
        member.hp = member.maxHp;
    }
    for (int i = 0; i < (isEasy ? 3 : difficulty == NORMAL ? 1 : 0); i++) {
        pouch.getItem("ITEM_USE_KINOKO");
    }
    if (isEasy) {
        pouch.getItem("ITEM_USE_HONEY_SYRUP");
    }
}

s64 GetPlayTime() { return nn::os::ConvertToTimeSpan(nn::os::Tick(pouch::g_PouchData->playTime)).GetMilliSeconds(); }

int s_TestStop = STOP_NONE, s_TestWhich = 0;
void PlanRun() {
    s_Run.tour = PlanTour(s_Run.seed, s_Run.floors, s_Run.difficulty, s_Run.encore, s_Run.has(UNLOCK_EVENTS), GetChoices());
    if (s_TestStop != STOP_NONE && s_Run.tour.size() > 1) {
        Floor& floor = s_Run.tour[1];
        for (int lane = 0; lane < LANES; lane++) {
            floor.stops[lane] = s_TestStop;
            floor.events[lane] = s_TestWhich;
        }
        floor.boss = s_TestStop == STOP_BOSS ? s_TestWhich : floor.boss;
        floor.area = s_TestStop == STOP_AREA ? s_TestWhich : floor.area;
        s_TestStop = STOP_NONE;
    }
}

unsigned MakeSeed() {
    static std::random_device s_Device;
    return pce_GetSeed(s_Device()) % SEED_MAX + 1;
}

void BeginRun(Start start) {
    s_Run = Run();
    std::fill(std::begin(s_Run.lanes), std::end(s_Run.lanes), -1);
    rogueProfileConvert();
    s_Run.isDaily = start == START_DAILY;
    if (s_Run.isDaily) {
        // The same for everybody: neither unlocks nor an encore.
        s_Run.seed = portRogueDailySeed(portDateDay());
        s_Run.difficulty = ROGUE_DAILY_DIFFICULTY;
        s_Run.floors = portRogueFloorsOf(ROGUE_DAILY_FLOORS);
    } else if (start == START_ROOM) {
        // The same for everybody here, too.
        s_Run.seed = s_RoomPlan.seed;
        s_Run.difficulty = s_RoomPlan.difficulty;
        s_Run.floors = s_RoomPlan.floors;
    } else {
        const bool isAgain = (start == START_AGAIN || start == START_NEW_SEED) && s_Ending.run.seed != 0;
        s_Run.difficulty = isAgain ? s_Ending.run.difficulty : GetSetting("rogue_difficulty", ROGUE_NORMAL);
        s_Run.floors = isAgain ? s_Ending.run.floors : portRogueFloorsOf(GetSetting("rogue_floors", 1));
        s_Run.encore = std::max(0, std::min(GetSetting("rogue_encore", 0), portRogueEncoreOpen()));
        s_Run.seed = start == START_NEW_SEED ? 0 : isAgain ? s_Ending.run.seed : static_cast<unsigned>(GetSetting("rogue_seed", 0));
        for (int unlock = 0; unlock < ROGUE_UNLOCKS && GetSetting("rogue_unlocks", 1) != 0; unlock++) {
            s_Run.unlocks |= portRogueUnlockOwned(unlock) != 0 ? 1u << unlock : 0;
        }
    }
    if (s_Run.seed == 0) {
        s_Run.seed = MakeSeed();
    }
    s_Run.isOn = true;
    s_HasBegun = true;
    s_Run.revives = s_Run.has(UNLOCK_REVIVE) + s_Run.has(UNLOCK_REVIVE_2);
    s_Run.startTime = GetPlayTime();
    PlanRun();
    GiveStart(s_Run.difficulty);
    GiveUnlocks();
    fprintf(stderr, "[mode] run: seed %u, difficulty %d, %d floors, encore %d, unlocks %u\n", s_Run.seed, s_Run.difficulty, s_Run.floors,
            s_Run.encore, s_Run.unlocks);
}

// ---------------------------------------------------------------------------------------------------------------------
// The kept run. Mario's HP, items and badges are kept by features/runs; the rest is here.
// ---------------------------------------------------------------------------------------------------------------------

std::vector<std::string> GetRunLines() {
    std::string lanes, partners, friends;
    for (int f = 1; f <= s_Run.floors; f++) {
        lanes += (f > 1 ? " " : "") + std::to_string(s_Run.lanes[f]);
    }
    for (int id = 1; id < pouch::PARTY_COUNT; id++) {
        const pouch::PouchParty& member = pouch::g_PouchData->party[id];
        partners += (id > 1 ? " " : "") + std::to_string(member.joined) + " " + std::to_string(member.lv) + " " + std::to_string(member.hp);
        friends += (id > 1 ? " " : "") + std::to_string(linked::GetWorn(id));
    }
    const auto line = [](const char* key, unsigned long long value) { return std::string(key) + "=" + std::to_string(value); };
    return {
        std::string("version=") + RUN_VERSION,
        line("seed", s_Run.seed),
        line("difficulty", s_Run.difficulty),
        line("floors", s_Run.floors),
        line("encore", s_Run.encore),
        line("unlocks", s_Run.unlocks),
        line("daily", s_Run.isDaily),
        line("floor", s_Run.floor),
        "lanes=" + lanes,
        "partners=" + partners,
        "friends=" + friends,
        line("partner", pouch::g_PouchData->followingParty),
        line("revives", s_Run.revives),
        line("picks", s_Run.picks),
        "pick_list=" + s_Run.pickList,
        line("skipped", s_Run.skipped),
        line("coins", s_Run.coins),
        line("bosses", s_Run.bosses),
        line("tough", s_Run.tough),
        line("reward", s_Run.isRewardOwed),
        line("time", GetRunTime()),
    };
}

void WriteRun() {
    if (portReplayPlaying() != 0) {
        return;  // (the kept run is the player's, not the replay's)
    }
    features::WriteLines(RUN_FILE, GetRunLines());
    s_KeptState = 1;
}

/** A run without Mario's things. False: there is none, or it can't be read. */
bool ReadRunLines(const std::vector<std::string>& texts, Run* run, std::string* partners) {
    *run = Run();
    std::fill(std::begin(run->lanes), std::end(run->lanes), -1);
    std::string version, lanes;
    for (const std::string& line : texts) {
        const size_t equals = line.find('=');
        if (equals == std::string::npos) {
            continue;
        }
        const std::string key = line.substr(0, equals), value = line.substr(equals + 1);
        const int number = atoi(value.c_str());
        if (key == "version") {
            version = value;
        } else if (key == "seed") {
            run->seed = static_cast<unsigned>(number);
        } else if (key == "difficulty") {
            run->difficulty = number;
        } else if (key == "floors") {
            run->floors = number;
        } else if (key == "encore") {
            run->encore = number;
        } else if (key == "unlocks") {
            run->unlocks = static_cast<unsigned>(number);
        } else if (key == "daily") {
            run->isDaily = number != 0;
        } else if (key == "floor") {
            run->floor = number;
        } else if (key == "lanes") {
            lanes = value;
        } else if (key == "partners") {
            *partners = value;
        } else if (key == "friends") {
            run->friends = value;
        } else if (key == "partner") {
            run->partner = number;
        } else if (key == "revives") {
            run->revives = number;
        } else if (key == "picks") {
            run->picks = number;
        } else if (key == "pick_list") {
            run->pickList = value;
        } else if (key == "skipped") {
            run->skipped = number;
        } else if (key == "coins") {
            run->coins = number;
        } else if (key == "bosses") {
            run->bosses = number;
        } else if (key == "tough") {
            run->tough = number;
        } else if (key == "reward") {
            run->isRewardOwed = number != 0;
        } else if (key == "time") {
            run->timeBefore = strtoull(value.c_str(), nullptr, 10);
        }
    }
    if (version != RUN_VERSION || run->difficulty < 0 || run->difficulty >= DIFFICULTIES || run->floors < 1 || run->floors > FLOORS_MAX ||
        run->floor < 1 || run->floor > run->floors || run->seed < 1 || run->seed > SEED_MAX) {
        return false;
    }
    std::istringstream words(lanes);
    for (int f = 1; f <= run->floors && words >> run->lanes[f]; f++) {
        run->lanes[f] = std::min(std::max(run->lanes[f], -1), LANES - 1);
    }
    // Without the way that Mario came, there would be none ahead.
    return std::find(run->lanes + 1, run->lanes + run->floor, -1) == run->lanes + run->floor;
}

/** The kept one. */
bool ReadRun(Run* run, std::string* partners) { return ReadRunLines(features::ReadLines(RUN_FILE), run, partners); }

void DropRun() {
    if (IsFollowing() || portReplayPlaying() != 0) {
        return;  // (the kept one is the player's own)
    }
    if (IsRunKept()) {
        features::WriteLines(RUN_FILE, {});
    }
    s_KeptState = 0;
}

/** This floor's time, once: when it is done, or the run ends on it. */
void EndFloorTime() {
    const unsigned long long now = GetRunTime();
    s_Run.splits.resize(static_cast<size_t>(s_Run.floor), 0);
    s_Run.splits.back() = now - std::min(s_Run.floorTime, now);
    s_Run.floorTime = now;
}

// ---------------------------------------------------------------------------------------------------------------------
// The end of a run, once the player's file is back: the profile, and Paper Cut's results page
// ---------------------------------------------------------------------------------------------------------------------

const char* GetRefusal(bool isOwnInRoom) {
    if (portLabOn("rogue") == 0) {
        return "Turn on Roguelike mode first.";
    }
    if (const char* const why = runs::GetStartRefusal(MODE, isOwnInRoom)) {
        return why;
    }
    return s_Run.isOn ? "A run is under way." : nullptr;
}

bool AskStart(Start start, const char** why) {
    *why = GetRefusal(start == START_ROOM);
    if (*why == nullptr && start == START_CONTINUE && !IsRunKept()) {
        *why = "No run is kept to continue.";
    }
    if (*why == nullptr && (start == START_AGAIN || start == START_NEW_SEED) && s_Ending.run.seed == 0) {
        *why = "No run yet.";
    }
    if (*why != nullptr) {
        return false;
    }
    s_Start = start;
    runs::AskStart(MODE);
    return true;
}

/** "Run again" and "New seed" of the results page; the other buttons are its own. */
int Retry(unsigned action) {
    const char* why = nullptr;
    if (action != PORT_RESULTS_RETRY && action != PORT_RESULTS_NEXT) {
        return 0;
    }
    if (!AskStart(action == PORT_RESULTS_RETRY ? START_AGAIN : START_NEW_SEED, &why)) {
        fprintf(stderr, "[mode] roguelike: not again: %s\n", why);
    }
    return 1;
}

void ShowResults() {
    const Run& run = s_Ending.run;
    const char* const DIFFICULTIES_IN_KEYS[] = {"easy", "normal", "hard", "own"};
    char key[48] = "rogue.daily", code[16], text[64];
    int medals = 0, total = 0;
    if (!run.isDaily) {
        snprintf(key, sizeof(key), "rogue.%s.%d.e%d", DIFFICULTIES_IN_KEYS[run.difficulty], run.floors, run.encore);
    }
    portRogueLastMedals(&medals, &total);
    const bool isWon = s_Ending.result == RESULT_WON;
    portResultsBegin(key, "Roguelike", isWon ? PORT_RESULTS_WON : s_Ending.result == RESULT_LOST ? PORT_RESULTS_LOST : PORT_RESULTS_LEFT, 0);
    portResultsSubtitleInts("Floor %d of %d", run.floor, run.floors);
    portResultsTime(s_Ending.time, isWon ? PORT_RESULTS_AUTO : 0);
    for (int f = 1; f <= run.floor && f <= static_cast<int>(run.splits.size()); f++) {
        if (run.splits[f - 1] != 0) {  // (0: a floor of another day)
            snprintf(text, sizeof(text), portTr("Floor %d"), f);
            portResultsSplit(text, run.splits[f - 1], f < run.floor || isWon);
        }
    }
    portResultsStatInt("Floors cleared", isWon ? run.floors : run.floor - 1, PORT_RESULTS_HIGHER);
    portResultsStatInt("Tough fights won", run.tough, PORT_RESULTS_PLAIN);
    portResultsStatInt("Bosses beaten", run.bosses, PORT_RESULTS_PLAIN);
    portResultsStatInt("Coins earned", run.coins, PORT_RESULTS_PLAIN);
    portResultsStatInt("Picks taken", run.picks, PORT_RESULTS_PLAIN);
    portResultsStatInt("Picks skipped", run.skipped, PORT_RESULTS_PLAIN);
    portResultsStatInt("Medals", medals, PORT_RESULTS_HIGHER);
    if (run.encore > 0) {
        portResultsStatInt("Roguelike encore", run.encore, PORT_RESULTS_PLAIN);
    }
    if (isWon && portRogueEncoreOpen() > s_LastEncoreOpen) {
        portResultsRewardMade(-1, portUiGameFormat("Encore %d is open", portRogueEncoreOpen()));
    }
    const int choice = run.floors <= 5 ? 0 : run.floors <= 10 ? 1 : run.floors <= 20 ? 2 : 3;
    portRogueCode(run.seed, run.difficulty, choice, code, sizeof(code));
    portResultsCode("This run's code", code);
    if (s_Ending.result == RESULT_LOST) {
        snprintf(text, sizeof(text), portTr("Floor %d of %d"), run.floor, run.floors);
        portResultsFell(text, run.cause.empty() ? nullptr : run.cause.c_str());
    }
    portResultsActions(PORT_RESULTS_RETRY | PORT_RESULTS_NEXT | PORT_RESULTS_MODES | PORT_RESULTS_LEAVE, Retry);
    portResultsRetryLabel("Run again");
    portResultsNextLabel("New seed");
    portResultsShow(PORT_RESULTS_IN_FIELD);
    s_ShownCount = s_EndCount;
}

void TellEnding() {
    const Run& run = s_Ending.run;
    s_Ending.isNew = false;
    // What the Playbill pays for it goes into the player's file, so it had to be back.
    s_LastEncoreOpen = portRogueEncoreOpen();
    if (portReplayPlaying() == 0) {  // (a run that is only watched earns nothing)
        rogueProfileEnded(s_Ending.result, s_Ending.result == RESULT_WON ? run.floors : run.floor - 1, run.floors, run.bosses, run.difficulty,
                          run.encore, run.isDaily ? 1 : 0);
    }
    ShowResults();
}

// ---------------------------------------------------------------------------------------------------------------------
// Every frame
// ---------------------------------------------------------------------------------------------------------------------

std::u16string GetUnitName(const wld::btl::unit::BTLUNIT* unit) {
    const wld::btl::data::UNITFIXDATA* fix = unit->m_FixData;
    const wld::btl::data::UNITDATA* data = fix != nullptr ? wld::btl::data::g_UnitDataTable.Find(fix->m_BasicParam) : nullptr;
    return data != nullptr && data->m_UnitName != nullptr ? GetGameText((std::string("btl_un_") + data->m_UnitName).c_str()) : u"";
}

void Update() {
    static bool s_IsInited = false;
    if (!s_IsInited) {
        s_IsInited = true;
        rogueProfileInit();
    }
    if (!features::IsModeOn()) {
        if (s_HasBegun) {
            // The mode can also end by going to the title: the run is kept as it was at the floor's start.
            s_HasBegun = false;
            portDifficultyOverride(0, 0);
        }
        if (s_Ending.isNew && features::IsInGame()) {
            TellEnding();
        }
        s_Run.isOn = false;
        s_Guest = Guest();
        s_Window.reset();
        s_MustTakeKept = false;
        pm64_guests::SetRoguelikeFloorActive(false, 0);
        return;
    }
    runs::WatchBattle();
    if (s_Run.isOn && s_Run.cause.empty() && pce_IsBattleOn()) {
        s_Run.cause = GetFirstFoe();
    }
}
features::EachFrame s_Update(Update);

// ---------------------------------------------------------------------------------------------------------------------
// The script functions, in the namespace "roguelike"
// ---------------------------------------------------------------------------------------------------------------------

void Done() { as::Context::current()->done(); }
as::string ToScript(const std::string& text) { return as::string(text.c_str()); }

void GoOn(const std::string& partners);

/** Begins the run that the host of the room has begun or goes on with. */
void OpenHostsRun(const std::string& text) {
    s_Guest = Guest();
    s_Window.reset();
    s_MustTakeKept = false;
    std::vector<std::string> lines;
    std::istringstream stream(text);
    for (std::string line; std::getline(stream, line);) {
        if (line.compare(0, 5, "pm64=") == 0) {
            s_IsHostsPm64 = true;
            s_HostsPm64 = atoi(line.c_str() + 5);
        }
        lines.push_back(line);
    }
    std::string partners;
    s_Run = Run();
    portRunStatsBegin();
    if (!ReadRunLines(lines, &s_Run, &partners)) {
        fprintf(stderr, "[mode] run: the host's can't be read\n");
        s_Run = Run();
        return;
    }
    GoOn(partners);
    BeginSharedRun();
}

/** Begins the run that the player asked for. */
void Open() {
    Done();
    std::string asked;
    if (TakeAskedRun(&asked)) {
        OpenHostsRun(asked);
        return;
    }
    s_IsHostsPm64 = false;
    const Start start = s_Start;
    s_Start = START_NEW;
    s_Guest = Guest();
    s_Window.reset();
    s_MustTakeKept = start == START_CONTINUE && IsRunKept();
    s_Run = Run();
    portRunStatsBegin();
    if (!s_MustTakeKept) {
        BeginRun(start);
        if (start != START_ROOM) {
            BeginSharedRun();
        }
    }
}

bool IsWindowOpen() {
    Done();
    return s_Window != nullptr;
}
as::string GetQuestion() {
    Done();
    return ToScript(s_Window != nullptr ? ToNarrow(s_Window->text) : "");
}
as::string GetLast() {
    Done();
    return ToScript(s_Window != nullptr ? ToNarrow(s_Window->last) : "");
}
s32 GetRowCount() {
    Done();
    return s_Window != nullptr ? static_cast<s32>(s_Window->rows.size()) : 0;
}
as::string GetRow(s32 row) {
    Done();
    return ToScript(s_Window != nullptr && row >= 0 && static_cast<size_t>(row) < s_Window->rows.size() ? ToNarrow(s_Window->rows[row].text) : "");
}
/** The row that was chosen, or -1 for the last. */
void Answer(s32 row) {
    Done();
    AnswerWindow(row);
}
/** The window that is open is one with pictures, which asks by itself. */
bool IsWindowPictured() {
    Done();
    // (nor is there anything to ask when another player answers)
    return s_Window != nullptr && (s_Window->look != Window::LOOK_LIST || IsFollowing());
}

}  // namespace

const Window* GetWindow() { return s_Window.get(); }

void AnswerWindow(int row) {
    if (TellAnswer(row)) {
        TakeAnswer(row);
    }
}

void TakeAnswer(int row) {
    // Out of its place first, since what it does may open the next.
    const std::unique_ptr<Window> window = std::move(s_Window);
    if (window == nullptr) {
        return;
    }
    const std::function<void()>& run =
        row >= 0 && static_cast<size_t>(row) < window->rows.size() ? window->rows[row].choose : window->leave;
    if (run) {
        run();
    }
}

namespace {

/** True once when the kept run was chosen: the script gives Mario what he had, then calls Resume. */
bool MustTakeKept() {
    Done();
    const bool must = s_MustTakeKept;
    s_MustTakeKept = false;
    return must;
}
void Resume() {
    Done();
    std::string partners;
    if (!ReadRun(&s_Run, &partners)) {
        return;
    }
    GoOn(partners);
    BeginSharedRun();
}
/** With s_Run as it was read. */
void GoOn(const std::string& partners) {
    pouch::PouchData& pouch = *pouch::g_PouchData;
    std::istringstream words(partners), friends(s_Run.friends);
    int joined, rank, hp;
    std::vector<int> hps(pouch::PARTY_COUNT, 0);
    for (int id = 1; id < pouch::PARTY_COUNT; id++) {
        if (!(words >> joined >> rank >> hp)) {
            joined = rank = hp = 0;
        }
        int member = 0;
        linked::PutInParty(id, friends >> member ? member : id);
        pouch.party[id].joined = joined != 0;
        pouch.party[id].away = false;
        pouch.party[id].lv = static_cast<s16>(std::min(std::max(rank, 0), pouch::PARTY_LV_MAX));
        hps[id] = hp;
    }
    pouch.revisePartyParam();
    for (int id = 1; id < pouch::PARTY_COUNT; id++) {
        pouch.party[id].hp = static_cast<s16>(std::min<int>(std::max(hps[id], 1), pouch.party[id].maxHp));
    }
    s_Run.isOn = true;
    s_HasBegun = true;
    s_Run.startTime = GetPlayTime();
    s_Run.floorTime = s_Run.timeBefore;
    PlanRun();
    fprintf(stderr, "[mode] run: seed %u, floor %d of %d, kept\n", s_Run.seed, s_Run.floor, s_Run.floors);
}
void Keep() {
    Done();
    if (s_Run.isOn && !IsFollowing()) {
        WriteRun();
    }
}
bool IsKept() {
    Done();
    return IsRunKept();
}
/** Whether the kept run is the one of `seed`: Mario's things are in a file of their own, which may be of another run. */
bool IsKeptOf(s32 seed) {
    Done();
    Run run;
    std::string partners;
    return ReadRun(&run, &partners) && static_cast<s32>(run.seed) == seed;
}
void DropKept() {
    Done();
    DropRun();
}

bool IsRunOn() {
    Done();
    return s_Run.isOn;
}
s32 GetFloor() {
    Done();
    return s_Run.floor;
}
s32 GetSeed() {
    Done();
    return static_cast<s32>(s_Run.seed);
}
/** Whether the player has chosen where to go on this floor. */
bool HasStop() {
    Done();
    return s_Run.isOn && s_Run.stop() != STOP_NONE;
}
void OpenTourForScript() {
    Done();
    if (s_Run.isOn) {
        OpenTour();
    }
}
bool IsCurrentFloorPm64() {
    if (!s_Run.isOn || !pm64_guests::IsReadyForRoguelike()) {
        return false;
    }
    const int stop = s_Run.stop();
    const bool isCombat = stop == STOP_FIGHT || stop == STOP_TOUGH || stop == STOP_AREA || stop == STOP_BOSS;
    return isCombat && IsPm64Floor(s_Run.seed, s_Run.floor, s_Run.floors, s_IsHostsPm64 ? s_HostsPm64 : GetSetting("rogue_pm64", 0));
}
/** What the banner says at the beginning of a floor. */
as::string GetNotice() {
    Done();
    if (!s_Run.isOn) {
        return as::string("");
    }
    const char* const NAMES[] = {"FIGHT", "FIGHT", "TOUGH", "SHOP", "INN", "EVENT", "TREASURE", "AREA", "BOSS"};
    std::u16string stop = s_Run.stop() == STOP_AREA ? Say(std::string("AREA_") + AREAS[s_Run.here().area].name)
                                                    : Say(std::string("STOP_") + NAMES[s_Run.stop()]);
    if (IsCurrentFloorPm64()) {
        stop += Say("PM64_FLOOR_TAG");
    }
    return ToScript(ToNarrow(Say("NOTICE", {Number(s_Run.floor), Number(s_Run.floors), stop})));
}

s32 GetBattleCount() {
    Done();
    return static_cast<s32>(GetBattles().size());
}
as::string GetBattleMap(s32 index) {
    Done();
    return ToScript(GetBattle(index).map);
}
as::string GetBattleBoss(s32 index) {
    Done();
    return ToScript(GetBattle(index).boss);
}
as::string GetBattleArea(s32 index) {
    Done();
    return ToScript(GetBattle(index).area);
}
as::string GetBattleStart(s32 index) {
    Done();
    return ToScript(GetBattle(index).start);
}
as::string GetBattleIn(s32 index) {
    Done();
    return ToScript(GetBattle(index).in);
}

const f32 WAY_END = 12.0f;     // how near the way out counts as through it
const f32 WAY_LEFT = 40.0f;    // and once the room is left
const int STILL_FRAMES = 2700;  // Mario hasn't moved for so long: the room doesn't let him, or nobody plays
struct Walk {
    math::Vec3 last;
    f32 distance = 1.0e9f;
    int stillFrames = 0;
} s_Walk;
s32 LookAtWalk(s32 index, bool isNew) {
    const Battle battle = GetBattle(index);
    const wld::fld::player::Player* const mario = features::GetPlayer();
    if (isNew) {
        s_Walk = Walk();
    }
    if (mario == nullptr || wld::fld::g_Manager == nullptr || pouch::g_PouchData->mapName != battle.map) {
        return s_Walk.distance < WAY_LEFT ? 1 : 2;
    }
    wld::fld::maplink::Manager* const links = wld::fld::g_Manager->m_MaplinkManager;
    const s32 out = links->findIndex(battle.out.c_str());
    f32 x, y, z;
    if (out < 0 || !links->getPos(out, x, y, z, true)) {
        return 3;
    }
    const math::Vec3 now = mario->m_Position;
    const bool isStill = hypotf(now.get_x() - s_Walk.last.get_x(), now.get_z() - s_Walk.last.get_z()) < 0.5f;
    s_Walk.stillFrames = isStill ? s_Walk.stillFrames + 1 : 0;
    s_Walk.last = now;
    s_Walk.distance = hypotf(x - now.get_x(), z - now.get_z());
    return s_Walk.distance < WAY_END ? 1 : s_Walk.stillFrames > STILL_FRAMES ? 3 : 0;
}
/**
 * Asked in every frame of a room that Mario walks across: 0 he is on his way, 1 he is through, 2 he left the room by another
 * way, 3 he can't get on. In another player's run all follow from the host's word: whoever is at the end before him waits there.
 */
s32 WatchWalk(s32 index, bool isNew) {
    Done();
    const s32 how = LookAtWalk(index, isNew);
    if (!IsFollowing()) {
        if (how == 1 || how == 3) {
            TellThrough(index);
        }
        return how;
    }
    if (IsThrough(index)) {
        return 1;
    }
    static math::Vec3 s_Before;  // the last place that was far enough from the way out
    wld::fld::player::Player* const mario = features::GetPlayer();
    if (mario != nullptr && how == 1 && s_Walk.distance < WAY_END) {
        mario->setPos(s_Before.get_x(), mario->m_Position.get_y(), s_Before.get_z());
        s_Walk.distance = WAY_END;
    } else if (mario != nullptr && how != 2) {
        s_Before = mario->m_Position;
    }
    return how == 2 ? 2 : 0;
}
/** The room that is walked across begins or ends: in a run together the enemies there are everybody's. */
void SetWalking(bool isOn) {
    Done();
    online::SetRoomWalk(isOn && IsRunShared());
}
/** Whether the room that Mario is in has an enemy who walks there. */
bool HasEnemies() {
    Done();
    if (wld::fld::npc::g_Manager != nullptr) {
        for (wld::chr::Chr& chr : wld::fld::npc::g_Manager->m_ChrList) {
            if (!static_cast<wld::fld::npc::Npc&>(chr).m_BattleSetId.empty()) {
                return true;
            }
        }
    }
    return false;
}

s32 GetBattleNumber(s32 index) {
    Done();
    return GetBattle(index).number;
}
/** How strong the enemies are; with "Your own rules" as the player's own settings have them. */
void ScaleFoes() {
    Done();
    const bool isOwn = s_Run.difficulty == OWN_RULES;
    portDifficultyOverride(isOwn ? 0 : GetHpPercent(s_Run.difficulty, s_Run.encore),
                           isOwn ? 0 : GetAttackPercent(s_Run.difficulty, s_Run.encore));
}
/** A battle is about to begin. */
void BeginBattle() {
    Done();
    s_Run.cause.clear();
    const int depth = std::min(1 + s_Run.floor * 7 / std::max(s_Run.floors, 10), 8);
    pm64_guests::SetRoguelikeFloorActive(IsCurrentFloorPm64(), depth);
    if (IsRunShared() && !online::IsRoomWalk()) {
        online::BeginRoomModeBattle();
    }
}

/** It is over, and how. */
void EndBattle(s32 result) {
    Done();
    runs::TellWatched(result);
}

/**
 * Before Mario goes to another map. A map of a chapter that the player has not reached could begin a scene of the story, so
 * for the run the story is over. STG9_02 is where the game itself stands once the player is back from the credits; at the
 * two events before it the ending still runs, and the sounds stay silent after a battle. Two rooms of the Great Tree
 * go by flags of their own. That this is enough for every map in the list has not been seen yet.
 */
void EndStory() {
    Done();
    const char AFTER_STORY[] = "STG9_02";
    if (pouch::GswEvent().CompareNo(AFTER_STORY) < 0) {
        strncpy(pouch::g_PouchData->gswEvent, AFTER_STORY, pouch::GSW_EVENT_LENGTH);
    }
    for (const char* flag : {"GSWF_MRI_08_START", "GSWF_MRI_08_WIN", "GSWF_MRI_11_START", "GSWF_MRI_11_WIN"}) {
        pouch::g_Switch->setGswf(flag, true);
    }
}

/**
 * The Pit's room between two of the run's floors: one of the Pit of 100 Trials' own rests, which has nobody in it, as deep as the
 * floor's enemies are. The room itself goes by the Pit's floor in the file, which the mode puts back at its end.
 */
as::string EnterRest() {
    Done();
    if (!s_Run.isOn) {
        return as::string("");
    }
    const int floor = std::min(10 * (s_Run.here().set + 1), 90);
    pouch::g_Switch->setGsw("GSW_JON_FLOOR", floor - 1);
    return as::string(floor <= 40 ? "jon_03" : floor <= 70 ? "jon_04" : "jon_05");
}

/** The floor's battles are won: coins, and one of three rewards; or the run is won. */
void WinFloor() {
    Done();
    if (!s_Run.isOn) {
        return;
    }
    const int stop = s_Run.stop();
    const int coins = GetCoins(s_Run.seed, s_Run.floor, stop, s_Run.encore);
    pouch::g_PouchData->coin = std::min<s16>(pouch::g_PouchData->coin + coins, pouch::COIN_MAX);
    s_Run.coins += coins;
    s_Run.tough += stop == STOP_TOUGH;
    if (stop == STOP_BOSS || stop == STOP_AREA) {
        s_Run.bosses++;
        s_Run.isRewardOwed = true;
    }
    if (s_Run.floor >= s_Run.floors) {
        FinishRun(RESULT_WON);
        return;
    }
    OpenReward(stop == STOP_TOUGH);
}
/** After a battle lost: whether Mario gets up again, and the battle is fought once more. */
bool Revive() {
    Done();
    if (!s_Run.isOn || s_Run.revives < 1) {
        return false;
    }
    s_Run.revives--;
    s_Revived++;
    Heal(1);
    Window window;
    window.text = Say("REVIVED", {Number(s_Run.revives)});
    window.last = Say("GO_ON");
    OpenWindow(window);
    return true;
}
void OpenStopForScript() {
    Done();
    if (s_Run.isOn) {
        OpenStop();
    }
}
void NextFloor() {
    Done();
    if (s_Run.isOn && s_Run.floor < s_Run.floors) {
        EndFloorTime();
        s_Run.floor++;
    }
}
void Lose() {
    Done();
    FinishRun(RESULT_LOST);
}
/** The partner who should be beside Mario; 0: none. */
s32 GetPartner() {
    Done();
    const pouch::PouchData& pouch = *pouch::g_PouchData;
    const auto isHere = [&pouch](s32 id) { return id > 0 && id < pouch::PARTY_COUNT && pouch.party[id].joined; };
    if (isHere(s_Run.partner)) {
        // Only once: he can also be changed in a battle.
        const s32 partner = s_Run.partner;
        s_Run.partner = 0;
        return partner;
    }
    if (isHere(pouch.followingParty)) {
        return pouch.followingParty;
    }
    for (s32 id = 1; id < pouch::PARTY_COUNT; id++) {
        if (isHere(id)) {
            return id;
        }
    }
    return 0;
}

as::RegisterNamespace s_Namespace("roguelike");
/** The run is another player's: nothing of it is kept here. */
bool IsFollowingForScript() {
    Done();
    return IsFollowing();
}
as::RegisterGlobalFunction s_IsFollowing("roguelike", asFUNCTION(IsFollowingForScript), "bool IsFollowing()");
as::RegisterGlobalFunction s_Open("roguelike", asFUNCTION(Open), "void Open()");
as::RegisterGlobalFunction s_IsWindowPictured("roguelike", asFUNCTION(IsWindowPictured), "bool IsWindowPictured()");
as::RegisterGlobalFunction s_IsWindowOpen("roguelike", asFUNCTION(IsWindowOpen), "bool IsWindowOpen()");
as::RegisterGlobalFunction s_GetQuestion("roguelike", asFUNCTION(GetQuestion), "string GetQuestion()");
as::RegisterGlobalFunction s_GetLast("roguelike", asFUNCTION(GetLast), "string GetLast()");
as::RegisterGlobalFunction s_GetRowCount("roguelike", asFUNCTION(GetRowCount), "int GetRowCount()");
as::RegisterGlobalFunction s_GetRow("roguelike", asFUNCTION(GetRow), "string GetRow(int row)");
as::RegisterGlobalFunction s_Answer("roguelike", asFUNCTION(Answer), "void Answer(int row)");
as::RegisterGlobalFunction s_MustTakeKeptFunction("roguelike", asFUNCTION(MustTakeKept), "bool MustTakeKept()");
as::RegisterGlobalFunction s_Resume("roguelike", asFUNCTION(Resume), "void Resume()");
as::RegisterGlobalFunction s_Keep("roguelike", asFUNCTION(Keep), "void Keep()");
as::RegisterGlobalFunction s_IsKept("roguelike", asFUNCTION(IsKept), "bool IsKept()");
as::RegisterGlobalFunction s_IsKeptOf("roguelike", asFUNCTION(IsKeptOf), "bool IsKeptOf(int seed)");
as::RegisterGlobalFunction s_DropKept("roguelike", asFUNCTION(DropKept), "void DropKept()");
as::RegisterGlobalFunction s_IsRunOn("roguelike", asFUNCTION(IsRunOn), "bool IsRunOn()");
as::RegisterGlobalFunction s_GetFloor("roguelike", asFUNCTION(GetFloor), "int GetFloor()");
as::RegisterGlobalFunction s_GetSeed("roguelike", asFUNCTION(GetSeed), "int GetSeed()");
as::RegisterGlobalFunction s_HasStop("roguelike", asFUNCTION(HasStop), "bool HasStop()");
as::RegisterGlobalFunction s_OpenTour("roguelike", asFUNCTION(OpenTourForScript), "void OpenTour()");
as::RegisterGlobalFunction s_GetNotice("roguelike", asFUNCTION(GetNotice), "string GetNotice()");
as::RegisterGlobalFunction s_GetBattleCount("roguelike", asFUNCTION(GetBattleCount), "int GetBattleCount()");
as::RegisterGlobalFunction s_GetBattleMap("roguelike", asFUNCTION(GetBattleMap), "string GetBattleMap(int index)");
as::RegisterGlobalFunction s_GetBattleBoss("roguelike", asFUNCTION(GetBattleBoss), "string GetBattleBoss(int index)");
as::RegisterGlobalFunction s_GetBattleArea("roguelike", asFUNCTION(GetBattleArea), "string GetBattleArea(int index)");
as::RegisterGlobalFunction s_GetBattleStart("roguelike", asFUNCTION(GetBattleStart), "string GetBattleStart(int index)");
as::RegisterGlobalFunction s_GetBattleIn("roguelike", asFUNCTION(GetBattleIn), "string GetBattleIn(int index)");
as::RegisterGlobalFunction s_SetWalking("roguelike", asFUNCTION(SetWalking), "void SetWalking(bool is_on)");
as::RegisterGlobalFunction s_WatchWalk("roguelike", asFUNCTION(WatchWalk), "int WatchWalk(int index, bool is_new)");
as::RegisterGlobalFunction s_HasEnemies("roguelike", asFUNCTION(HasEnemies), "bool HasEnemies()");
as::RegisterGlobalFunction s_GetBattleNumber("roguelike", asFUNCTION(GetBattleNumber), "int GetBattleNumber(int index)");
as::RegisterGlobalFunction s_ScaleFoes("roguelike", asFUNCTION(ScaleFoes), "void ScaleFoes()");
as::RegisterGlobalFunction s_BeginBattle("roguelike", asFUNCTION(BeginBattle), "void BeginBattle()");
as::RegisterGlobalFunction s_EndBattle("roguelike", asFUNCTION(EndBattle), "void EndBattle(int result)");
as::RegisterGlobalFunction s_EndStory("roguelike", asFUNCTION(EndStory), "void EndStory()");
as::RegisterGlobalFunction s_EnterRest("roguelike", asFUNCTION(EnterRest), "string EnterRest()");
as::RegisterGlobalFunction s_WinFloor("roguelike", asFUNCTION(WinFloor), "void WinFloor()");
as::RegisterGlobalFunction s_Revive("roguelike", asFUNCTION(Revive), "bool Revive()");
as::RegisterGlobalFunction s_OpenStop("roguelike", asFUNCTION(OpenStopForScript), "void OpenStop()");
as::RegisterGlobalFunction s_NextFloor("roguelike", asFUNCTION(NextFloor), "void NextFloor()");
as::RegisterGlobalFunction s_Lose("roguelike", asFUNCTION(Lose), "void Lose()");
as::RegisterGlobalFunction s_GetPartner("roguelike", asFUNCTION(GetPartner), "int GetPartner()");

}  // namespace

void SetTestStop(int stop, int which) {
    s_TestStop = stop;
    s_TestWhich = which;
}

Run& GetRun() { return s_Run; }

unsigned GetWindowCount() { return s_WindowCount; }
void SetWindowCount(unsigned count) { s_WindowCount = count; }

std::string PackRun() {
    std::string text;
    for (const std::string& line : GetRunLines()) {
        text += line + "\n";
    }
    return text + "pm64=" + std::to_string(GetSetting("rogue_pm64", 0)) + "\n";
}

unsigned long long GetRunTime() { return s_Run.timeBefore + static_cast<unsigned long long>(std::max<s64>(GetPlayTime() - s_Run.startTime, 0)); }

bool IsRunKept() {
    if (s_KeptState < 0) {
        Run run;
        std::string partners;
        s_KeptState = ReadRun(&run, &partners) ? 1 : 0;
    }
    return s_KeptState > 0;
}

void LeaveRun() {
    // It was kept when this floor began.
    fprintf(stderr, "[mode] result: floor %d, kept\n", s_Run.floor);
    s_Run.isOn = false;
}

void FinishRun(Result result) {
    if (!s_Run.isOn) {
        return;
    }
    EndFloorTime();
    s_Run.isOn = false;
    s_Ending.run = s_Run;
    s_Ending.result = result;
    s_Ending.level = pouch::g_PouchData->level;
    s_Ending.time = GetRunTime();
    s_Ending.run.cause = result == RESULT_LOST ? s_Run.cause : "";
    const bool isTold = !replays::IsEnding();  // (a replay that was stopped has no end to tell)
    s_Ending.isNew = isTold;
    s_EndCount += isTold ? 1 : 0;

    PortRogueRun played = {};
    played.day = portLocalDay();
    played.seed = s_Run.seed;
    played.difficulty = s_Run.difficulty;
    played.floors = s_Run.floors;
    played.reached = s_Run.floor;
    played.result = result;
    played.ms = s_Ending.time;
    played.level = s_Ending.level;
    played.picks = s_Run.picks;
    snprintf(played.cause, sizeof(played.cause), "%s", s_Ending.run.cause.c_str());
    portRogueHistoryAdd(&played, "", s_Run.pickList.c_str());
    DropRun();
    const char* const WORDS[] = {"left", "won", "lost"};
    fprintf(stderr, "[mode] result: floor %d, %s\n", s_Run.floor, WORDS[result]);
}

void OpenWindow(const Window& window) {
    if (s_Guest.open) {
        s_Guest.open(window);
    } else {
        s_Window.reset(new Window(window));
        s_Window->number = ++s_WindowCount;
    }
}

void SetGuest(const Guest& guest) {
    s_Guest = guest;
    s_Run = Run();
    s_Run.seed = guest.seed;
    s_Run.floor = guest.floor;
}
std::string GetFirstFoe() {
    for (const wld::btl::unit::BTLUNIT* unit : wld::btl::g_BattleWork->m_Units) {
        if (unit != nullptr && unit->m_Belong == wld::btl::unit::BTL_BELONG_MONSTER) {
            return ToNarrow(GetUnitName(unit));
        }
    }
    return "";
}
bool HasGuest() { return static_cast<bool>(s_Guest.open); }
void LeaveGuest() {
    if (s_Guest.back) {
        s_Guest.back();
    }
}
int TakeGuestPartner() { return std::exchange(s_Run.partner, 0); }

std::u16string Say(const std::string& name, const std::vector<std::u16string>& values) { return features::GetText("ROGUELIKE_" + name, values); }
std::u16string Number(long long number) { return features::ToWide(std::to_string(number)); }

std::u16string GetGameText(const char* label) {
    if (label == nullptr) {
        return u"";
    }
    u16 text[0x400] = {};
    msg::g_Manager->copyLabelText(text, sizeof(text), label, true, false, false);
    return reinterpret_cast<const char16_t*>(text);
}

std::string ToNarrow(const std::u16string& text) {
    std::string narrow(text.size() * 3 + 1, '\0');
    nn::util::ConvertStringUtf16NativeToUtf8(&narrow[0], static_cast<int>(narrow.size()), reinterpret_cast<const u16*>(text.c_str()));
    return narrow.c_str();
}

Plan GetNextPlan() {
    Plan plan;
    plan.seed = static_cast<unsigned>(GetSetting("rogue_seed", 0));
    plan.seed = plan.seed != 0 ? plan.seed : MakeSeed();
    plan.difficulty = GetSetting("rogue_difficulty", ROGUE_NORMAL);
    plan.floors = portRogueFloorsOf(GetSetting("rogue_floors", 1));
    return plan;
}

const char* StartInRoom(const Plan& plan) {
    if (plan.seed < 1 || plan.seed > SEED_MAX || plan.difficulty < 0 || plan.difficulty >= DIFFICULTIES || plan.floors < 1 || plan.floors > FLOORS_MAX) {
        return "That isn't one of the roguelike's online runs.";
    }
    const char* why = nullptr;
    s_RoomPlan = plan;
    AskStart(START_ROOM, &why);
    return why;
}

int GetEndCount() { return s_EndCount; }
Result GetLastResult() { return static_cast<Result>(s_Ending.result); }

}  // namespace rogue
}  // namespace pce

using namespace pce;
using namespace pce::rogue;

extern "C" {

/** A guest comes along with the host, and starts none of his own. */
static bool IsHostsToStart(const char** why) {
    const bool isHosts = online::IsTogether() && !online::GetRoom().isHost();
    *why = isHosts ? "The host starts the run: everyone comes along." : nullptr;
    return isHosts;
}

int portRogueStart(const char** why) { return !IsHostsToStart(why) && AskStart(START_NEW, why) ? 1 : 0; }
int portRogueStartDaily(const char** why) { return !IsHostsToStart(why) && AskStart(START_DAILY, why) ? 1 : 0; }
int portRogueContinue(const char** why) { return !IsHostsToStart(why) && AskStart(START_CONTINUE, why) ? 1 : 0; }
int portRogueStartAgain(int sameSeed, const char** why) { return !IsHostsToStart(why) && AskStart(sameSeed != 0 ? START_AGAIN : START_NEW_SEED, why) ? 1 : 0; }
int portRogueCanContinue(void) { return !s_Run.isOn && IsRunKept() ? 1 : 0; }

// From Paper Cut's pages, at any time of the run: it is over, and the player goes back to where it began.
void portRogueStop(void) {
    if (s_Run.isOn) {
        FinishRun(RESULT_LEFT);
        features::LeaveMode();
    }
}

int portRogueActive(void) { return s_Run.isOn ? 1 : 0; }
int portRogueDaily(void) { return s_Run.isOn && s_Run.isDaily ? 1 : 0; }
int portRogueFloor(void) { return s_Run.isOn ? s_Run.floor : 0; }
int portRogueFloors(void) { return s_Run.floors; }
int portRogueDifficulty(void) { return s_Run.difficulty; }
int portRogueEncore(void) { return s_Run.isOn ? s_Run.encore : 0; }
unsigned portRogueSeed(void) { return s_Run.seed; }
unsigned long long portRogueElapsed(void) { return s_Run.isOn ? GetRunTime() : s_Ending.time; }

int portRogueFloorKind(void) {
    switch (s_Run.isOn ? s_Run.stop() : STOP_NONE) {
    case STOP_TOUGH:
        return ROGUE_ELITE;
    case STOP_SHOP:
        return ROGUE_SHOP;
    case STOP_INN:
        return ROGUE_REST;
    case STOP_EVENT:
        return ROGUE_EVENT;
    case STOP_TREASURE:
        return ROGUE_TREASURE;
    case STOP_AREA:
        return ROGUE_AREA;
    case STOP_BOSS:
        return ROGUE_BOSS;
    default:
        return ROGUE_BATTLE;
    }
}

int portRogueCoins(void) { return s_Run.isOn ? s_Run.coins : 0; }
int portRogueRevives(void) { return s_Run.isOn ? s_Run.revives : 0; }
int portRogueRevived(void) { return s_Revived; }
int portRogueFloorPm64(void) { return IsCurrentFloorPm64() ? 1 : 0; }

int portRogueResult(int* result, int* floor, unsigned long long* ms) {
    *result = s_Ending.result;
    *floor = s_Ending.run.floor;
    *ms = s_Ending.time;
    return s_EndCount;
}
const char* portRogueResultCause(void) { return s_Ending.run.cause.c_str(); }
int portRogueEndShown(void) { return s_ShownCount == s_EndCount ? 1 : 0; }

}  // extern "C"
