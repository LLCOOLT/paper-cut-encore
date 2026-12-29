// Paper Cut's time trials and field trials (extern/paper_cut/include/port/courses.h, field_trials.h) in this game's maps. The
// lists, the times, the medals, the files and the pages are Paper Cut's. Each run is a mode of the framework, which keeps
// the player's file and place and gives them back; its script (features/time_trials, features/field_trials) only takes Mario
// to the start and lets him go, and what counts is decided here.
#include <math.h>
#include <stdio.h>
#include <string.h>

#include <algorithm>
#include <filesystem>
#include <iterator>
#include <string>
#include <vector>

#include "adventure_core/core.h"
#include "as/context.h"
#include "as/register.h"
#include "as/string.h"
#include "framework/kit.h"
#include "framework/mode.h"
#include "hud/hud.h"
#include "mode_kit/kit.h"
#include "pce/files.h"
#include "port/ap_native.h"
#include "port/course_list.h"
#include "port/discover.h"
#include "port/field_trial_list.h"
#include "port/playbill.h"
#include "port/race_room.h"
#include "port/results.h"
#include "port/tr.h"
#include "port/ui_kit.h"
#include "pouch/pouch.h"
#include "pouch/switch.h"
#include "fights_trials.h"
#include "runs_start.h"
#include "ui/hud/hud.h"
#include "wld/fld/player/manager.h"
#include "wld/fld/player/player.h"

namespace {

using namespace pce;

const char COURSE_MODE[] = "time_trials", TRIAL_MODE[] = "field_trials";
const char NOT_HERE[] = "It isn't in this game yet.";
const char TATTLED[] = "GSWF_BTL_MONOSIRI_UNITKIND_ENEMY_";
const unsigned PAPER_CUT_FRAMES = 2;  // its frames are half as long as this game's
const f32 RIDE_SPAN = 30.0f;          // how far Yoshi is ridden in one go; ten of the GameCube game's units make one here

/** By which way Mario comes into the first room of a course, in the order of gPortCourses. */
const char* const COURSE_WAYS[PORT_COURSES] = {"*12.6,-4.9,0,90", "w_bero", "n_bero", "dokan1", "w_bero", "w_bero", "dokan", "w_bero"};

/**
 * One thing to do: a flag of the game's that says it is done, or, without one, a room to ride across. With a count the flag is a
 * number of the game's, which has come that far.
 */
struct Target {
    const char* room;
    std::string flag;
    s32 count = 0;

