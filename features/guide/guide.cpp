// Puts the guide into Rogueport's plaza. What he tells is Paper Cut's (port/pc_guide_talk.h): what became ready to try, and
// the modes that weren't played on this device.
#include <stdio.h>

#include <string>
#include <utility>
#include <vector>

#include "../framework/kit.h"
#include "../framework/mode.h"
#include "../framework/package.h"
#include "../framework/scripts.h"
#include "../mode_kit/kit.h"
#include "../paper_cut/comfort_setting.h"
#include "../paper_cut/settings_tab.h"
#include "../paper_cut/text_tags.h"
#include "../shared/shared.h"
#include "as/context.h"
#include "as/handle.h"
#include "as/manager.h"
#include "as/register.h"
#include "port/discover.h"
#include "port/labs.h"
#include "port/mode_leave.h"
#include "port/pc_guide_talk.h"
#include "port/postgame_extra.h"
#include "port/tr.h"
#include "pouch/pouch.h"
#include "wld/fld/data.h"
#include "wld/fld/manager.h"

extern "C" const char* portWorldEntranceHostOf(const char* modeId);  // features/world_entrances

namespace pce {
namespace guide {
namespace {

using features::Page;

const paper_cut::Setting s_IsOn("pc_guide");
bool s_IsAsked = false;  // the talk is over, and his list comes

std::u16string Say(const char* english) { return paper_cut::ToGameText(portPgTr(english)); }

/** What he answers, one of his pages under the other. */
void Tell(void (*fill)(char* line, int size)) {
    char line[2048] = "";
    fill(line, sizeof(line));
    const std::u16string pages = modes::MakePages(line);
    Page page;
    page.speaker = "paper_cut_guide";
    page.text = [pages] { return pages; };
    page.rows = [] { return std::vector<Page::Row>(); };
    features::OpenPage(page);
}

void TellModes(char* line, int size) {
    const int MOST = 3;
    int told = 0;
    if (!portLabOn("world_entrances")) {
        portGuideAdd(line, size, portPgTr("Turn on Modes in the world, and each mode's host will wait for you around town."));
        return;
    }
    for (int i = 0; i < portModeCount() && told < MOST; i++) {
        const PortModeInfo* const mode = portModeAt(i);
        const char* const host = portWorldEntranceHostOf(mode->id);
        if (host == nullptr || !portModeOn(mode->id) || portGuideTried(mode->label)) {
            continue;
        }
        if (told++ == 0) {
            portGuideAdd(line, size, portPgTr("Modes you haven't tried yet, and who to ask:"));
        }
        char one[200];
        snprintf(one, sizeof(one), portPgTr("%s: ask %s."), portPgTr(mode->label), portPgTr(host));
        portGuideAdd(line, size, one);
    }
    if (told == 0) {
        portGuideAdd(line, size, portPgTr("You've tried every mode that has a host so far. Impressive!"));
    }
}

void Ask() {
    Page page;
    page.speaker = "paper_cut_guide";
    static bool s_HasTalked = false;
    page.text = [isAgain = std::exchange(s_HasTalked, true)] {
        return Say(isAgain ? "Hi again! What can I tell you about?" : "Hi there! I'm Rogueport's guide to everything Paper Cut adds to the adventure. Ask me anything!");
    };
    page.rows = [] {
        return std::vector<Page::Row>{
            {Say("What's new?"), [] { Tell(portGuideWhatsNew); }},
            {Say("What's ready for me?"), [] { Tell(portGuideWhatsReady); }},
            {Say("Modes to try"), [] { Tell(TellModes); }},
            {Say("Show me Things to try"), [] {
                features::CloseAllPages();
                pce_OpenPaperCutSettings("General", "Things to try");
            }},
        };
    };
    features::OpenPage(page);
    portDiscoverUsed("pc_guide");
}

void StartAsking() {
    as::Context::current()->done();
    s_IsAsked = true;
}
as::RegisterNamespace s_Namespace("guide");
as::RegisterGlobalFunction s_StartAsking("guide", asFUNCTION(StartAsking), "void StartAsking()");

void PutThere() {
    static as::ScriptHandle s_Script;
    // The room is new when the game has loaded one since the last look.
    static bool s_IsKnown = false;
    if (!features::IsInGame() || !wld::fld::g_Manager->m_MapLoaded) {
        s_IsKnown = false;
        return;
    }
    if (s_IsKnown || features::IsModeOn() || wld::fld::g_Manager->m_SceneMap) {
        return;
    }
    s_IsKnown = true;
    // Only in Mario's own part of the story, once the prologue is over.
    if (!s_IsOn.IsOn() || !portLabOn("pc_guide") || pouch::g_PouchData->mapName != "gor_01" ||
        pouch::g_PouchData->side != pouch::SIDE_MARIO || std::string(pouch::g_PouchData->gswEvent).compare(0, 4, "STG0") == 0) {
        return;
    }
    if (s_Script.get() == nullptr) {
        s_Script = features::LoadScript("guide/guide.as");
    }
    // guide.as puts this kind there; the game takes it for granted that there is one.
    if (s_Script.get() != nullptr && wld::fld::data::FindNpcData("キノピオ") != nullptr) {
        as::g_Manager->createNamedContext("guide", s_Script, "void guide::enter()", 0, 0, as::CONTEXT_MAIN_THREAD);
        portDiscoverReady("pc_guide");
    }
}

features::EachFrame s_EachFrame([] {
    PutThere();
    portGuideTriedAdd(portModeLeaveName());
    if (s_IsAsked && features::IsFieldFree()) {
        s_IsAsked = false;
        Ask();
    }
});

}  // namespace
}  // namespace guide
}  // namespace pce

extern "C" __attribute__((weak)) const char* portPgTr(const char* english) { return portTrGame(english); }
