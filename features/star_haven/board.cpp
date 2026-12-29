// The keeper of the old fights in Star Haven, where the GameCube game has a signboard (port/src/aurora/pm64_board_aurora.c):
// Paper Mario 64's bosses, each on his own and with the loadout one likes, and then back to him. He also knows which of the
// rivals from the other games comes next.
#include <stdio.h>

#include <string>
#include <vector>

#include "framework/kit.h"
#include "framework/mode.h"
#include "haven.h"
#include "mode_kit/kit.h"
#include "pages/pages.h"
#include "paper_cut/linked_boss.h"
#include "paper_cut/linked_fights.h"
#include "paper_cut/linked_joining.h"
#include "paper_cut/linked_members.h"
#include "port/haven_rivals.h"
#include "port/modes.h"
#include "port/pm64.h"
#include "port/pm64_foes.h"
#include "port/spm_bosses.h"
#include "port/ss_bosses.h"
#include "port/tr.h"
#include "room_files.h"
#include "shared/shared.h"
#include "story_extras/people.h"

namespace pce {
namespace star_haven {
namespace {

int s_Fight = -1, s_Loadout = 0, s_IsEarly = 0;  // asked for; it begins once the talk is over

std::u16string Say(const std::string& english) { return modes::MakePages(portTr(english.c_str())); }

/** The values put in by hand, in the order of their "%s": a translation is no format. */
std::string Fill(std::string text, const std::string& first, const std::string& second) {
    size_t at = 0;
    for (const std::string& value : {first, second}) {
        at = text.find("%s", at);
        if (at == std::string::npos) {
            break;
        }
        text.replace(at, 2, value);
        at += value.size();
    }
    return text;
}

void Begin(int fight, int loadout, bool isEarly) {
    pages::CloseAll();
    s_Fight = fight;
    s_Loadout = loadout;
    s_IsEarly = isEarly;
}

pages::Row GetNo() {
    return {Say("Never mind"), [] { pages::CloseAll(); }};
}

/** The partners who join once he is beaten; empty: none. */
std::u16string GetBrought(int fight) {
    int members[2];
    const int count = linked::GetHeld(fight, members);
    if (count == 0) {
        return u"";
    }
    const std::string who = count > 1 ? Fill(portTr("%s and %s"), linked::GetName(members[0]), linked::GetName(members[1])) : linked::GetName(members[0]);
    return modes::MakePages(Fill(portTr("brings %s"), who, ""));
}

void AskLoadout(int fight, bool isEarly) {
    pages::Page page;
    page.text = [fight] {
        const std::u16string brings = GetBrought(fight);
        return (brings.empty() ? u"" : modes::MakePages(linked::fights::GetName(fight)) + u" (" + brings + u")\n") + Say("How will you fight?<o>");
    };
    page.rows = [fight, isEarly] {
        std::vector<pages::Row> rows;
        const char* const LOADOUTS[] = {"As you are", "Mid-game loadout", "Late game loadout"};
        for (int i = 0; i < 3; i++) {
            rows.push_back({Say(LOADOUTS[i]), [fight, i, isEarly] { Begin(fight, i, isEarly); }});
        }
        rows.push_back(GetNo());
        return rows;
    };
    pages::Open(page);
}

void AskVersion(int fight) {
    pages::Page page;
    page.text = [] { return Say("Which of his fights?<o>"); };
    page.rows = [fight] {
        return std::vector<pages::Row>{{Say("His last fight"), [fight] { AskLoadout(fight, false); }},
                                       {Say("His first fight"), [fight] { AskLoadout(fight, true); }},
                                       GetNo()};
    };
    pages::Open(page);
}

/** Who of the rivals comes next, and after which chapter; empty: there are none in this game. */
std::u16string GetRivals() {
    int chapters[2] = {};
    const char* names[2] = {portSpmBossesHaven() ? portSpmBossNext(&chapters[0]) : nullptr, portSsBossesHaven() ? portSsBossNext(&chapters[1]) : nullptr};
    if (!portSpmBossesHaven() && !portSsBossesHaven()) {
        return u"";
    }
    if (names[0] == nullptr && names[1] == nullptr) {
        return Say("Every rival has come. Talk to one to fight!<k>");
    }
    const int first = names[0] != nullptr && (names[1] == nullptr || chapters[0] <= chapters[1]) ? 0 : 1;
    std::string who = portTr(names[first]);
    if (names[1 - first] != nullptr && chapters[0] == chapters[1]) {
        who = Fill(portTr("%s and %s"), who, portTr(names[1 - first]));
    }
    std::string text = portTr("Coming next, after chapter %d: %s.<k>");
    if (const size_t at = text.find("%d"); at != std::string::npos) {
        text.replace(at, 2, std::to_string(chapters[first]));
    }
    return modes::MakePages(Fill(text, who, ""));
}

void Open() {
    const std::u16string rivals = GetRivals();
    if (!linked::HasPm64Bosses()) {
        pages::OpenText(rivals);
        return;
    }
    pages::Page page;
    page.text = [rivals] { return (rivals.empty() ? u"" : rivals + u"\n\n") + Say("PAPER MARIO 64'S BOSSES\nEach one on its own, then back here. Who will you fight?<o>"); };
    page.rows = [] {
        std::vector<pages::Row> rows;
        for (int i = 0; i < PM64_BOSS_FIGHTS; i++) {
            const int fight = portPm64FightAt(i);
            std::u16string name = modes::MakePages(linked::fights::GetName(fight));
            if (const std::u16string brings = GetBrought(fight); !brings.empty()) {
                // (a row has no room for more; the next page says it in any case)
                const size_t ROOM_FOR_LETTERS = 26;
                name += name.size() + brings.size() + 3 <= ROOM_FOR_LETTERS ? u" (" + brings + u")" : u"";
            } else if (linked::IsPm64BossBeaten(fight)) {
                name += u" (" + Say("beaten") + u")";
            }
            rows.push_back({name, [fight] { portPm64FightHasEarly(fight) != 0 ? AskVersion(fight) : AskLoadout(fight, false); }});
        }
        rows.push_back(GetNo());
        return rows;
    };
    pages::Open(page);
}

const people::Register s_Keeper({"star_haven_board", "キノピオ", ROOM, -18.5f, 0.0f, -5.0f, 90.0f, [] { return IsOpen() && (linked::HasPm64Bosses() || portSpmBossesHaven() || portSsBossesHaven()); }, Open});

features::EachFrame s_Frame([] {
    if (s_Fight < 0 || !features::IsInGame() || !features::IsFieldFree() || features::IsModeOn()) {
        return;
    }
    const char* why = nullptr;
    if (portModePm64FightAs(s_Fight, s_Loadout, s_IsEarly, &why) == 0) {
        shared::ShowNotice(Say(why != nullptr ? why : "Not now."));
    }
    s_Fight = -1;
});

}  // namespace
}  // namespace star_haven
}  // namespace pce