    bool isDone() const { return count > 0 ? pouch::g_Switch->getGsw(flag.c_str()) >= count : pouch::g_Switch->getGswf(flag.c_str()); }
    void clear() const {
        if (count > 0) {
            pouch::g_Switch->setGsw(flag.c_str(), 0);
        } else {
            pouch::g_Switch->setGswf(flag.c_str(), false);
        }
    }
};
struct Trial {
    const char* way;
    const char* badge;  // for the gold medal
    std::vector<Target> targets;
};

/** In the order of gPortTrials. No targets: this game hasn't the flags that would tell. */
const std::vector<Trial>& GetTrials() {
    static const auto tattle = [](const char* kind) { return std::string(TATTLED) + kind; };
    static const auto rock = [](const char* map, const char* name) { return "GSWF_" + std::string(map) + "_$$" + name; };
    static const std::vector<Trial> s_Trials = {
        {"n_bero", "ITEM_BADGE_PINCH_DE_GANBARU_P", {{"dou_11", "GSWF_DOU_11_SHIMA01"}, {"dou_11", "GSWF_DOU_11_SHIMA02"}}},
        // (the posters hang over one another and are counted by the layer: each gust that hits takes a whole one)
        {"w_bero_1", "ITEM_BADGE_PINCH_DE_LUCKY_P", {{"eki_03", "GSW_EKI_03_POSTER", 1}, {"eki_03", "GSW_EKI_03_POSTER", 2}, {"eki_03", "GSW_EKI_03_POSTER", 3}}},
        {"w_bero", "ITEM_BADGE_PINCH_DE_MAMORU_P", {{"tik_01", "GSWF_TIK_01_BOMB00"}, {"tik_01", "GSWF_TIK_01_BOMB01"}, {"tik_00", "GSWF_TIK_00_BOMB"}}},
        {"w_bero_1", "ITEM_BADGE_TAMA_NI_LUCKY_P", {{"las_18", "GSWF_LAS_18_SWITCH"}}},
        // (the bushes there hide nothing that is noted: what the meadows hide in this game are Star Pieces and a pipe)
        {"w_bero", "ITEM_BADGE_NICE_DE_BOUGYO_P", {{"hei_01", "GSWF_HEI_01_DOKAN"}, {"hei_01", "GSWF_STARPIECE_32"}, {"hei_00", "GSWF_STARPIECE_31"},
                                                   {"hei_02", "GSWF_STARPIECE_33"}}},
        {"w_bero", "ITEM_BADGE_YATTUKE_ATTACK", {{"hei_01", tattle("KURIBOO")}, {"hei_01", tattle("TOGEKURI")}, {"hei_01", tattle("PATAKURI")},
                                                 {"hei_02", tattle("NOKONOKO")}, {"hei_03", tattle("SINNOSUKE")}}},
        {"w_bero", "ITEM_BADGE_SUPER_APPEAL_P", {{"tik_04", tattle("HINNYA")}, {"tik_07", tattle("HANNYA")}}},
        {"w_bero", "ITEM_BADGE_PINCH_DE_GANBARU", {{"hei_03", ""}, {"hei_04", ""}, {"hei_05", ""}, {"hei_06", ""}}},
        {"w_bero", "ITEM_BADGE_FIRE_NAGURI", {{"moo_01", ""}, {"moo_05", ""}, {"moo_02", ""}, {"moo_06", ""}, {"moo_07", ""}, {"moo_00", ""}}},
        // (each rock has the flag that this game gives every placed thing that has none of its own; there is one more than in the GameCube's)
        {"w_bero", "ITEM_BADGE_ICE_NAGURI", {{"moo_00", rock("MOO_00", "Mobj_RockC1_01")},
                                             {"moo_00", rock("MOO_00", "Mobj_RockC2_01")},
                                             {"moo_01", rock("MOO_01", "Mobj_RockC2")},
                                             {"moo_01", rock("MOO_01", "Mobj_RockC3")},
                                             {"moo_05", rock("MOO_05", "Mobj_RockC3")},
                                             {"moo_02", rock("MOO_02", "Mobj_RockC1")},
                                             {"moo_02", rock("MOO_02", "Mobj_RockC2")},
                                             {"moo_02", rock("MOO_02", "Mobj_RockC3")},
                                             {"moo_06", rock("MOO_06", "Mobj_RockC2")},
                                             {"moo_06", rock("MOO_06", "Mobj_RockC3")},
                                             {"moo_07", rock("MOO_07", "Mobj_RockC3")}}},
        {"w_bero", "ITEM_BADGE_PINCH_DE_LUCKY", {{"tik_04", "GSWF_TIK_04_ANA"}, {"tik_18", "GSWF_TIK_18_ANA"}}},
        {"w_bero", "ITEM_BADGE_NICE_DE_BOUGYO", {{"muj_02", "GSWF_MUJ_02_ITEM00"}, {"muj_02", "GSWF_MUJ_02_ITEM_KUSA_2"}, {"muj_02", "GSWF_STARPIECE_74"},
                                                 {"muj_03", "GSWF_MUJ_03_ITEM_KUSA_5"}, {"muj_03", "GSWF_MUJ_03_ITEM_KUSA_7"}}},
    };
    return s_Trials;
}

// ---------------------------------------------------------------------------------------------------------------------
// The run
// ---------------------------------------------------------------------------------------------------------------------

enum State { STATE_OFF, STATE_STARTING, STATE_READY, STATE_RUNNING, STATE_FINISHED, STATE_LEAVING };

struct Run {
    State state = STATE_OFF;
    int course = -1, trial = -1;  // one of them
    bool isAgain = false;         // from the start once more
    unsigned frames = 0;
    std::string room;
    // A course:
    PortCourseRecord record = {}, raced = {};
    int next = 0;  // the place on the route that comes next
    bool isOff = false;
    int delta = 0;
    bool hasDelta = false;
    // A trial:
    std::vector<bool> done;
    bool isOnRide = false;
    math::Vec3 rideStart;
};
Run s_Run;
int s_Ghost = PORT_COURSE_GHOST_BEST;
unsigned s_Checkpoints = 0, s_Results = 0;
PortCourseResult s_Result = {};
bool s_HasBegun = false;  // the mode has: the end of modes is its end
bool s_IsNewBest = false;

const char* GetKey() { return s_Run.course >= 0 ? gPortCourses[s_Run.course].key : s_Run.trial >= 0 ? gPortTrials[s_Run.trial].key : "-"; }

std::string GetGhostName(bool isLast) { return std::string(GetKey()) + (isLast ? "_last" : "_best"); }

void Prepare() {
    const Run before = s_Run;
    s_Run = Run();
    s_Run.course = before.course;
    s_Run.trial = before.trial;
    s_Run.state = STATE_STARTING;
    pouch::PouchData* const pouch = pouch::g_PouchData;
    pouch->hp = pouch->maxHp;
    pouch->fp = pouch->maxFp;
    if (s_Run.course >= 0) {
        s_Run.raced = s_Ghost == PORT_COURSE_GHOST_LAST ? gPortCourseLasts[s_Run.course] : gPortCourseBests[s_Run.course];
        s_Checkpoints++;
    } else if (s_Run.trial >= 0) {
        // The maps build their puzzles from these flags as they load; the mode's end puts the player's own back.
        const Trial& trial = GetTrials()[static_cast<size_t>(s_Run.trial)];
        s_Run.done.assign(trial.targets.size(), false);
        for (const Target& target : trial.targets) {
            if (!target.flag.empty()) {
                target.clear();
            }
        }
        pouch->followingParty = pouch->followerPartyId = gPortTrials[s_Run.trial].partner;  // (numbered alike in both games)
    }
}

bool IsRoomsCourse(int course) { return portRaceRunning() && portRaceCourse() == course; }

/** A race room runs a course: each runner's game starts it by itself, once for each race. */
void FollowRace() {
    static unsigned s_Race = 0;
    const int course = portRaceCourse();
    if (!portRaceRunning() || course < 0 || course >= PORT_COURSES || portRaceId() == s_Race || !features::IsFieldFree()) {
        return;
    }
    s_Race = portRaceId();
    const char* why = nullptr;
    if (portCourseStart(course, s_Ghost, &why) == 0) {
        fprintf(stderr, "[course] the race room's course can't start here: %s\n", why != nullptr ? why : "?");
    }
}

/** What the Playbill pays for a course (port/playbill.h). */
void PayPlaybill(const PortCourseResult& result) {
    portModePlayed(PB_RACES);
    if (result.newBest != 0 && result.before != 0) {
        portModeGoal(PB_RACES, "best");
    }
    if (IsRoomsCourse(result.course)) {
        PortRaceRunner runners[PORT_RACE_RUNNERS];
        const int count = portRaceRunners(runners, PORT_RACE_RUNNERS);
        portModeGoal(PB_RACES, "room");
        if (count > 1 && std::none_of(runners, runners + count, [](const PortRaceRunner& runner) { return !runner.me && runner.finished; })) {
            portModeRank(PB_RACES, 5);
        }
    }
    if (result.hasDelta == 0 || result.checkpoints == 0 || result.delta[result.checkpoints - 1] >= 0) {
        return;
    }
    gPortCourseBeaten++;
    portCourseWriteRecords();
    portModeGoal(PB_RACES, "ghost");
    static const int s_Wanted[] = {1, 3, 10, 25};
    for (int i = 3; i >= 0; i--) {
        if (gPortCourseBeaten >= s_Wanted[i]) {
            portModeRank(PB_RACES, i + 1);
            break;
        }
    }
}

void FinishCourse() {
    const int course = s_Run.course;
    PortCourseResult& result = s_Result;
    result = PortCourseResult();
    result.course = course;
    result.frames = s_Run.frames;
    result.medal = portCourseMedalFor(course, s_Run.frames);
    result.before = gPortCourseBests[course].best;
    result.newBest = result.before == 0 || s_Run.frames < result.before ? 1 : 0;
    result.checkpoints = s_Run.record.count;
    result.hasDelta = s_Run.raced.best != 0 && s_Run.raced.count == s_Run.record.count ? 1 : 0;
    for (int i = 0; i < s_Run.record.count; i++) {
        result.at[i] = s_Run.record.at[i];
        result.delta[i] = result.hasDelta != 0 ? static_cast<int>(s_Run.record.at[i]) - static_cast<int>(s_Run.raced.at[i]) : 0;
    }
    s_Run.record.best = s_Run.frames;
    gPortCourseLasts[course] = s_Run.record;
    s_IsNewBest = result.newBest != 0;
    if (s_IsNewBest) {
        gPortCourseBests[course] = s_Run.record;
    }
    portCourseWriteRecords();
    s_Results++;
    if (IsRoomsCourse(course)) {
        portRaceCourseSplit(s_Run.record.count, s_Run.frames, 1);
    }
    s_Run.state = STATE_FINISHED;
}

void EnterRoom() {
    const PortCourseRoute* const route = portCourseRoute(s_Run.course);
    int place = s_Run.next;
    // This game has a few other ways between the rooms: one that is left out counts with the one after it.
    while (place < route->count && s_Run.room != route->room[place]) {
        place++;
    }
    if (place < route->count) {
        while (s_Run.next <= place) {
            s_Run.record.at[s_Run.record.count++] = s_Run.frames;
            s_Run.next++;
        }
        const int last = s_Run.record.count - 1;
        s_Run.hasDelta = s_Run.raced.best != 0 && s_Run.raced.count > last;
        s_Run.delta = s_Run.hasDelta ? static_cast<int>(s_Run.frames) - static_cast<int>(s_Run.raced.at[last]) : 0;
        s_Run.isOff = false;
        s_Checkpoints++;
        fprintf(stderr, "[course] checkpoint %d of %d: %s at %u\n", s_Run.record.count, route->count, s_Run.room.c_str(), s_Run.frames);
        if (s_Run.next == route->count) {
            FinishCourse();
        } else if (IsRoomsCourse(s_Run.course)) {
            portRaceCourseSplit(s_Run.record.count, s_Run.frames, 0);
        }
        return;
    }
    s_Run.isOff = s_Run.room != gPortCourses[s_Run.course].start &&
                  std::none_of(route->room, route->room + s_Run.next, [](const char* room) { return s_Run.room == room; });
}

const wld::chr::Chr* GetMario() {
    if (wld::fld::player::g_Manager != nullptr) {
        for (const wld::chr::Chr& chr : wld::fld::player::g_Manager->m_ChrList) {
            return &chr;
        }
    }
    return nullptr;
}

void CountTargets() {
    const std::vector<Target>& targets = GetTrials()[static_cast<size_t>(s_Run.trial)].targets;
    const wld::chr::Chr* const mario = GetMario();
    bool isRidden = false;
    // (asked here and not in the script: between two rooms there is no Mario to ask)
    const wld::fld::player::Player* const player = features::GetPlayer();
    if (player == nullptr || mario == nullptr || hud::IsInBattle() || !player->isYoshiRide()) {
        s_Run.isOnRide = false;
    } else if (!s_Run.isOnRide) {
        s_Run.isOnRide = true;
        s_Run.rideStart = mario->m_Position;
    } else {
        const f32 x = mario->m_Position.get_x() - s_Run.rideStart.get_x(), z = mario->m_Position.get_z() - s_Run.rideStart.get_z();
        isRidden = x * x + z * z >= RIDE_SPAN * RIDE_SPAN;
    }
    for (size_t i = 0; i < targets.size(); i++) {
        const Target& target = targets[i];
        if (s_Run.done[i]) {
            continue;
        }
        if (target.flag.empty()) {
            s_Run.done[i] = isRidden && s_Run.room == target.room;
        } else if (target.isDone()) {
            if (s_Run.room.compare(0, 3, target.room, 3) == 0) {
                s_Run.done[i] = true;
            } else {
                // Only what is done in the trial's own area counts.
                target.clear();
            }
        }
    }
    if (std::all_of(s_Run.done.begin(), s_Run.done.end(), [](bool isDone) { return isDone; })) {
        s_Run.state = STATE_FINISHED;
    }
}

// ---------------------------------------------------------------------------------------------------------------------
// The end: the player's file is back
// ---------------------------------------------------------------------------------------------------------------------

unsigned long long GetMs(unsigned frames) { return frames * 1000ull / 60ull; }

int StartNextCourse(unsigned action) {
    const char* why = nullptr;
    const int course = s_Result.course;
    if (action == PORT_RESULTS_RETRY) {
        return portCourseStart(course, s_Ghost, &why), 1;
    }
    for (int i = 1; action == PORT_RESULTS_NEXT && i <= PORT_COURSES; i++) {
        if (portCourseOpen((course + i) % PORT_COURSES) != 0) {
            return portCourseStart((course + i) % PORT_COURSES, s_Ghost, &why), 1;
        }
    }
    return 0;
}

void ShowCourseResult() {
    const PortCourseResult& result = s_Result;
    char text[128];
    portResultsBegin((std::string("race.") + gPortCourses[result.course].key).c_str(), gPortCourses[result.course].name, PORT_RESULTS_WON, 0);
    portResultsSubtitle(s_Ghost == PORT_COURSE_GHOST_NONE ? "No ghost" : s_Ghost == PORT_COURSE_GHOST_LAST ? "Against your last run" : "Against your best");
    portResultsTime(GetMs(result.frames), result.before != 0 ? GetMs(result.before) : PORT_RESULTS_AUTO);
    for (int i = 0; i < result.checkpoints; i++) {
        snprintf(text, sizeof(text), "%s", i == result.checkpoints - 1 ? portTr("Finish") : portTrf("Checkpoint %d", i + 1));
        portResultsSplit(text, GetMs(result.at[i] - (i > 0 ? result.at[i - 1] : 0)), 1);
        if (result.hasDelta != 0) {
            portResultsSplitNote(portTrf("%+.2f s against the ghost", result.delta[i] / 60.0));
        }
    }
    if (result.medal != PORT_MEDAL_NONE) {
        portResultsReward(-1, portMedalName(result.medal));
    }
    const unsigned par = gPortCourses[result.course].par * 100 / 60;
    snprintf(text, sizeof(text), "%u:%02u.%02u", par / 6000, par / 100 % 60, par % 100);
    portResultsStat("Par", text);
    portResultsActions(PORT_RESULTS_RETRY | PORT_RESULTS_NEXT | PORT_RESULTS_MODES | PORT_RESULTS_LEAVE, StartNextCourse);
    portResultsRetryLabel("Try again");
    portResultsNextLabel("Next course");
    portResultsShow(PORT_RESULTS_IN_FIELD);
}

int s_LastTrial = 0;

int StartNextTrial(unsigned action) {
    const char* why = nullptr;
    if (action == PORT_RESULTS_RETRY) {
        return portFieldTrialStart(s_LastTrial, &why), 1;
    }
    for (int i = 1; action == PORT_RESULTS_NEXT && i < PORT_TRIALS; i++) {
        const int next = (s_LastTrial + i) % PORT_TRIALS;
        if (portFieldTrialClosed(next) == nullptr && !GetTrials()[static_cast<size_t>(next)].targets.empty()) {
            return portFieldTrialStart(next, &why), 1;
        }
    }
    return 0;
}

void FinishTrial(int trial, unsigned frames) {
    const PortTrialInfo& info = gPortTrials[trial];
    const int medal = portFieldTrialMedalFor(trial, frames);
    const unsigned before = gPortTrialBests[trial];
    s_LastTrial = trial;
    portResultsBegin((std::string("trial.") + info.key).c_str(), info.name, PORT_RESULTS_WON, 0);
    portResultsSubtitle(portFieldTrialMedalName(medal));
    portResultsTime(GetMs(frames), before != 0 ? GetMs(before) : PORT_RESULTS_AUTO);
    for (int i = PORT_TRIAL_MEDAL_GOLD; i >= PORT_TRIAL_MEDAL_BRONZE; i--) {
        const unsigned seconds = portFieldTrialMedalFrames(trial, i) / 60;
        char text[32];
        snprintf(text, sizeof(text), "%u:%02u", seconds / 60, seconds % 60);
        portResultsStat(portFieldTrialMedalName(i), text);
    }
    if (before == 0 || frames < before) {
        gPortTrialBests[trial] = frames;
        portTrialWriteRecords();
    }
    // Each medal pays a file once: a bit each in a record of the file's.
    const std::string record = std::string("TRIAL_") + info.key;
    s32 paid = adventure::GetRecord(record.c_str());
    pouch::PouchData* const pouch = pouch::g_PouchData;
    for (int i = PORT_TRIAL_MEDAL_BRONZE; i <= medal; i++) {
        const s32 bit = 1 << (i - 1);
        if ((paid & bit) != 0) {
            continue;
        }
        paid |= bit;
        if (i == PORT_TRIAL_MEDAL_GOLD) {
            const char* const badge = GetTrials()[static_cast<size_t>(trial)].badge;
            pouch->getItem(badge);
            portResultsRewardMade(-1, modes::GetItemName(badge).c_str());
        } else {
            const int coins = 10 * i;
            pouch->coin = static_cast<s16>(std::min<int>(pouch->coin + coins, pouch::COIN_MAX));
            portResultsRewardMade(-1, portUiGameFormat("%d coins", coins));
        }
    }
    adventure::SetRecord(record.c_str(), paid);
    portResultsActions(PORT_RESULTS_RETRY | PORT_RESULTS_NEXT | PORT_RESULTS_MODES | PORT_RESULTS_LEAVE, StartNextTrial);
    portResultsRetryLabel("Try again");
    portResultsNextLabel("Next trial");
    portResultsShow(PORT_RESULTS_IN_FIELD);
}

features::EachFrame s_Frame([] {
    FollowRace();
    if (s_Run.state == STATE_OFF) {
        return;
    }
    if (features::IsModeOn()) {
        s_HasBegun = true;
    } else if (s_HasBegun) {
        const Run run = s_Run;
        s_Run = Run();
        s_HasBegun = false;
        // (otherwise the player left it, or went to the title in the middle of it)
        if (run.state == STATE_FINISHED && hud::IsInGame()) {
            if (run.course >= 0) {
                PayPlaybill(s_Result);
                ShowCourseResult();
            } else {
                FinishTrial(run.trial, run.frames);
            }
        }
        return;
    } else if (!runs::IsAsked(s_Run.course >= 0 ? COURSE_MODE : TRIAL_MODE) && !hud::IsInGame()) {
        s_Run = Run();
        return;
    }
    if (s_Run.state != STATE_RUNNING || !hud::IsInGame()) {
        return;
    }
    if (s_Run.course < 0 || !hud::IsInBattle()) {
        s_Run.frames += PAPER_CUT_FRAMES;  // (a battle doesn't count on a course, but in a trial it does)
    }
    const std::string room = pouch::g_PouchData->mapName.c_str();
    if (room != s_Run.room && GetMario() != nullptr) {
        s_Run.room = room;
        s_Run.isOnRide = false;
        if (s_Run.course >= 0) {
            EnterRoom();
        }
    }
    if (s_Run.trial >= 0) {
        CountTargets();
    }
});

// ---------------------------------------------------------------------------------------------------------------------
// The script functions, in the namespace "trials"
// ---------------------------------------------------------------------------------------------------------------------

void Done() { as::Context::current()->done(); }

/** The next run begins: false when there is none, for the mode was begun in another way. */
bool Begin() {
    Done();
    if (s_Run.course < 0 && s_Run.trial < 0) {
        return false;
    }
    Prepare();
    return true;
}
as::string GetRoom() {
    Done();
    return as::string(s_Run.course >= 0 ? gPortCourses[s_Run.course].start : gPortTrials[s_Run.trial].start);
}
as::string GetWay() {
    Done();
    return as::string(s_Run.course >= 0 ? COURSE_WAYS[s_Run.course] : GetTrials()[static_cast<size_t>(s_Run.trial)].way);
}
void Ready() {
    Done();
    s_Run.room = pouch::g_PouchData->mapName.c_str();
    s_Run.state = s_Run.state == STATE_STARTING ? STATE_READY : s_Run.state;
}
void Go() {
    Done();
    s_Run.state = s_Run.state == STATE_READY ? STATE_RUNNING : s_Run.state;
}
bool IsReady() {
    Done();
    return s_Run.state == STATE_READY && !s_Run.isAgain;
}
bool IsRunning() {
    Done();
    return s_Run.state == STATE_RUNNING && !s_Run.isAgain;
}
bool IsAgain() {
    Done();
    return s_Run.isAgain;
}
/** The way is unknown or a battle was lost: over, with nothing to show. */
void Stop() {
    Done();
    s_Run.state = STATE_LEAVING;
    s_Run.isAgain = false;
}
/** The ghost to race, "none" without one. */
as::string GetGhost() {
    Done();
    return as::string(s_Run.course >= 0 && portCourseHasGhost(s_Run.course, s_Ghost) != 0 ? GetGhostName(s_Ghost == PORT_COURSE_GHOST_LAST).c_str() : "none");
}
/** The name to keep this run under, first as the last one and then, if it is, as the best; "" for not at all. */
as::string GetKept(bool isLast) {
    Done();
    const bool isKept = s_Run.course >= 0 && s_Run.state == STATE_FINISHED && (isLast || s_IsNewBest);
    return as::string(isKept ? GetGhostName(isLast).c_str() : "");
}
/** The runs' recorder has written its file: Paper Cut's page looks for one with its own name. */
void TellKept(bool isLast) {
    Done();
    namespace stdfs = std::filesystem;
    char path[1024];
    portCourseGhostPath(s_Run.course, isLast ? 1 : 0, path, sizeof(path));
    std::error_code error;
    stdfs::copy_file(stdfs::u8path(files::GetSaveDirectory()) / "runs" / stdfs::u8path("ghost_" + GetGhostName(isLast) + ".txt"), stdfs::u8path(path),
                     stdfs::copy_options::overwrite_existing, error);
}

// The mode was begun in the world and not on Paper Cut's page: its script asks which one.
bool HasChoice() {
    Done();
    return s_Run.course >= 0 || s_Run.trial >= 0;
}
bool IsOpen(bool isCourse, int index) {
    Done();
    return isCourse ? portCourseOpen(index) != 0 : portFieldTrialClosed(index) == nullptr && !GetTrials()[static_cast<size_t>(index)].targets.empty();
}
int GetCount(bool isCourse) {
    Done();
    return isCourse ? PORT_COURSES : PORT_TRIALS;
}
as::string GetName(bool isCourse, int index) {
    Done();
    return as::string(portTr(isCourse ? gPortCourses[index].name : gPortTrials[index].name));
}
void Choose(bool isCourse, int index) {
    Done();
    portCourseRecords();
    portTrialRecords();
    s_Run = Run();
    (isCourse ? s_Run.course : s_Run.trial) = index;
    s_Run.state = STATE_STARTING;
    s_HasBegun = true;
}

as::RegisterNamespace s_Namespace("trials");
as::RegisterGlobalFunction s_HasChoice("trials", asFUNCTION(HasChoice), "bool HasChoice()");
as::RegisterGlobalFunction s_IsOpen("trials", asFUNCTION(IsOpen), "bool IsOpen(bool is_course, int index)");
as::RegisterGlobalFunction s_GetCount("trials", asFUNCTION(GetCount), "int GetCount(bool is_course)");
as::RegisterGlobalFunction s_GetName("trials", asFUNCTION(GetName), "string GetName(bool is_course, int index)");
as::RegisterGlobalFunction s_Choose("trials", asFUNCTION(Choose), "void Choose(bool is_course, int index)");
as::RegisterGlobalFunction s_Begin("trials", asFUNCTION(Begin), "bool Begin()");
as::RegisterGlobalFunction s_GetRoom("trials", asFUNCTION(GetRoom), "string GetRoom()");
as::RegisterGlobalFunction s_GetWay("trials", asFUNCTION(GetWay), "string GetWay()");
as::RegisterGlobalFunction s_Ready("trials", asFUNCTION(Ready), "void Ready()");
as::RegisterGlobalFunction s_Go("trials", asFUNCTION(Go), "void Go()");
as::RegisterGlobalFunction s_IsReady("trials", asFUNCTION(IsReady), "bool IsReady()");
as::RegisterGlobalFunction s_IsRunning("trials", asFUNCTION(IsRunning), "bool IsRunning()");
as::RegisterGlobalFunction s_IsAgain("trials", asFUNCTION(IsAgain), "bool IsAgain()");
as::RegisterGlobalFunction s_Stop("trials", asFUNCTION(Stop), "void Stop()");
as::RegisterGlobalFunction s_GetGhost("trials", asFUNCTION(GetGhost), "string GetGhost()");
as::RegisterGlobalFunction s_GetKept("trials", asFUNCTION(GetKept), "string GetKept(bool is_last)");
as::RegisterGlobalFunction s_TellKept("trials", asFUNCTION(TellKept), "void TellKept(bool is_last)");

// ---------------------------------------------------------------------------------------------------------------------

/** Paper Cut's numbers for where a run is; the two lists of them are alike. */
int GetPortState() {
    static_assert(static_cast<int>(PORT_COURSE_RESTARTING) == static_cast<int>(PORT_TRIAL_RESTARTING) &&
                      static_cast<int>(PORT_COURSE_LEAVING) == static_cast<int>(PORT_TRIAL_LEAVING),
                  "the states");
    static const int s_States[] = {PORT_COURSE_OFF, PORT_COURSE_STARTING, PORT_COURSE_READY, PORT_COURSE_RUNNING, PORT_COURSE_FINISHED, PORT_COURSE_LEAVING};
    return s_Run.isAgain ? static_cast<int>(PORT_COURSE_RESTARTING) : s_States[s_Run.state];
}

const char* GetRefusal(const char* mode) {
    if (adventure::GetRecord("HARDCORE_ID") != 0) {
        return "Not on a hardcore file.";
    }
    if (portApSessionOn()) {  // its end puts the file back
        return "Not in an Archipelago game: items sent and received can't go back.";
    }
    return runs::GetStartRefusal(mode);
}

/**
 * What a row of the pause menu answers when what it asks has to wait for the menu to be gone: words with "once the menu
 * is closed", by which the menu closes itself. Out of the menu the caller is told that it is done.
 */
int Accept(const char** why, const char* words) {
    if (ui::hud::g_WinWork.openStep != ui::hud::WIN_OPEN_STEP_RUN) {
        return 1;
    }
    *why = words;
    return 0;
}

const char* const STARTS = "It starts once the menu is closed.";
const char* const LEAVES = "The run is left once the menu is closed.";

/** From the start again: the script sees it. */
int Restart(const char** why) {
    if (s_Run.state != STATE_READY && s_Run.state != STATE_RUNNING) {
        *why = "Not now.";
        return 0;
    }
    s_Run.isAgain = true;
    return Accept(why, STARTS);
}

int Leave(const char** why, const char* mode) {
    if (s_Run.state == STATE_OFF) {
        *why = "Not now.";
        return 0;
    }
    if (runs::IsAsked(mode)) {
        runs::CancelStart(mode);
        s_Run = Run();
        return Accept(why, LEAVES);
    }
    s_Run.state = STATE_LEAVING;
    s_Run.isAgain = false;
    features::LeaveMode();
    return Accept(why, LEAVES);
}

/** A trial whose targets this game can't tell; it isn't on the pages. */
int IsTrialMissing(int i) { return i < 0 || i >= PORT_TRIALS || GetTrials()[static_cast<size_t>(i)].targets.empty() ? 1 : 0; }
[[maybe_unused]] const bool s_IsListSet = (gPortFieldTrialNotHere = IsTrialMissing, true);

}  // namespace

