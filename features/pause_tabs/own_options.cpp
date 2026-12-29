// The options that only this game has, and every mode (own_options.h).
#include "own_options.h"

#include <stdio.h>
#include <string.h>

#include <algorithm>
#include <iterator>
#include <unordered_set>
#include <vector>

#include "encore/features.h"
#include "framework/kit.h"
#include "framework/mode.h"
#include "framework/package.h"
#include "framework/ready.h"
#include "framework/settings.h"
#include "game_ui/game_ui.h"
#include "paper_cut/settings_links.h"
#include "paper_cut/settings_tab.h"
#include "port/pause_forms.h"

namespace pce {
namespace modes {
bool IsShown(const std::string& mode);  // mode_kit/kit.h
}
namespace own_options {
namespace {

using features::GetText;
using features::Option;
using features::Package;
using game_ui::ListPage;
using game_ui::ListRow;

bool IsLinked(const Option& option) {
    return std::any_of(std::begin(paper_cut::LINKS), std::end(paper_cut::LINKS), [&](const paper_cut::Link& link) { return option.key == link.option; });
}

/** The Wardrobe's page has these options. (The looks and the skins of the player's own are buttons that it does not have.) */
bool IsWardrobe(const Package& package) { return package.id.compare(0, 8, "wardrobe") == 0 && package.id != "wardrobe_looks" && package.id != "wardrobe_skins"; }

/** The Mods page has what these offer. */
bool IsOnModsPage(const Package& package) { return package.id == "mods" || package.id == "code_mods"; }

std::vector<const Option*> GetOptions(const Package& package) {
    std::vector<const Option*> options;
    for (const Option& option : package.options) {
        if (!IsLinked(option) && !IsWardrobe(package) && !IsOnModsPage(package)) {
            options.push_back(&option);
        }
    }
    return options;
}

std::u16string GetValueText(const Option& option) {
    const int value = features::GetSetting(option.key.c_str());
    switch (option.kind) {
    case Option::KIND_SWITCH: return GetText(value != 0 ? "FRAMEWORK_ON" : "FRAMEWORK_OFF");
    case Option::KIND_CHOICE:
        return value >= 0 && value < static_cast<int>(option.choices.size()) ? GetText(option.label + "_" + features::ToCapitals(option.choices[value]))
                                                                             : std::u16string();
    case Option::KIND_BUTTON: return u"\u2192";
    default: return features::ToWide(std::to_string(value));
    }
}

/** A choice of "no" and "now" is a button by another name. */
bool IsButton(const Option& option) {
    return option.kind == Option::KIND_BUTTON ||
           (option.kind == Option::KIND_CHOICE && option.choices.size() == 2 && option.choices[0] == "no" && option.choices[1] == "now");
}

/** To the next value; a number stops at its ends, the others go round. */
void Turn(const Option& option, int by) {
    const int was = features::GetSetting(option.key.c_str());
    int to = was + by * std::max(option.step, 1);
    if (option.kind == Option::KIND_NUMBER) {
        to = std::clamp(to, option.minimum, option.maximum);
    } else {
        to = to > option.maximum ? option.minimum : to < option.minimum ? option.maximum : to;
    }
    if (to != was) {
        features::SetSetting(option.key, to);
    }
}

ListRow MakeRow(const Option& option, const std::u16string& name) {
    ListRow row;
    row.name = name;
    row.value = GetValueText(option);
    row.help = GetText(option.label + "_ABOUT");
    if (IsButton(option)) {
        row.isDim = !features::IsInGame();
        row.choose = [&option] {
            // What it opens or does needs the field: the menu makes room.
            game_ui::CloseAllLists();
            pce_ClosePaperCutSettings();
            option.kind == Option::KIND_BUTTON ? features::PressButton(option.key) : static_cast<void>(features::SetSetting(option.key, 1));
        };
    } else {
        row.turn = [&option](int by) { Turn(option, by); };
        row.choose = [&option] { Turn(option, 1); };
    }
    return row;
}

void OpenPackage(const Package& package) {
    ListPage page;
    page.title = [&package] { return GetText(package.optionsTitle); };
    page.rows = [&package] {
        std::vector<ListRow> rows;
        for (const Option* option : GetOptions(package)) {
            rows.push_back(MakeRow(*option, GetText(option->label)));
        }
        return rows;
    };
    game_ui::OpenList(page);
}

/** A group's features; one with a single option is that option's row. */
void OpenGroup(const std::string& group) {
    ListPage page;
    page.title = [group] { return GetText("FRAMEWORK_GROUP_" + features::ToCapitals(group)); };
    page.rows = [group] {
        std::vector<ListRow> rows;
        for (const Package& package : features::GetPackages()) {
            const std::vector<const Option*> options = package.group == group ? GetOptions(package) : std::vector<const Option*>();
            if (options.size() == 1) {
                rows.push_back(MakeRow(*options[0], GetText(package.options.size() == 1 ? options[0]->label : package.optionsTitle)));
            } else if (!options.empty()) {
                ListRow row;
                row.name = GetText(package.optionsTitle);
                row.value = u"\u2192";
                for (const Option* option : options) {
                    row.help += (row.help.empty() ? u"" : u", ") + GetText(option->label);
                }
                row.choose = [&package] { OpenPackage(package); };
                rows.push_back(row);
            }
        }
        return rows;
    };
    game_ui::OpenList(page);
}

bool HasOptions(const char* group) {
    const std::vector<Package>& packages = features::GetPackages();
    return std::any_of(packages.begin(), packages.end(), [&](const Package& package) { return package.group == group && !GetOptions(package).empty(); });
}

const struct {
    const char* name;
    std::unordered_set<std::string> modes;  // of the last, all that no other has
} KINDS[] = {
    {"PARTY", {"versus", "showdown", "raid", "quiz_party", "tattle_cards", "pit_together", "bingo"}},
    {"BATTLES", {"boss_rush", "boss_refights", "endless_pit", "glitz_career", "battle_puzzles", "battle_maker", "dojo", "exhibition"}},
    {"RUNS", {"roguelike", "pit_1000", "paper_tower", "time_trials", "ghost_races", "field_trials", "leaderboards", "grand_tour"}},
    {"DAILY", {"box_office", "this_week"}},
    {"STORY", {}},
};

std::vector<const Package*> GetModes(size_t kind) {
    std::vector<const Package*> modes;
    for (const Package& package : features::GetPackages()) {
        // (Paper Cut's own battles begin on its pages, where one is chosen first: paper_cut/fights_battles.cpp)
        if (package.modeScript.empty() || !package.isListed || !modes::IsShown(package.id) || package.id == "paper_cut") {
            continue;
        }
        size_t at = 0;
        while (at + 1 < std::size(KINDS) && KINDS[at].modes.count(package.id) == 0) {
            at++;
        }
        if (at == kind) {
            modes.push_back(&package);
        }
    }
    return modes;
}

void OpenKind(size_t kind, const std::function<void(const std::string&)>& chosen) {
    ListPage page;
    page.title = [kind] { return GetText(std::string("PAUSE_TABS_MODE_CAT_") + KINDS[kind].name); };
    page.rows = [kind, chosen] {
        std::vector<ListRow> rows;
        for (const Package* package : GetModes(kind)) {
            ListRow row;
            row.name = GetText(package->modeTitle);
            row.help = GetText(package->modeAbout);
            row.choose = [package, chosen] {
                game_ui::CloseAllLists();
                pce_ClosePaperCutSettings();
                chosen != nullptr ? chosen(package->id) : features::RequestMode(package->id);
            };
            rows.push_back(row);
        }
        return rows;
    };
    game_ui::OpenList(page);
}

// --- Their rows on the Settings tab -----------------------------------------------------------------------------------

int GetFormRows(PortPauseRow* out, int max) {
    static const struct {
        const char *label, *note;
    } s_Rows[] = {{"Encore's own options", "What Paper Cut has no setting for: only this game has these."},
                  {"Every mode", "All modes that are shown, by their kinds. One begins as soon as the menu is closed."}};
    int count = 0;
    for (const auto& row : s_Rows) {
        if (count < max) {
            out[count] = {};
            out[count].label = row.label;
            out[count].note = row.note;
            out[count].id = count;
            count++;
        }
    }
    return count;
}
const char* ActOnForm(int id, int dir) {
    if (dir == 0) {
        id == 0 ? OpenOptions() : OpenModes();
    }
    return nullptr;
}
const PortPauseForm FORM = {"General", "Encore", GetFormRows, ActOnForm, 0};
[[maybe_unused]] const bool s_IsAdded = (portPauseAddForm(&FORM), true);

}  // namespace

void OpenOptions() {
    ListPage page;
    page.title = [] { return GetText("PAUSE_TABS_OWN_OPTIONS"); };
    page.rows = [] {
        std::vector<ListRow> rows;
        for (const char* group : features::GROUPS) {
            if (HasOptions(group)) {
                ListRow row;
                row.name = GetText("FRAMEWORK_GROUP_" + features::ToCapitals(group));
                row.value = u"\u2192";
                row.help = GetText("PAUSE_TABS_OWN_OPTIONS_ABOUT");
                row.choose = [group] { OpenGroup(group); };
                rows.push_back(row);
            }
        }
        return rows;
    };
    game_ui::OpenList(page);
}

void OpenModes(std::function<void(const std::string&)> chosen) {
    ListPage page;
    page.title = [] { return GetText("PAUSE_TABS_MODES"); };
    page.rows = [chosen] {
        std::vector<ListRow> rows;
        if (features::IsModeOn()) {
            ListRow leave;
            leave.name = GetText("PAUSE_TABS_LEAVE_MODE");
            leave.help = GetText("PAUSE_TABS_LEAVE_MODE_ABOUT");
            leave.choose = [] {
                game_ui::CloseAllLists();
                pce_ClosePaperCutSettings();
                features::LeaveMode();
            };
            rows.push_back(leave);
        }
        for (size_t kind = 0; kind < std::size(KINDS); kind++) {
            const std::vector<const Package*> modes = GetModes(kind);
            if (modes.empty()) {
                continue;
            }
            ListRow row;
            row.name = GetText(std::string("PAUSE_TABS_MODE_CAT_") + KINDS[kind].name);
            row.value = features::ToWide(std::to_string(modes.size()));
            for (const Package* package : modes) {
                row.help += (row.help.empty() ? u"" : u", ") + GetText(package->modeTitle);
            }
            row.choose = [kind, chosen] { OpenKind(kind, chosen); };
            rows.push_back(row);
        }
        return rows;
    };
    game_ui::OpenList(page);
}

}  // namespace own_options
}  // namespace pce
