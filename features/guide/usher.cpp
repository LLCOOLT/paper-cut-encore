// The Box Office's usher, a Pianta outside the Pianta Parlor: this week's bill, the counter with what costs least and the way to the
// Box Office's own page. The words and the order of the counter are Paper Cut's (port/src/aurora/playbill_usher_aurora.c).
#include <stdio.h>

#include <algorithm>
#include <string>
#include <vector>

#include "../framework/kit.h"
#include "../mode_kit/kit.h"
#include "../pages/pages.h"
#include "../paper_cut/settings_tab.h"
#include "../story_extras/people.h"
#include "port/labs.h"
#include "port/mode_leave.h"
#include "port/playbill.h"
#include "port/postgame_extra.h"
#include "port/tr.h"

namespace pce {
namespace guide {
namespace {

using pages::Page;
using pages::Row;

template <typename... Values>
std::string Say(const char* english, Values... values) {
    char line[512];
    snprintf(line, sizeof(line), portPgTr(english), values...);
    return line;
}
std::u16string ToPages(const std::string& text) { return modes::MakePages(text); }

bool IsWanted() { return portLabOn("playbill") != 0 && portModeOn("box_office") != 0 && people::IsStoryAt("STG2_44"); }

// ---------------------------------------------------------------------------------------------------------------------
// The counter
// ---------------------------------------------------------------------------------------------------------------------

const size_t COUNTER = 5;

/** A gift that was paid for and isn't in this file yet. */
bool IsToClaim(int ware) {
    return portUnlockKind(ware) == PB_UNLOCK_GIFT && portUnlockOwned(portUnlockId(ware)) && !portUnlockClaimed(portUnlockId(ware));
}

/** The cheapest of the kind that isn't owned nor on the counter yet, or -1. */
int FindCheapest(int kind, const std::vector<int>& counter) {
    int best = -1;
    for (int i = 0; i < portUnlockCount(); i++) {
        if (portUnlockShown(i) && portUnlockKind(i) == kind && portUnlockCost(i) > 0 && !portUnlockOwned(portUnlockId(i)) &&
            std::find(counter.begin(), counter.end(), i) == counter.end() && (best < 0 || portUnlockCost(i) < portUnlockCost(best))) {
            best = i;
        }
    }
    return best;
}

/** Gifts to claim first, then a gift and a title in turn, the cheapest first. */
std::vector<int> GetCounter() {
    std::vector<int> counter;
    for (int i = 0; i < portUnlockCount() && counter.size() < COUNTER; i++) {
        if (portUnlockShown(i) && IsToClaim(i)) {
            counter.push_back(i);
        }
    }
    for (int turn = 0; counter.size() < COUNTER; turn++) {
        const int kinds[] = {PB_UNLOCK_GIFT, PB_UNLOCK_TITLE};
        int ware = FindCheapest(kinds[turn % 2], counter);
        ware = ware < 0 ? FindCheapest(kinds[1 - turn % 2], counter) : ware;
        if (ware < 0) {
            break;
        }
        counter.push_back(ware);
    }
    return counter;
}

std::string GetName(int ware) { return portUnlockGameName(ware) != nullptr ? portUnlockGameName(ware) : portPgTr(portUnlockName(ware)); }

void Deal(int ware) {
    const char* const id = portUnlockId(ware);
    const char* why = nullptr;
    std::string answer;
    bool isDone = portUnlockOwned(id) || portUnlockBuy(id, &why);
    if (isDone && portUnlockKind(ware) == PB_UNLOCK_TITLE) {
        portPlaybillWear(id);
        answer = Say("Here you go! You're wearing the title %s now.", GetName(ware).c_str());
    } else if (isDone && portUnlockKind(ware) == PB_UNLOCK_GIFT) {
        isDone = portUnlockClaim(id, &why) != 0;
        answer = Say("Here you go! %s is in your bag.", GetName(ware).c_str());
    }
    fprintf(stderr, "[playbill] usher: %s %s\n", isDone ? "dealt" : "couldn't deal", id);
    pages::CloseAll();
    pages::OpenText(ToPages(isDone ? answer : Say(why != nullptr ? why : "Maybe next time.")));
}

void OpenCounter() {
    const std::vector<int> counter = GetCounter();
    if (counter.empty()) {
        pages::OpenText(ToPages(Say("There's nothing at the counter for you right now. Come back with more tickets!")));
        return;
    }
    Page page;
    page.text = [] { return ToPages(Say("Here's what's at the counter today.")); };
    page.rows = [counter] {
        std::vector<Row> rows;
        for (const int ware : counter) {
            rows.push_back({ToPages(IsToClaim(ware) ? Say("Claim %s", GetName(ware).c_str())
                                                    : Say("%s (%d tickets)", GetName(ware).c_str(), portUnlockCost(ware))),
                            [ware] { Deal(ware); }});
        }
        return rows;
    };
    page.no = [] { pages::OpenText(ToPages(Say("Maybe next time."))); };
    pages::Open(page);
}

// ---------------------------------------------------------------------------------------------------------------------
// The talk
// ---------------------------------------------------------------------------------------------------------------------

void TellWeek() {
    int acts[PB_WEEK_ACTS], played[PB_WEEK_ACTS], count = 0;
    std::string names[PB_WEEK_ACTS];
    portPlaybillWeek(acts, played);
    for (int i = 0; i < PB_WEEK_ACTS; i++) {
        names[i] = portPgTr(portPlaybillModeName(acts[i]));
        count += played[i] != 0 ? 1 : 0;
    }
    const char *why = nullptr, *goal = nullptr;
    const int next = portPlaybillNext(&why, &goal);
    // (the page opened last shows first)
    pages::OpenText(ToPages(next >= 0 ? Say("Next up: %s.", portPgTr(portPlaybillModeName(next)))
                                      : Say("You've seen every show on the bill. Bravo!")));
    pages::OpenText(ToPages(Say("Each pays %d tickets, and all three %d more. You've played %d of them.", portPlaybillWeekBonus(),
                                portPlaybillWeekFullHouse(), count)));
    pages::OpenText(ToPages(Say("This week's bill is %s, %s and %s.", names[0].c_str(), names[1].c_str(), names[2].c_str())));
}

bool s_IsPageAsked = false;

void Talk() {
    Page page;
    page.text = [] {
        const std::string title = portPlaybillTitleName(portPgTr);
        return ToPages(Say("Welcome to the Box Office! You have %d tickets to spend.", portPlaybillTickets()) + "\n" +
                       (title.empty() ? Say("You have no title yet: the counter sells them.")
                                      : Say("You're wearing the title %s.", title.c_str())));
    };
    page.rows = [] {
        return std::vector<Row>{{ToPages(Say("This week's bill")), [] {
                                     pages::CloseAll();
                                     TellWeek();
                                 }},
                                {ToPages(Say("The counter")), [] {
                                     pages::CloseAll();
                                     OpenCounter();
                                 }},
                                {ToPages(Say("Open the Box Office")), [] {
                                     pages::CloseAll();
                                     pages::OpenText(ToPages(Say("Right this way!")));
                                     s_IsPageAsked = true;
                                 }}};
    };
    page.no = [] { pages::OpenText(ToPages(Say("Enjoy the show!"))); };
    pages::Open(page);
}
// West of the parlor's doors, off the way between them and the shop, as in the GameCube version of this feature, but some steps on:
// the pipe that comes up in the flower bed would hide him.
const people::Register s_Usher({"paper_cut_usher", "マフィア", "gor_03", -22.5f, 0.0f, 6.3f, 90.0f, IsWanted, Talk});

features::EachFrame s_Frame([] {
    if (s_IsPageAsked && features::IsFieldFree()) {
        s_IsPageAsked = false;
        pce_OpenPaperCutSettings("Modes", "Box Office");
    }
});

}  // namespace
}  // namespace guide
}  // namespace pce