bool pce::fights::HasTrialRoom(int trial, const char* room) {
    if (IsTrialMissing(trial) != 0) {
        return false;
    }
    const std::vector<Target>& targets = GetTrials()[static_cast<size_t>(trial)].targets;
    return strcmp(gPortTrials[trial].start, room) == 0 ||
           std::any_of(targets.begin(), targets.end(), [room](const Target& target) { return strcmp(target.room, room) == 0; });
}

extern "C" {

int portCourseStart(int i, int ghost, const char** why) {
    if (i < 0 || i >= PORT_COURSES) {
        *why = "No such course.";
        return 0;
    }
    if ((*why = GetRefusal(COURSE_MODE)) != nullptr) {
        return 0;
    }
    if (portCourseOpen(i) == 0) {
        *why = "This course opens later in the story.";
        return 0;
    }
    portCourseRecords();
    s_Ghost = ghost >= 0 && ghost < PORT_COURSE_GHOSTS ? ghost : static_cast<int>(PORT_COURSE_GHOST_BEST);
    s_Run = Run();
    s_Run.course = i;
    s_Run.state = STATE_STARTING;
    s_HasBegun = false;
    runs::AskStart(COURSE_MODE);
    return Accept(why, STARTS);
}

int portCourseRestart(const char** why) { return Restart(why); }
int portCourseLeave(const char** why) { return Leave(why, COURSE_MODE); }
int portCourseState(void) { return s_Run.course >= 0 ? GetPortState() : static_cast<int>(PORT_COURSE_OFF); }
int portCourseActive(void) { return s_Run.course; }
int portCourseGhost(void) { return s_Ghost; }
unsigned portCourseFrames(void) { return s_Run.course >= 0 ? s_Run.frames : 0; }
int portCourseOffRoute(void) { return s_Run.course >= 0 && s_Run.state == STATE_RUNNING && s_Run.isOff ? 1 : 0; }

unsigned portCourseCheckpoint(int* index, int* count, int* delta, int* hasDelta) {
    *index = s_Run.record.count;
    *count = s_Run.course >= 0 ? portCourseRoute(s_Run.course)->count : 0;
    *delta = s_Run.delta;
    *hasDelta = s_Run.hasDelta ? 1 : 0;
    return s_Checkpoints;
}

unsigned portCourseResult(PortCourseResult* out) {
    if (out != nullptr) {
        *out = s_Result;
    }
    return s_Results;
}

int portFieldTrialStart(int i, const char** why) {
    if (IsTrialMissing(i) != 0) {
        *why = NOT_HERE;
        return 0;
    }
    if ((*why = GetRefusal(TRIAL_MODE)) != nullptr || (*why = portFieldTrialClosed(i)) != nullptr) {
        return 0;
    }
    portTrialRecords();
    s_Run = Run();
    s_Run.trial = i;
    s_Run.state = STATE_STARTING;
    s_HasBegun = false;
    portDiscoverUsed("field_trials");
    runs::AskStart(TRIAL_MODE);
    return Accept(why, STARTS);
}

int portFieldTrialRestart(const char** why) { return Restart(why); }
int portFieldTrialLeave(const char** why) { return Leave(why, TRIAL_MODE); }
int portFieldTrialState(void) { return s_Run.trial >= 0 ? GetPortState() : static_cast<int>(PORT_TRIAL_OFF); }
int portFieldTrialActive(void) { return s_Run.trial; }
unsigned portFieldTrialFrames(void) { return s_Run.trial >= 0 ? s_Run.frames : 0; }

void portFieldTrialTargets(int* done, int* count, int* leftHere) {
    *done = *count = *leftHere = 0;
    if (s_Run.trial < 0) {
        return;
    }
    const std::vector<Target>& targets = GetTrials()[static_cast<size_t>(s_Run.trial)].targets;
    *count = static_cast<int>(targets.size());
    for (size_t i = 0; i < s_Run.done.size(); i++) {
        *done += s_Run.done[i] ? 1 : 0;
        *leftHere += !s_Run.done[i] && s_Run.room == targets[i].room ? 1 : 0;
    }
}

}  // extern "C"
