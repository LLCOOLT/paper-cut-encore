// Two pages of the adventure book: the plaques by their groups, and this week's challenges. Both show what Paper Cut's own code
// knows (port/practice.h, port/progress_hub.h) in the game's lists.
#include <algorithm>
#include <utility>

#include "book.h"
#include "framework/package.h"
#include "game_ui/game_ui.h"
#include "port/pause_forms.h"
#include "port/practice.h"
#include "port/progress_hub.h"
#include "port/tr.h"

namespace pce {
namespace adventure_book {
namespace {

std::u16string Translate(const char* english) { return english != nullptr ? features::ToWide(portTrGame(english)) : std::u16string(); }

// ---- Plaques ----

// Before the groups of the plaques themselves (0 and up).
enum { GROUP_NEAR = -2, GROUP_ALL = -1 };
const size_t NEAR_MOST = 5;

/** How near a plaque is, 0 to 1; -1: it is earned, secret, or can't say. */
float GetNearness(int plaque) {
    if (portAchievementEarned(plaque) != nullptr || portAchievementSecret(plaque) != 0 || portAchievementHidden(plaque) != 0) {
        return -1.0f;
    }
    int goal = 0;
    const int count = portAchievementProgress(plaque, &goal);
    return goal > 0 && count > 0 ? std::min(static_cast<float>(count) / static_cast<float>(goal), 1.0f) : -1.0f;
}

std::vector<int> GetPlaques(int group) {
    std::vector<int> plaques;
    if (group == GROUP_NEAR) {
        std::vector<std::pair<float, int>> near;
        for (int i = 0; i < portAchievementCount(); i++) {
            const float nearness = GetNearness(i);
            if (nearness >= 0.0f) {
                near.push_back({-nearness, i});
            }
        }
        std::sort(near.begin(), near.end());
        for (size_t i = 0; i < near.size() && i < NEAR_MOST; i++) {
            plaques.push_back(near[i].second);
        }
        return plaques;
    }
    for (int i = 0; i < portAchievementCount(); i++) {
        if (portAchievementHidden(i) == 0 && (group == GROUP_ALL || portAchievementCategory(i) == group)) {
            plaques.push_back(i);
        }
    }
    return plaques;
}

std::u16string GetGroupName(int group) {
    return Translate(group == GROUP_NEAR ? "Almost there" : group == GROUP_ALL ? "All" : portAchievementCategoryName(group));
}

std::u16string MakeCountText(int count, int all) { return features::ToWide(std::to_string(count) + " / " + std::to_string(all)); }

game_ui::ListRow MakePlaqueRow(int plaque) {
    const char* const date = portAchievementEarned(plaque);
    if (date == nullptr && portAchievementSecret(plaque) != 0) {
        return {u"???", u"", Translate("This one's a secret. Even I don't know it yet!")};
    }
    int goal = 0;
    const int count = portAchievementProgress(plaque, &goal);
    game_ui::ListRow row = {Translate(portAchievementName(plaque)), date != nullptr ? features::ToWide(date) : goal > 1 ? MakeCountText(std::min(count, goal), goal) : u"",
                            Translate(portAchievementNote(plaque))};
    row.isChecked = date != nullptr;
    return row;
}

void OpenGroup(int group) {
    game_ui::ListPage page;
    page.title = [group] { return GetGroupName(group); };
    // They don't change while the book is open.
    std::vector<game_ui::ListRow> rows;
    for (const int plaque : GetPlaques(group)) {
        rows.push_back(MakePlaqueRow(plaque));
    }
    page.rows = [rows] { return rows; };
    game_ui::OpenList(page);
}

// ---- This week ----

std::vector<PortPauseRow> GetWeek() {
    std::vector<PortPauseRow> rows(16);
    rows.resize(static_cast<size_t>(portThisWeekRows(rows.data(), static_cast<int>(rows.size()))));
    return rows;
}

/** A challenge: what it is, the best result and its board's first places, with the start as the only thing to choose. */
void OpenChallenge(const PortPauseRow& challenge) {
    char lines[10][PORT_PAUSE_LINE];
    const int count = portThisWeekDetail(challenge.id, lines, 10);
    std::vector<game_ui::ListRow> rows;
    const int id = challenge.id;
    rows.push_back({Translate("Play"), u"", Translate(challenge.note), [id] {
                        const char* const said = portThisWeekAct(id);
                        game_ui::CloseAllLists();
                        if (said != nullptr) {
                            ShowText(portTrGame(said));
                        }
                    }});
    for (int i = 0; i < count; i++) {
        rows.push_back({features::ToWide(lines[i])});
    }
    game_ui::ListPage page;
    const std::u16string name = challenge.label != nullptr ? Translate(challenge.label) : features::ToWide(challenge.text);
    page.title = [name] { return name; };
    page.rows = [rows] { return rows; };
    game_ui::OpenList(page);
}

std::vector<game_ui::ListRow> MakeWeekRows() {
    std::vector<game_ui::ListRow> rows;
    for (const PortPauseRow& challenge : GetWeek()) {
        game_ui::ListRow row = {challenge.label != nullptr ? Translate(challenge.label) : features::ToWide(challenge.text),
                                challenge.valueTr != nullptr ? Translate(challenge.valueTr) : features::ToWide(challenge.value),
                                Translate(challenge.note)};
        if ((challenge.flags & PORT_PAUSE_ROW_HEADING) == 0) {
            row.isDim = (challenge.flags & PORT_PAUSE_ROW_DIM) != 0;
            row.choose = [challenge] { OpenChallenge(challenge); };
        }
        rows.push_back(row);
    }
    return rows;
}

}  // namespace

std::u16string GetPlaqueCount() {
    int earned = 0;
    const std::vector<int> plaques = GetPlaques(GROUP_ALL);
    for (const int plaque : plaques) {
        earned += portAchievementEarned(plaque) != nullptr;
    }
    return MakeCountText(earned, static_cast<int>(plaques.size()));
}

void OpenPlaques() {
    std::vector<game_ui::ListRow> rows;
    for (int group = GROUP_NEAR; group < portAchievementCategoryCount(); group++) {
        const std::vector<int> plaques = GetPlaques(group);
        if (plaques.empty() && group != GROUP_NEAR) {
            continue;
        }
        const int earned = static_cast<int>(std::count_if(plaques.begin(), plaques.end(), [](int plaque) { return portAchievementEarned(plaque) != nullptr; }));
        game_ui::ListRow row = {GetGroupName(group), group == GROUP_NEAR ? features::ToWide(std::to_string(plaques.size())) : MakeCountText(earned, static_cast<int>(plaques.size())),
                                u"", [group] { OpenGroup(group); }};
        if (group == GROUP_NEAR) {
            row.isDim = plaques.empty();
            row.help = Translate(plaques.empty() ? "Nothing close yet. Let's go explore!" : "So close! A little more of any of these and they're yours.");
        }
        rows.push_back(row);
    }
    game_ui::ListPage page;
    page.title = [] { return Translate("Plaques"); };
    page.rows = [rows] { return rows; };
    game_ui::OpenList(page);
}

bool HasWeek() { return !GetWeek().empty(); }

void OpenWeek() {
    game_ui::ListPage page;
    page.title = [] { return Translate("This week"); };
    const std::vector<game_ui::ListRow> rows = MakeWeekRows();
    page.rows = [rows] { return rows; };
    game_ui::OpenList(page);
}

}  // namespace adventure_book
}  // namespace pce
