#pragma once
// The run under way, and the windows it opens (run.cpp, stops.cpp). See rules.h for how the parts fit together.

#include <functional>
#include <string>
#include <vector>

#include "rules.h"
#include "types.h"

namespace pce {
namespace rogue {

struct Run {
    bool isOn = false;
    unsigned seed = 0;
    int difficulty = NORMAL, floors = 10, encore = 0;
    unsigned unlocks = 0;
    bool isDaily = false;
    std::vector<Floor> tour;
    int floor = 1;
    int lanes[FLOORS_MAX + 1];  // the lane taken on each floor; -1: not chosen yet
    int revives = 0;
    int picks = 0, skipped = 0, coins = 0, bosses = 0, tough = 0;
    std::string friends;      // who stands in each partner's place, while the run is kept
    std::string pickList;     // for the history
    bool isRewardOwed = false;  // a boss was beaten: a partner's next rank comes first
    unsigned long long timeBefore = 0;  // played on other days
    s64 startTime = 0;
    std::vector<unsigned long long> splits;  // how long each floor of this sitting took, in milliseconds; [0] is floor 1
    unsigned long long floorTime = 0;        // the run's time when this floor began
    std::string cause;  // the first enemy of the last battle
    int partner = 0;    // the one Mario wants beside him; 0: whoever is

    bool has(int unlock) const { return (unlocks >> unlock & 1) != 0; }
    const Floor& here() const { return tour[static_cast<size_t>(floor)]; }
    int stop() const { return lanes[floor] >= 0 ? here().stops[lanes[floor]] : STOP_NONE; }
};
Run& GetRun();
/** For the tests: the next run begins with this stop (STOP_*), at this boss, area or event of the lists. STOP_NONE: as planned. */
void SetTestStop(int stop, int which);
unsigned long long GetRunTime();

/** What a run is, for everybody who plays the same one. */
struct Plan {
    unsigned seed = 0;
    int difficulty = NORMAL, floors = 10;
};
/** What the settings ask of the next run, with a seed drawn if they name none. */
Plan GetNextPlan();
/** Starts the run in a room, where each player has one of his own; null, or why not, in English. */
const char* StartInRoom(const Plan& plan);
/** Counts the runs that have ended, and how the last one did. */
int GetEndCount();
Result GetLastResult();

/** Whether a run is kept to go on with. */
bool IsRunKept();
/** The number of the window that was opened last; a guest of a run together counts on from the host's. */
unsigned GetWindowCount();
void SetWindowCount(unsigned count);

/** The run is over, or is left to go on another day. */
void FinishRun(Result result);
void LeaveRun();

// Pictures of windows that are no wares: the GameCube game's numbers of its items.
const int ITEM_SHINE_SPRITE = 0x57, ITEM_STAR_PIECE = 0x7d, ITEM_SLEEPY_SHEEP = 0x8a, ITEM_MYSTERY = 0xa3, ITEM_HP_PLUS = 0x116, ITEM_FP_PLUS = 0x118;

/** One thing of a reward or a shop as its window shows it (pictures.cpp). */
struct Card {
    int icon = -1;  // the kit's number of its picture
    std::u16string name, about;
    std::string kind;  // under the name of a reward
    int price = 0;
    bool isRare = false, isSold = false;
};

/** A question of the run with a list under it. It is gone once it is answered; an answer may open the next. */
struct Window {
    struct Row {
        std::u16string text;
        std::function<void()> choose;
    };
    std::u16string text;
    std::vector<Row> rows;
    std::u16string last;           // the last row, which B takes too
    std::function<void()> leave;   // what it does

    // Those with pictures have their own look; the others are the game's message with a list.
    enum Look { LOOK_LIST, LOOK_DRAFT, LOOK_SHOP, LOOK_OFFER, LOOK_TOUR };
    Look look = LOOK_LIST;
    std::string title;        // of the cards
    std::vector<Card> cards;  // one for each row
    std::vector<int> lanes;   // of the tour: the lane of each of the first rows; one row more is Mario's things
    int skipCoins = 0;        // what leaving the cards pays
    int icon = -1;            // beside an offer's text
    int cursor = 0;           // where it begins
    bool mustChoose = false;  // B does nothing
    unsigned number = 0;      // OpenWindow counts them
};
void OpenWindow(const Window& window);
/** The window that waits for an answer, or null; AnswerWindow gives it: a row, or -1 for the last. */
const Window* GetWindow();
void AnswerWindow(int row);

/**
 * The rewards and Mario's things for another run, such as the Pit of 1000 (stops.cpp): its windows go to `open`, and `back`
 * follows once Mario's things are closed. The rewards follow from `seed` and `floor`, as on normal without unlocks.
 */
struct Guest {
    unsigned seed = 0;
    int floor = 0;
    std::function<void(const Window&)> open;
    std::function<void()> back;
};
void OpenGuestDraft(const Guest& guest);
void OpenGuestThings(const Guest& guest);
/** The name of the first enemy of the battle that is on, in UTF-8. */
std::string GetFirstFoe();
/** For stops.cpp: whose windows they are now. */
void SetGuest(const Guest& guest);
bool HasGuest();
void LeaveGuest();
/** Whom the player wants beside Mario since the last call; 0: he hasn't said. */
int TakeGuestPartner();

/** The mode's text ROGUELIKE_`name`; each %s becomes the next of `values`. */
std::u16string Say(const std::string& name, const std::vector<std::u16string>& values = {});
std::u16string Number(long long number);
/** A text of the game without its marks, or nothing. */
std::u16string GetGameText(const char* label);
std::string ToNarrow(const std::u16string& text);

// stops.cpp
/** The things that the unlocks give at the start. */
void GiveUnlocks();
/** The reward after a battle: one of three. */
void OpenReward(bool isBetter);
/** The shop, the event, the inn or the chest of this floor. */
void OpenStop();
/** Where to go on this floor. */
void OpenTour();
/** HP, FP and the partners' HP; `part` of them, 1 for all, 2 for half. */
void Heal(int part);

}  // namespace rogue
}  // namespace pce
