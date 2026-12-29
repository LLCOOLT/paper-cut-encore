// Tickets for what is done in the modes. The modes only report what has happened (modes::ReportGoal); what it pays, and what
// the tickets buy, is here.
#include <stdlib.h>

#include <algorithm>
#include <cstring>

#include "../mode_kit/kit.h"
#include "mode_kit/story.h"
#include "pouch/pouch.h"

namespace pce {
namespace {

using namespace modes;

struct Show {
    const char* id;    // as the modes report it
    const char* mode;  // the mode's folder, or null
};
const Show SHOWS[] = {
    {"story", nullptr}, {"cards", "tattle_cards"}, {"quiz", "quiz_party"}, {"chapters", "chapter_select"}, {"bingo", "bingo"},
};
const int SHOW_COUNT = sizeof(SHOWS) / sizeof(SHOWS[0]);
const int FIRST_MODE = 1;  // what the bill of a week can have

struct Goal {
    const char* show;
    const char* key;
    int tickets;
};
const Goal GOALS[] = {
    {"story", "ch1", 10},           {"story", "ch4", 15},         {"story", "end", 30},        {"cards", "first_win", 10},
    {"cards", "regular", 15},       {"cards", "champion", 25},    {"quiz", "played", 5},       {"quiz", "won", 10},
    {"quiz", "perfect", 20},        {"quiz", "trial", 10},        {"chapters", "played", 5},   {"chapters", "par", 15},
    {"chapters", "all", 25},        {"chapters", "screen_first", 5}, {"chapters", "screen_card", 10}, {"chapters", "screen_all", 25},
};
const int PLAYED_PAY = 2, PLAYED_PER_DAY = 3;
const int WEEK_ACTS = 3, WEEK_PAY = 10, WEEK_FULL_PAY = 15;

enum WareKind { WARE_TITLE, WARE_GIFT };
struct Ware {
    const char* id;
    WareKind kind;
    int price;
    const char* item;
    int coins;
};
const Ware WARES[] = {
    {"regular", WARE_TITLE, 20, nullptr, 0},
    {"critic", WARE_TITLE, 30, nullptr, 0},
    {"gonzales", WARE_TITLE, 40, nullptr, 0},
    {"troupe", WARE_TITLE, 60, nullptr, 0},
    {"door", WARE_TITLE, 100, nullptr, 0},
    {"fx_b", WARE_GIFT, 15, "ITEM_BADGE_PIKKYORO_B", 0},
    {"fx_g", WARE_GIFT, 15, "ITEM_BADGE_PIKKYORO_G", 0},
    {"fx_y", WARE_GIFT, 15, "ITEM_BADGE_PIKKYORO_Y", 0},
    {"fx_p", WARE_GIFT, 15, "ITEM_BADGE_PIKKYORO_P", 0},
    {"tutor", WARE_GIFT, 20, "ITEM_BADGE_TIMING_OSHIEERU", 0},
    {"life", WARE_GIFT, 25, "ITEM_USE_KINKYUU_KINOKO", 0},
    {"coins", WARE_GIFT, 20, nullptr, 50},
};

std::string GetGoalKey(const Goal& goal) { return std::string("office.goal.") + goal.show + "." + goal.key; }
std::string GetWareKey(const Ware& ware) { return std::string("office.ware.") + ware.id; }

std::string GetShowName(const char* id) {
    std::string label = "BOX_OFFICE_SHOW_";
    for (const char* c = id; *c != '\0'; c++) {
        label += static_cast<char>(toupper(*c));
    }
    return GetText(label);
}
std::string GetGoalText(const Goal& goal) {
    std::string label = std::string("BOX_OFFICE_GOAL_") + goal.show + "_" + goal.key;
    std::transform(label.begin(), label.end(), label.begin(), [](unsigned char c) { return static_cast<char>(toupper(c)); });
    return GetText(label);
}

/** The three shows of this week, the same for everyone. Those the player has put away aren't among them. */
std::vector<int> GetBill() {
    std::vector<int> shows;
    for (int i = FIRST_MODE; i < SHOW_COUNT; i++) {
        if (IsShown(SHOWS[i].mode)) {
            shows.push_back(i);
        }
    }
    Random random("bill " + std::to_string(GetWeek()));
    for (int i = static_cast<int>(shows.size()) - 1; i > 0; i--) {
        std::swap(shows[i], shows[random.below(i + 1)]);
    }
    if (shows.size() > static_cast<size_t>(WEEK_ACTS)) {
        shows.resize(WEEK_ACTS);
    }
    return shows;
}
/** Which of the shows have been played this week, a bit for each. */
int GetWeekPlayed() { return GetSavedNumber("office.week") == GetWeek() ? GetSavedNumber("office.week_played") : 0; }

void Pay(int tickets, const std::string& why) {
    AddNumbers({{"office.tickets", tickets}, {"office.earned", tickets}});
    if (IsShown("box_office")) {
        ShowNotice(FormatLabel("BOX_OFFICE_NOTICE", {std::to_string(tickets), why}));
    }
}

void PayRun(int show) {
    // The first runs of a day pay a little.
    const std::string day = std::to_string(GetDay()) + ":";
    const std::string key = std::string("office.runs.") + SHOWS[show].id;
    const std::string runs = GetSaved(key);
    const int count = runs.compare(0, day.size(), day) == 0 ? atoi(runs.c_str() + day.size()) : 0;
    if (count < PLAYED_PER_DAY) {
        Save(key, day + std::to_string(count + 1));
        Pay(PLAYED_PAY, GetShowName(SHOWS[show].id));
    }
    const std::vector<int> bill = GetBill();
    const int played = GetWeekPlayed();
    if (std::find(bill.begin(), bill.end(), show) == bill.end() || (played >> show & 1) != 0) {
        return;
    }
    const int now = played | 1 << show;
    SaveNumber("office.week", GetWeek());
    SaveNumber("office.week_played", now);
    const bool isFull = std::all_of(bill.begin(), bill.end(), [now](int other) { return (now >> other & 1) != 0; });
    Pay(WEEK_PAY + (isFull ? WEEK_FULL_PAY : 0), GetText(isFull ? "BOX_OFFICE_WEEK_FULL" : "BOX_OFFICE_WEEK"));
}

void Meet(const std::string& show, const std::string& key) {
    for (const Goal& goal : GOALS) {
        if (show == goal.show && key == goal.key && GetSavedNumber(GetGoalKey(goal)) == 0) {
            SaveNumber(GetGoalKey(goal), 1);
            Pay(goal.tickets, GetGoalText(goal));
        }
    }
    if (key == "played") {
        for (int i = FIRST_MODE; i < SHOW_COUNT; i++) {
            if (show == SHOWS[i].id) {
                PayRun(i);
            }
        }
    }
}
GoalFunction s_Meet(Meet);

int CountMet() {
    int count = 0;
    for (const Goal& goal : GOALS) {
        count += GetSavedNumber(GetGoalKey(goal)) != 0 ? 1 : 0;
    }
    return count;
}

// ---------------------------------------------------------------------------------------------------------------------

void Open();
void OpenShop();

std::string GetWareName(const Ware& ware) {
    if (ware.item != nullptr) {
        return GetItemName(ware.item);
    }
    if (ware.coins != 0) {
        return FormatLabel("BOX_OFFICE_COINS", {std::to_string(ware.coins)});
    }
    std::string label = std::string("BOX_OFFICE_TITLE_") + ware.id;
    std::transform(label.begin(), label.end(), label.begin(), [](unsigned char c) { return static_cast<char>(toupper(c)); });
    return GetText(label);
}

/** A gift goes into the player's file, which only comes back when the mode is over. */
void Give(const Ware& ware) {
    AfterMode([&ware] {
        bool isGiven = true;
        if (ware.item != nullptr) {
            isGiven = pouch::g_PouchData->getItem(ware.item);
        } else {
            AddCoins(ware.coins);
        }
        if (isGiven) {
            ShowNotice(FormatLabel("BOX_OFFICE_GIVEN", {GetWareName(ware)}));
        } else {
            // No room: the tickets come back.
            AddNumbers({{"office.tickets", ware.price}, {GetWareKey(ware), -1}});
            ShowNotice(GetText("BOX_OFFICE_NO_ROOM"));
        }
    });
}

void Buy(const Ware& ware) {
    const bool isOwned = GetSavedNumber(GetWareKey(ware)) != 0;
    if (isOwned && ware.kind == WARE_TITLE) {
        Save("office.title", ware.id);
        Say(FormatLabel("BOX_OFFICE_WORN", {GetWareName(ware)}), OpenShop);
        return;
    }
    if (isOwned) {
        Say(GetText("BOX_OFFICE_ONCE"), OpenShop);
        return;
    }
    if (GetSavedNumber("office.tickets") < ware.price) {
        Say(GetText("BOX_OFFICE_TOO_FEW"), OpenShop);
        return;
    }
    AddNumbers({{"office.tickets", -ware.price}, {GetWareKey(ware), 1}});
    if (ware.kind == WARE_TITLE) {
        Save("office.title", ware.id);
        Say(FormatLabel("BOX_OFFICE_WORN", {GetWareName(ware)}), OpenShop);
    } else {
        Give(ware);
        Say(GetText("BOX_OFFICE_WAITS"), OpenShop);
    }
}

void OpenShop() {
    std::vector<std::string> rows;
    for (const Ware& ware : WARES) {
        const bool isOwned = GetSavedNumber(GetWareKey(ware)) != 0;
        rows.push_back(FormatLabel(isOwned ? "BOX_OFFICE_OWNED" : "BOX_OFFICE_WARE", {GetWareName(ware), std::to_string(ware.price)}));
    }
    Ask(FormatLabel("BOX_OFFICE_SHOP", {std::to_string(GetSavedNumber("office.tickets"))}), rows, [](int row) { row < 0 ? Open() : Buy(WARES[row]); });
}

void ShowGoals(int show) {
    std::string text = GetShowName(SHOWS[show].id);
    for (const Goal& goal : GOALS) {
        if (strcmp(goal.show, SHOWS[show].id) == 0) {
            const bool isMet = GetSavedNumber(GetGoalKey(goal)) != 0;
            text += "\n" + FormatLabel(isMet ? "BOX_OFFICE_MET" : "BOX_OFFICE_AHEAD", {GetGoalText(goal), std::to_string(goal.tickets)});
        }
    }
    if (show >= FIRST_MODE) {
        text += "\n" + FormatLabel("BOX_OFFICE_RUNS", {std::to_string(PLAYED_PER_DAY), std::to_string(PLAYED_PAY)});
    }
    Say(text, Open);
}

void ChooseShow() {
    std::vector<int> shows;
    std::vector<std::string> rows;
    for (int i = 0; i < SHOW_COUNT; i++) {
        if (SHOWS[i].mode == nullptr || IsShown(SHOWS[i].mode)) {
            shows.push_back(i);
            rows.push_back(GetShowName(SHOWS[i].id));
        }
    }
    Ask(GetText("BOX_OFFICE_WHICH"), rows, [shows](int row) { row < 0 ? Open() : ShowGoals(shows[row]); });
}

void ShowBill() {
    std::string text = GetText("BOX_OFFICE_BILL");
    const int played = GetWeekPlayed();
    for (const int show : GetBill()) {
        text += "\n" + FormatLabel((played >> show & 1) != 0 ? "BOX_OFFICE_PLAYED" : "BOX_OFFICE_OPEN_SHOW", {GetShowName(SHOWS[show].id)});
    }
    Say(text + "\n" + FormatLabel("BOX_OFFICE_BILL_PAY", {std::to_string(WEEK_PAY), std::to_string(WEEK_FULL_PAY)}), Open);
}

/** The cheapest goal that is left, as the next thing to do. */
std::string GetNext() {
    const Goal* next = nullptr;
    for (const Goal& goal : GOALS) {
        if (GetSavedNumber(GetGoalKey(goal)) == 0 && (next == nullptr || goal.tickets < next->tickets)) {
            next = &goal;
        }
    }
    return next != nullptr ? FormatLabel("BOX_OFFICE_NEXT", {GetGoalText(*next)}) : GetText("BOX_OFFICE_ALL_MET");
}

void Open() {
    std::string title;
    for (const Ware& ware : WARES) {
        if (ware.kind == WARE_TITLE && GetSaved("office.title") == ware.id) {
            title = "\n" + GetWareName(ware);
        }
    }
    const int percent = CountMet() * 100 / static_cast<int>(sizeof(GOALS) / sizeof(GOALS[0]));
    const char* rankLabel = percent >= 100 ? "BOX_OFFICE_RANK_LEGEND"
                            : percent >= 75 ? "BOX_OFFICE_RANK_STAR"
                            : percent >= 50 ? "BOX_OFFICE_RANK_LEAD"
                            : percent >= 25 ? "BOX_OFFICE_RANK_SUPPORT"
                            : percent > 0   ? "BOX_OFFICE_RANK_ENSEMBLE"
                                            : "BOX_OFFICE_RANK_UNDERSTUDY";
    Ask(FormatLabel("BOX_OFFICE_STATUS", {std::to_string(GetSavedNumber("office.tickets")), std::to_string(percent)}) + "\n" +
            FormatLabel("BOX_OFFICE_RANK", {GetText(rankLabel)}) + "\n" + GetNext() + title,
        {GetText("BOX_OFFICE_ROW_BILL"), GetText("BOX_OFFICE_ROW_GOALS"), GetText("BOX_OFFICE_ROW_SHOP")}, [](int row) {
            if (row == 0) {
                ShowBill();
            } else if (row == 1) {
                ChooseShow();
            } else if (row == 2) {
                OpenShop();
            }
        });
}

/**
 * The adventure pays too, whichever file it is done on, but only when the player comes here: without that, a banner in
 * the middle of the story would speak of tickets that he has never heard of.
 */
void Start() {
    for (const auto& step : {std::make_pair("STG1_END", "ch1"), std::make_pair("STG4_END", "ch4"), std::make_pair("STG8_END", "end")}) {
        if (modes::HasReached(step.first)) {
            Meet("story", step.second);
        }
    }
    Open();
}
Mode s_Mode("box_office", Start);

}  // namespace
}  // namespace pce
