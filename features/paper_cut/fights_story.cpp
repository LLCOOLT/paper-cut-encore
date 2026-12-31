// What Paper Cut's bingo card, time trials and field trials (extern/paper_cut/include/port/bingo_card.h, course_list.h,
// field_trial_list.h) ask of the file in play. The card, the lists, the medals and the records are Paper Cut's own code.
#include <string.h>

#include <algorithm>
#include <iterator>
#include <string>

#include "adventure_core/core.h"
#include "bingo/bingo.h"
#include "fights_battles.h"
#include "fights_numbers.h"
#include "fights_trials.h"
#include "framework/kit.h"
#include "framework/mode.h"
#include "hud/hud.h"
#include "mode_kit/kit.h"
#include "mode_kit/story.h"
#include "port/bingo_card.h"
#include "port/course_list.h"
#include "port/field_trial_list.h"
#include "port/party.h"
#include "port/tr.h"
#include "pouch/pouch.h"
#include "pouch/switch.h"
#include "story_events/story_events.h"
#include "world_numbers.h"

namespace {

bool IsFileInPlay() { return pce::adventure::IsInGame() && pouch::g_PouchData != nullptr; }

/** Paper Cut's numbers of the story's steps are the GameCube game's. */
bool HasReached(int story) { return IsFileInPlay() && pce::modes::HasReached(story); }

/** Whether the file has what the goal asks for. */
int IsMet(const PortBingoGoal* goal, void*) {
    pouch::PouchData* const pouch = pouch::g_PouchData;
    const int wanted = goal->a;
    int count = 0;
    switch (goal->kind) {
    case PORT_BINGO_ITEM: {
        const char* const item = pce::paper_cut::FindItem(wanted);
        return item != nullptr && pouch->checkItem(item) != 0;
    }
    case PORT_BINGO_PARTNER:
        return wanted > 0 && wanted < pouch::PARTY_COUNT && pouch->party[wanted].joined;
    case PORT_BINGO_COINS:
        return pouch->coin >= wanted;
    case PORT_BINGO_LEVEL:
        return pouch->level >= wanted;
    case PORT_BINGO_STARPIECE:
        return pouch->starPiece >= wanted;
    case PORT_BINGO_SHINE:
        return pouch->superCoin >= wanted;
    case PORT_BINGO_BADGES:
        return pce::modes::CountBadges().have >= wanted;
    case PORT_BINGO_TATTLES:
        return pce::modes::CountTattles().have >= wanted;
    case PORT_BINGO_RECIPES:
        return pce::modes::CountRecipes().have >= wanted;
    case PORT_BINGO_TROUBLES:
        return pce::modes::CountTroubles() >= wanted;
    case PORT_BINGO_MAXHP:
        return pouch->maxHpBase >= wanted;
    case PORT_BINGO_MAXBP:
        return pouch->maxBp >= wanted;
    case PORT_BINGO_PIT:
        return pouch::g_Switch != nullptr && pouch::g_Switch->getGsw("GSW_MAP_JON_MAX_FLOOR") >= wanted;
    case PORT_BINGO_RANK:
        for (const pouch::PouchParty& partner : pouch->party) {
            count = std::max(count, partner.joined ? static_cast<int>(partner.lv) : 0);
        }
        return count >= wanted;
    case PORT_BINGO_BOOTS:
        return pouch->getBootsLv() >= wanted;
    case PORT_BINGO_HAMMER:
        return pouch->getHammerLv() >= wanted;
    case PORT_BINGO_CRYSTALS:
        for (int star = 1; star <= 7; star++) {  // (the lowest bit is the Magical Map's)
            count += pouch->starStones >> star & 1;
        }
        return count >= wanted;
    case PORT_BINGO_EQUIPPED:
        for (const std::string& badge : pouch->equipBadges) {
            count += !badge.empty() && badge != pouch::ITEM_NULL ? 1 : 0;
        }
        return count >= wanted;
    default:
        return 0;
    }
}

pce::features::EachFrame s_Frame([] {
    static unsigned s_Tick = 0;
    // A mode's Mario isn't the file's, and what he has counts for no card.
    if (portBingoSeed()[0] == '\0' || !IsFileInPlay() || pce::features::IsModeOn() || !pce::bingo::IsCardOfFile()) {
        return;
    }
    if (++s_Tick % 15 == 0) {  // four times a second is plenty
        portBingoCheck(IsMet, nullptr);
    }
});

}  // namespace

void pce::bingo::Check() {
    if (IsFileInPlay() && IsCardOfFile()) {
        portBingoCheck(IsMet, nullptr);
    }
}

extern "C" {

void portBingoGoalName(const PortBingoGoal* goal, int game, char* out, size_t size) {
    (void)game;  // (this game's texts reach Paper Cut's code in UTF-8 either way)
    std::string name;
    if (goal->kind == PORT_BINGO_PARTNER && goal->a > 0 && goal->a < pouch::PARTY_COUNT && IsFileInPlay()) {
        name = pce::modes::GetPartnerName(goal->a);
    } else if (goal->kind == PORT_BINGO_ITEM) {
        const char* const item = pce::paper_cut::FindItem(goal->a);
        name = item != nullptr ? pce::modes::GetItemName(item) : "";
        // The curses are no things here and have no names of their own.
        static const struct {
            const char* item;
            const char* name;
        } CURSES[] = {{"ITEM_KEY_SLIT", "Paper Mode"}, {"ITEM_KEY_ROLL", "Tube Mode"}, {"ITEM_KEY_PLANE", "Plane Mode"}, {"ITEM_KEY_SHIP", "Boat Mode"}};
        for (const auto& curse : CURSES) {
            if (name == curse.item) {
                name = portTrGame(curse.name);
            }
        }
    }
    pce::fights::Copy(name.empty() ? "?" : name, out, static_cast<int>(size));
}

// ---------------------------------------------------------------------------------------------------------------------
// The time trials
// ---------------------------------------------------------------------------------------------------------------------

int portCourseStoryPast(int story) { return HasReached(story) ? 1 : 0; }

// (the runs: fights_trials.cpp)

// ---------------------------------------------------------------------------------------------------------------------
// The field trials
// ---------------------------------------------------------------------------------------------------------------------

int portTrialFileInPlay(void) { return IsFileInPlay() ? 1 : 0; }
int portTrialStoryReached(int story) { return HasReached(story) ? 1 : 0; }
int portTrialPartnerHere(int partner) {
    return IsFileInPlay() && partner > 0 && partner < pouch::PARTY_COUNT && pouch::g_PouchData->party[partner].joined &&
                   !pouch::g_PouchData->party[partner].away
               ? 1
               : 0;
}
// Between a chapter's boss and the next chapter two rooms begin with a scene of the story at one step of it (Peach's mail in
// Petal Meadows, the Punies underground): a trial that comes by there waits until the player has seen it.
int portTrialSceneWaits(int i) {
    static const struct {
        const char* room;
        int step;
    } SCENES[] = {{"hei_01", 62}, {"tik_04", 65}};
    return std::any_of(std::begin(SCENES), std::end(SCENES),
                       [i](const auto& scene) { return story_events::GetHere() == scene.step && pce::fights::HasTrialRoom(i, scene.room); }) ? 1 : 0;
}

}  // extern "C"
