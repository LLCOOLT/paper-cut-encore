// What changes with the date, by UTC and thus for everyone at the same moment: the boss of the week, and a bingo card and a
// quiz for each day.
#include <algorithm>

#include "../framework/mode.h"
#include "../mode_kit/kit.h"
#include "pouch/pouch.h"

namespace pce {
namespace {

using namespace modes;

struct Boss {
    const char* battle;
    const char* kind;
};
const Boss BOSSES[] = {
    {"gon_11_01_off_1", "GONBABA"}, {"mri_mb", "MAGNUM_BATTENDER"}, {"tou_boss", "MACHO_GANCE"},          {"muj_cortez", "CORTEZ"},
    {"rsh_06_01_off_1", "MOAMOA"},  {"las_bunbaba", "BUNBABA"},     {"aji_mbmkII", "MAGNUM_BATTENDER_MKII"},
};
const Boss& GetBoss() { return BOSSES[GetWeek() % (sizeof(BOSSES) / sizeof(BOSSES[0]))]; }

/** What the best of the week, "turns", belongs to. */
int GetBest() { return GetSavedNumber("week.number") == GetWeek() ? GetSavedNumber("week.turns") : 0; }

/** A day on which the player has started something here. */
void CountDay() {
    const int day = GetDay(), last = GetSavedNumber("week.last_day");
    if (day == last) {
        return;
    }
    const int streak = day == last + 1 ? GetSavedNumber("week.streak") + 1 : 1;
    SaveNumber("week.last_day", day);
    SaveNumber("week.streak", streak);
    SaveNumber("week.streak_best", std::max(streak, GetSavedNumber("week.streak_best")));
}

void Open();

void FightBoss() {
    CountDay();
    pouch::PouchData* pouch = pouch::g_PouchData;
    pouch->hp = pouch->maxHp;
    pouch->fp = pouch->maxFp;
    pouch->ap = pouch->maxAp;
    for (pouch::PouchParty& partner : pouch->party) {
        partner.hp = partner.maxHp;
    }
    Fight(GetBoss().battle, [](bool isWon) {
        const int turns = GetLastBattle().turns;
        if (!isWon) {
            Say(GetText("THIS_WEEK_LOST"));
            return;
        }
        const int best = GetBest();
        std::string text = FormatLabel("THIS_WEEK_WON", {GetEnemyName(GetBoss().kind), std::to_string(turns)});
        if (best == 0 || turns < best) {
            SaveNumber("week.number", GetWeek());
            SaveNumber("week.turns", turns);
            text += "\n" + GetText("THIS_WEEK_NEW_BEST");
        }
        Say(text);
    });
}

void Open() {
    const int today = GetDay(), last = GetSavedNumber("week.last_day");
    const int streak = last >= today - 1 ? GetSavedNumber("week.streak") : 0;
    const int best = GetBest();
    std::string text = FormatLabel("THIS_WEEK_STATUS", {GetDate(), GetEnemyName(GetBoss().kind)});
    text += "\n" + (best != 0 ? FormatLabel("THIS_WEEK_BEST", {std::to_string(best)}) : GetText("THIS_WEEK_NO_BEST"));
    text += "\n" + FormatLabel("THIS_WEEK_STREAK", {std::to_string(streak), std::to_string(GetSavedNumber("week.streak_best"))});
    std::vector<std::string> rows = {GetText("THIS_WEEK_FIGHT")};
    std::vector<std::string> modes = {""};
    if (IsShown("bingo")) {
        rows.push_back(FormatLabel("THIS_WEEK_BINGO", {GetSaved("bingo.code") == GetDate() ? GetText("THIS_WEEK_BINGO_ON") : ""}));
        modes.push_back("bingo");
    }
    if (IsShown("quiz_party")) {
        const std::string result = GetSaved("quiz.day_result");
        const std::string day = std::to_string(today) + ":";
        const bool isPlayed = result.compare(0, day.size(), day) == 0;
        rows.push_back(FormatLabel("THIS_WEEK_QUIZ", {isPlayed ? FormatLabel("THIS_WEEK_QUIZ_BEST", {result.substr(day.size())}) : ""}));
        modes.push_back("quiz_party");
    }
    if (IsShown("paper_tower")) {
        rows.push_back(GetText("THIS_WEEK_TOWER"));
        modes.push_back("paper_tower");
    }
    if (IsShown("pit_1000")) {
        rows.push_back(GetText("THIS_WEEK_PIT"));
        modes.push_back("pit_1000");
    }
    if (IsShown("box_office")) {
        rows.push_back(GetText("THIS_WEEK_BILL"));
        modes.push_back("box_office");
    }
    Ask(text, rows, [modes](int row) {
        if (row == 0) {
            FightBoss();
        } else if (row > 0) {
            CountDay();
            // The other mode begins when this one has left, and sees what it is wanted for.
            SetScriptValue("mode.today", modes[row] == "box_office" ? "" : modes[row]);
            features::RequestMode(modes[row]);
        }
    });
}
Mode s_Mode("this_week", Open);

}  // namespace
}  // namespace pce
