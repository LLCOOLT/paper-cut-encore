// The Excess Express after its chapter: rides that begin at dusk, and small cases to solve between its cars.
#include <string>
#include <vector>

#include "encore/features.h"
#include "framework/kit.h"
#include "framework/mode.h"
#include "pages/pages.h"
#include "people.h"
#include "pouch/pouch.h"
#include "pouch/switch.h"
#include "wld/fld/manager.h"
#include "wld/fld/maplink/manager.h"

namespace pce {
namespace {

using pages::GetText;
using pages::Page;
using pages::Row;

// Princess Peach's mail after chapter 6: Mario is back in Rogueport, and every ride from here on is one of his own.
const char AFTER_CHAPTER[] = "STG6_57";

// ---------------------------------------------------------------------------------------------------------------------
// Rides at dusk
// ---------------------------------------------------------------------------------------------------------------------

// The time of day that the cars are built for (the game's own number).
const char TIME[] = "GSW_RSH_TIME_ZONE";
enum Time { TIME_DAY, TIME_DUSK, TIME_NIGHT };
// Ours, in the save: this ride shows the dusk. So a file saved on the way goes on as it was.
const char RIDE[] = "GSWF_PCE_DUSK_RIDE";

/**
 * A ride begins by day in every way but the looks: the game knows no moving train at dusk, and its bed, its conductor and
 * its doors would not know what to do. So the number says "dusk" while a car is being built, and "day" while Mario walks.
 * That the cars look at the number only while they are built, and that this comes early enough for it, is not proven.
 */
void UpdateDusk() {
    if (!features::IsInGame() || features::IsModeOn()) {
        return;
    }
    pouch::Switch* flags = pouch::g_Switch;
    const std::string map = pouch::g_PouchData->mapName;
    static std::string s_Map;
    const std::string last = s_Map;
    s_Map = map;
    const bool isTrain = map.compare(0, 4, "rsh_") == 0;
    if (map == "rsh_02" && (last == "gor_04" || last == "pik_00") &&
        pce_GetOption("story_extras.express_dusk") != 0 &&
        people::IsStoryAt(AFTER_CHAPTER) && !flags->getGswf("GSWF_HOM_TRAIN_STOP_PIKARY") && !flags->getGswf("GSWF_HOM_TRAIN_STOP_GOROTUKI") &&
        flags->getGsw(TIME) == TIME_DAY) {
        flags->setGswf(RIDE, true);
    }
    if (!flags->getGswf(RIDE)) {
        return;
    }
    if (!isTrain) {
        flags->setGswf(RIDE, false);
        return;
    }
    if (features::IsFieldFree()) {
        if (flags->getGsw(TIME) == TIME_NIGHT) {
            flags->setGswf(RIDE, false);  // Mario slept, and the game went on in its own time
        } else {
            flags->setGsw(TIME, TIME_DAY);
        }
    } else if (last != map || wld::fld::g_Manager->m_MaplinkManager->m_Step != wld::fld::maplink::Manager::STEP_FIELD) {
        if (flags->getGsw(TIME) == TIME_DAY) {
            flags->setGsw(TIME, TIME_DUSK);
        }
    }
}
features::EachFrame s_Dusk(UpdateDusk);

// ---------------------------------------------------------------------------------------------------------------------
// The mysteries
// ---------------------------------------------------------------------------------------------------------------------

enum Case { CASE_TIMETABLE, CASE_TRUNK, CASE_WHISTLE, CASE_COUNT };
enum Step { STEP_NEW, STEP_FIRST_CLUE, STEP_SOLVED };
const char CASE[] = "GSW_PCE_EXPRESS_CASE";
const char STEP[] = "GSW_PCE_EXPRESS_STEP";
const s32 REWARD = 30;

s32 GetCase() { return pouch::g_Switch->getGsw(CASE) % CASE_COUNT; }
s32 GetStep() { return pouch::g_Switch->getGsw(STEP); }

bool IsMysteryOn() { return pce_GetOption("story_extras.express_mysteries") != 0 && people::IsStoryAt(AFTER_CHAPTER); }

/** A line of the case: "STORY_EXTRAS_CASE<case>_<what>". */
void Say(const char* what) { pages::OpenText(GetText("STORY_EXTRAS_CASE" + std::to_string(GetCase() + 1) + "_" + what)); }

/** Pays, and the next case waits. */
void Solve() {
    Say("SOLVED");
    people::AddCoins(REWARD);
    pouch::g_Switch->setGsw(CASE, (GetCase() + 1) % CASE_COUNT);
    pouch::g_Switch->setGsw(STEP, STEP_NEW);
}

void OpenLock() {
    Page page;
    page.text = [] { return GetText("STORY_EXTRAS_CASE2_ASK"); };
    page.rows = [] {
        std::vector<Row> rows;
        for (s32 i = 1; i <= 3; i++) {
            rows.push_back({GetText("STORY_EXTRAS_CASE2_CODE" + std::to_string(i)), [i] {
                                pages::Close();
                                if (i == 1) {
                                    Solve();
                                } else {
                                    Say("WRONG");
                                }
                            }});
        }
        return rows;
    };
    pages::Open(page);
}

void TalkDetective() {
    if (GetStep() < STEP_SOLVED) {
        Say(GetStep() == STEP_NEW ? "START" : "ON_THE_WAY");
    } else if (GetCase() == CASE_TRUNK) {
        OpenLock();
    } else {
        Solve();
    }
}

void TalkDiningCar() {
    Say("DINING_CAR");
    if (GetStep() == STEP_NEW) {
        pouch::g_Switch->setGsw(STEP, STEP_FIRST_CLUE);
    }
}

void TalkFrontCar() {
    // Without the clue from the dining car Mario doesn't know what to ask.
    if (GetStep() == STEP_NEW) {
        Say("FRONT_CAR_EARLY");
        return;
    }
    Say("FRONT_CAR");
    pouch::g_Switch->setGsw(STEP, STEP_SOLVED);
}

// Both stand in the corridor, where Mario comes by; the one of the dining car beside its counter.
const people::Register s_Detective({"people_detective", "キノピオ青", "rsh_02", 36.0f, 0.0f, 8.0f, 270.0f, IsMysteryOn, TalkDetective});
const people::Register s_DiningCar({"people_dining_car", "キノピオ", "rsh_03", -33.0f, 0.0f, 5.0f, 270.0f, IsMysteryOn, TalkDiningCar});
const people::Register s_FrontCar({"people_front_car", "キノピオ女桃", "rsh_04", -24.0f, 0.0f, 8.0f, 90.0f, IsMysteryOn, TalkFrontCar});

}  // namespace
}  // namespace pce
