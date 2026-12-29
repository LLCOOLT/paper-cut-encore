// For the tests: starts Paper Cut's modes as the buttons of its pages do, and leaves them, by the live player's steps "start", "leave" and "goals".
#include <stdio.h>
#include <stdlib.h>

#include <string>
#include <vector>

#include "port/achievements.h"
#include "port/battlex.h"
#include "port/courses.h"
#include "port/dojo.h"
#include "port/field_trials.h"
#include "port/glitz_career.h"
#include "port/mode_leave.h"
#include "port/modes.h"
#include "port/pit1000.h"
#include "port/playbill.h"
#include "port/playmodes.h"
#include "port/postgame.h"
#include "port/postgame_extra.h"
#include "port/raid.h"
#include "port/rogue.h"
#include "port/rogue_meta.h"
#include "port/screening.h"
#include "port/wrapped.h"
#include "roguelike/run.h"

namespace {

/** The dojo with one of the Glitz Pit's fighters. */
int StartDummy(int dummy, int attacks, const char** why) {
    PortDojoSetup setup = {};
    setup.dummy = dummy;
    setup.attacks = attacks;
    return portDojoStart(&setup, why);
}

const struct {
    const char* name;
    int (*start)(int number, int other, const char** why);
} STARTS[] = {
    {"champion", [](int, int, const char** why) { return portChampionStart(why); }},
    {"nighttail", [](int, int, const char** why) { return portNighttailStart(why); }},
    {"dummy", StartDummy},
    {"refight", [](int boss, int loadout, const char** why) { return portModeRefight(boss, loadout, why); }},
    {"mode", [](int mode, int loadout, const char** why) { return portModeStart(mode, loadout, why); }},
    {"rush_remix", [](int tier, int loadout, const char** why) { return portModeStartRemix(tier, loadout, why); }},
    {"match", [](int team, int tier, const char** why) { return portExhibitionStartTier(team, tier, why); }},
    {"gauntlet", [](int, int, const char** why) { return portExhibitionGauntletStart(why); }},
    {"tower_seed", [](int seed, int, const char** why) { return portTowerStartSeed(static_cast<unsigned>(seed), why); }},
    {"pit1000", [](int, int, const char** why) { return portPit1000Start(why); }},
    {"pitcoop", [](int, int, const char** why) { return portPitCoopStart(why); }},
    {"tower", [](int act, int, const char** why) { return act > 0 ? portTowerStartAct(act, why) : portTowerStart(why); }},
    {"chapter", [](int chapter, int kit, const char** why) { return portChapterSetKit(kit), portChapterStart(chapter, why); }},
    {"rogue", [](int stop, int which, const char** why) {  // with a stop's number: the run begins with it
         pce::rogue::SetTestStop(stop, which);
         return portRogueStart(why);
     }},
    {"rogue_on", [](int, int, const char** why) { return portRogueContinue(why); }},
    {"rogue_daily", [](int, int, const char** why) { return portRogueStartDaily(why); }},
    {"raid", [](int boss, int, const char** why) { return portRaidStartBoss(boss, why); }},
    {"career", [](int isFresh, int, const char** why) { return portGlitzCareerStart(isFresh, why); }},
    {"puzzle", [](int puzzle, int isMaster, const char** why) { return isMaster == 1 ? portPuzzleStartMaster(puzzle, why) : portPuzzleStart(puzzle, isMaster == 2, why); }},  // (2: as the day's)
    {"trial", [](int trial, int, const char** why) { return portFieldTrialStart(trial, why); }},
    {"course", [](int course, int ghost, const char** why) { return portCourseStart(course, ghost, why); }},
    {"curtain", [](int, int, const char** why) { return portCurtainReplay(why); }},
    {"trick", [](int trick, int, const char** why) { return trick < 0 ? portTrickSaveHere("Test spot", why) : portTrickWarp(trick, why); }},
    {"scene", [](int scene, int, const char** why) { return (*why = portScreeningRequest(scene)) == nullptr ? 1 : 0; }},
};

/** The Playbill: the tickets, and each goal that is met. */
void ShowGoals() {
    fprintf(stderr, "[check] tickets %d, title %s\n", portPlaybillTickets(), portPlaybillTitle());
    for (int i = 0; i < portPlaybillModeCount(); i++) {
        const char* const mode = portPlaybillModeId(i);
        for (int goal = 0; goal < portPlaybillGoalCount(mode); goal++) {
            if (portPlaybillGoalMet(mode, portPlaybillGoalKey(mode, goal)) != 0) {
                fprintf(stderr, "[check] goal %s.%s: %s\n", mode, portPlaybillGoalKey(mode, goal), portPlaybillGoalName(mode, goal));
            }
        }
    }
}

}  // namespace

/** Does the step, or says that it is none of these. */
bool pce_PilotModes(const std::string& step, const std::vector<std::string>& words) {
    if (step == "goals") {
        ShowGoals();
        return true;
    }
    if (step == "count" && words.size() > 1) {  // what a mode counts for the achievements: count KEY NUMBER, or count KEY bit NUMBER
        if (words[1] == "bit") {
            portAchievementCounterBit(words[0].c_str(), words.size() > 2 ? atoi(words[2].c_str()) : 0);
        } else {
            portAchievementCounterAdd(words[0].c_str(), atoi(words[1].c_str()));
        }
        fprintf(stderr, "[check] count %s = %d\n", words[0].c_str(), portAchievementCounter(words[0].c_str()));
        return true;
    }
    if (step == "goal" && words.size() > 1) {  // meets a goal of the Playbill: goal MODE KEY
        fprintf(stderr, "[check] goal %s.%s met: %d\n", words[0].c_str(), words[1].c_str(), portModeGoal(words[0].c_str(), words[1].c_str()));
        return true;
    }
    if (step == "unlock" && !words.empty()) {  // gives an unlock of the Playbill: unlock rogue.coins
        portUnlockGrant(words[0].c_str());
        fprintf(stderr, "[check] unlock %s: %d\n", words[0].c_str(), portUnlockOwned(words[0].c_str()));
        return true;
    }
    if (step == "leave") {
        const char* why = nullptr;
        const int isLeft = portModeLeave(&why);
        fprintf(stderr, "[check] leave %s\n", isLeft != 0 ? "asked" : why != nullptr ? why : "refused");
        return true;
    }
    if (step != "start" || words.empty()) {
        return false;
    }
    const auto number = [&words](size_t i) { return i < words.size() ? static_cast<int>(strtol(words[i].c_str(), nullptr, 0)) : 0; };
    for (const auto& entry : STARTS) {
        if (words[0] == entry.name) {
            const char* why = nullptr;
            const int isStarted = entry.start(number(1), number(2), &why);
            fprintf(stderr, "[check] start %s: %s\n", entry.name, isStarted != 0 ? "begins" : why != nullptr ? why : "refused");
            return true;
        }
    }
    return false;
}
