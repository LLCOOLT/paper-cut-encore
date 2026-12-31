// The player's own rule sets. The rules are settings of Paper Cut's: a set holds the values that differ from the
// standard ones, by the settings' own names, so codes work in the GameCube version, too. A rule that nothing here knows is
// kept in the code, but does nothing.
#include <stdio.h>
#include <stdlib.h>

#include <algorithm>
#include <map>
#include <string>
#include <vector>

#include "encore/features.h"
#include "framework/package.h"
#include "framework/settings.h"
#include "port/code_seal.h"
#include "port/remix2.h"
#include "port/settings.h"
#include "tool_kit/codes.h"
#include "tool_kit/tools.h"

namespace pce {
namespace your_challenges {
namespace {

const char FILE_NAME[] = "challenges.txt";
const char PREFIX[] = "PCRULE1:";
const int NAME_LENGTH = 48;

// Paper Cut's settings, by their names in a code.
const char* const RULES[] = {
    "difficulty",           "difficulty_enemy_hp",   "difficulty_enemy_attack",   "challenge_ohko",      "challenge_guard",
    "challenge_commands",   "challenge_no_battle_items", "challenge_no_levels",   "challenge_one_partner", "challenge_no_badges",
    "challenge_permadeath", "challenge_first_partner", "challenge_luigi",         "challenge_luigi_bp",  "remix_badge_draft",
    "hardcore_next",        "remix2_fights",         "remix_seed",
};
// Older codes name the fights by two switches.
const char RULE_REMIX[] = "remix_enemies";
const char RULE_MASTER_QUEST[] = "master_quest";
const char RULE_FIGHTS[] = "remix2_fights";

typedef std::map<std::string, int> Values;  // by a rule's name in codes; only what differs from the standard

struct Set {
    std::string name;
    Values values;
};

int GetStandard(const char* rule) {
    int standard = 0;
    portSettingsExtraDefault(rule, &standard);
    return standard;
}

/** The rules as the settings are now. */
Values ReadOptions() {
    Values values;
    for (const char* rule : RULES) {
        const int* const value = portSettingsFind(rule);
        if (value != nullptr && *value != GetStandard(rule)) {
            values[rule] = *value;
        }
    }
    return values;
}

int Get(const Values& values, const char* name, int standard) {
    const auto found = values.find(name);
    return found != values.end() ? found->second : standard;
}

/** Sets every rule: those the set doesn't name back to the standard. */
void PutInPlace(const Values& values) {
    for (const char* rule : RULES) {
        portSettingsSetKey(rule, std::to_string(Get(values, rule, GetStandard(rule))).c_str());
    }
    if (values.count(RULE_FIGHTS) == 0) {
        const int fights = Get(values, RULE_MASTER_QUEST, 0) != 0 ? PORT_RX_FIGHTS_MASTER
                           : Get(values, RULE_REMIX, 0) != 0      ? PORT_RX_FIGHTS_REMIXED
                                                                  : PORT_RX_FIGHTS_GAME;
        portSettingsSetKey(RULE_FIGHTS, std::to_string(fights).c_str());
    }
    portSettingsSave();
}

/** Whether something here knows the rule. */
bool IsKnown(const std::string& name) {
    return name == RULE_REMIX || name == RULE_MASTER_QUEST ||
           (std::any_of(std::begin(RULES), std::end(RULES), [&](const char* rule) { return name == rule; }) && portSettingsFind(name.c_str()) != nullptr);
}

/** `isShared`: with a check in front of its rules, so that one cut short is refused (port/code_seal.h); not in the list's own file. */
std::string MakeCode(const Set& set, bool isShared = false) {
    std::string rules;
    for (const auto& value : set.values) {
        rules += (rules.empty() ? "" : ";") + value.first + "=" + std::to_string(value.second);
    }
    char seal[PORT_CODE_SEAL_MAX] = "";
    if (isShared && !rules.empty()) {
        portCodeSeal("zz", rules.c_str(), seal);
    }
    return tools::MakeCode(PREFIX, set.name + "|" + seal + rules);
}

bool ReadCode(const std::string& code, Set* set) {
    std::string body;
    tools::CodeValues values;
    if (!tools::ReadCode(PREFIX, code, &body)) {
        return false;
    }
    const size_t bar = body.find('|');
    const char* const rules = bar != std::string::npos ? portCodeUnseal("zz", body.c_str() + bar + 1) : nullptr;
    if (rules == nullptr || !tools::ReadValues(rules, &values)) {
        return false;
    }
    set->name = tools::UnescapeValue(body.substr(0, std::min<size_t>(bar, NAME_LENGTH)));
    set->values.clear();
    for (const auto& value : values) {
        set->values[value.first] = atoi(value.second.c_str());
    }
    return true;
}

/** The sets of the file, read once. */
std::vector<Set>& GetSets() {
    static std::vector<Set> s_Sets;
    static bool s_IsRead = false;
    if (!s_IsRead) {
        s_IsRead = true;
        std::vector<std::string> lines;
        tools::ReadLines(FILE_NAME, &lines);
        for (const std::string& line : lines) {
            Set set;
            if (ReadCode(line, &set)) {
                s_Sets.push_back(set);
            }
        }
    }
    return s_Sets;
}

void Write() {
    std::vector<std::string> lines = {"# Your challenges: a code a line."};
    for (const Set& set : GetSets()) {
        lines.push_back(MakeCode(set));
    }
    if (!tools::WriteLines(FILE_NAME, lines)) {
        tools::Notify(tools::GetText("YOUR_CHALLENGES_NOT_WRITTEN"));
    }
}

/** "difficulty: 2" */
std::u16string Describe(const std::string& name, int value) { return features::ToWide(name + ": " + std::to_string(value)); }

/** The set's name and its first rules: the window has room for three lines. */
std::u16string Summarize(const Set& set) {
    const size_t shown = 2;
    std::u16string text = features::ToWide(set.name);
    size_t count = 0;
    for (const auto& value : set.values) {
        if (count++ < shown) {
            text += u"\n" + Describe(value.first, value.second);
        }
    }
    if (count == 0) {
        text += u"\n" + tools::GetText("YOUR_CHALLENGES_PLAIN");
    } else if (count > shown) {
        text += u", " + tools::Format(tools::GetText("YOUR_CHALLENGES_MORE"), {features::ToWide(std::to_string(count - shown))});
    }
    return text;
}

bool AskName(std::string* name) {
    std::string typed;
    if (!tools::AskText(tools::GetText("YOUR_CHALLENGES_ASK_NAME"), NAME_LENGTH, &typed)) {
        return false;
    }
    std::replace(typed.begin(), typed.end(), '|', '/');
    if (typed.empty()) {
        typed = tools::ToUtf8(tools::GetText("YOUR_CHALLENGES_MY"));
    }
    *name = typed;
    return true;
}

void OpenSet(size_t index) {
    tools::List list;
    list.text = [index] { return index < GetSets().size() ? Summarize(GetSets()[index]) : std::u16string(); };
    list.rows = [index]() -> std::vector<tools::List::Row> {
        return {
            {tools::GetText("YOUR_CHALLENGES_PUT"), [index] {
                PutInPlace(GetSets()[index].values);
                tools::Notify(tools::GetText("YOUR_CHALLENGES_PUT_DONE"));
                tools::LeaveList();
            }},
            {tools::GetText("YOUR_CHALLENGES_COPY"), [index] {
                const bool isCopied = tools::CopyText(MakeCode(GetSets()[index], true));
                tools::Notify(tools::GetText(isCopied ? "YOUR_CHALLENGES_COPIED" : "YOUR_CHALLENGES_NOT_COPIED"));
            }},
            {tools::GetText("YOUR_CHALLENGES_RENAME"), [index] {
                if (AskName(&GetSets()[index].name)) {
                    Write();
                }
            }},
            {tools::GetText("YOUR_CHALLENGES_TAKE"), [index] {
                GetSets()[index].values = ReadOptions();
                Write();
            }},
            {tools::GetText("YOUR_CHALLENGES_REMOVE"), [index] {
                GetSets().erase(GetSets().begin() + static_cast<ptrdiff_t>(index));
                Write();
                tools::LeaveList();
            }},
        };
    };
    tools::OpenList(list);
}

void AddNew() {
    Set set;
    if (AskName(&set.name)) {
        set.values = ReadOptions();
        GetSets().push_back(set);
        Write();
    }
}

void AddCode() {
    Set set;
    if (!ReadCode(tools::PasteText(), &set)) {
        tools::Notify(tools::GetText("YOUR_CHALLENGES_NO_CODE"));
        return;
    }
    if (set.name.empty()) {
        set.name = tools::ToUtf8(tools::GetText("YOUR_CHALLENGES_SHARED"));
    }
    GetSets().push_back(set);
    const auto unknown = std::count_if(set.values.begin(), set.values.end(),
                                       [](const Values::value_type& value) { return !IsKnown(value.first); });
    tools::Notify(unknown == 0 ? tools::GetText("YOUR_CHALLENGES_ADDED")
                               : tools::Format(tools::GetText("YOUR_CHALLENGES_UNKNOWN"),
                                               {features::ToWide(std::to_string(unknown))}));
    Write();
}

void Open() {
    tools::List list;
    list.text = [] { return tools::GetText("YOUR_CHALLENGES_LIST"); };
    list.rows = [] {
        std::vector<tools::List::Row> rows = {{tools::GetText("YOUR_CHALLENGES_NEW"), AddNew},
                                              {tools::GetText("YOUR_CHALLENGES_PASTE"), AddCode}};
        const Values now = ReadOptions();
        for (size_t i = 0; i < GetSets().size(); i++) {
            const Set& set = GetSets()[i];
            const std::u16string name = features::ToWide(set.name);
            rows.push_back({set.values == now ? tools::Format(tools::GetText("YOUR_CHALLENGES_IN_PLACE"), {name}) : name,
                            [i] { OpenSet(i); }});
        }
        return rows;
    };
    tools::OpenList(list);
}

void Update() {
    if (tools::TakeAction("your_challenges.open")) {
        Open();
    }
}
tools::Task s_Task(Update);

}  // namespace
}  // namespace your_challenges
}  // namespace pce
