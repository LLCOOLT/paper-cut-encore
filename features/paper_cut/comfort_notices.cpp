// Paper Cut's notices in this game: where its settings are (at the first start), its tips, and a feature that became ready to
// try (port/discover.h), which "Things to try" lists. What is ready here, and when a notice may come.
#include <string.h>

#include <chrono>
#include <set>
#include <string>

#include "field_scenes.h"
#include "framework/kit.h"
#include "framework/mode.h"
#include "port/startup_stage.h"
#include "port/ask_card.h"
#include "port/discover.h"
#include "port/discover_list.h"
#include "port/labs.h"
#include "port/more_music.h"
#include "port/open_world.h"
#include "port/pm64.h"
#include "port/settings.h"
#include "port/spm.h"
#include "port/statesync.h"
#include "port/sticker_star.h"
#include "port/tips.h"
#include "port/world_now.h"
#include "pouch/pouch.h"
#include "ui/hud/items.h"
#include "ui/hud/hud.h"
#include "ui/manager.h"
#include "wld/fld/manager.h"

extern "C" void portSettingsHintFrame(void);  // core/src/aurora/settings_hint_aurora.c

void PollReady();  // comfort_ready.cpp

namespace {

using namespace pce;

/** Whether the row that the feature's "Show me" goes to is among those shown now. */
int HasRow(const PortDiscoverInfo* feature) {
    typedef std::chrono::steady_clock Clock;
    static std::set<std::string> s_Labels;
    static Clock::time_point s_Read;
    if (s_Labels.empty() || Clock::now() - s_Read > std::chrono::seconds(10)) {
        static PortSettingsPageRow s_Rows[1024];
        const char* tabs[32];
        const int tabCount = portSettingsTabOrder(tabs, 32);
        s_Labels.clear();
        for (int tab = 0; tab < tabCount; tab++) {
            const int count = portSettingsPageRows(tabs[tab], s_Rows, 1024);
            for (int row = 0; row < count; row++) {
                if (s_Rows[row].c.label != nullptr) {
                    s_Labels.insert(s_Rows[row].c.label);
                }
            }
        }
        s_Read = Clock::now();
    }
    // "Panel/Row" is a row within the panel's own.
    const std::string label(feature->label, strcspn(feature->label, "/"));
    return s_Labels.count(label) != 0;
}

features::EachFrame s_Frame([] {
    static bool s_IsStarted = false;
    if (!s_IsStarted) {
        s_IsStarted = true;
        gPortDiscoverHere = HasRow;
        portStartupStage("game: first frame");
    }
    static bool s_IsPlaying = false;
    if (!s_IsPlaying && features::IsFieldFree()) {
        s_IsPlaying = true;
        portStartupStage("game: Mario can walk");
    }
    // Not over the name of the place, which comes up there in the first room of all, or a menu's help, nor in a skip's black.
    const bool hasBanner = ui::g_Manager != nullptr && ui::g_Manager->m_Telop != nullptr && ui::g_Manager->m_Telop->m_State != ui::hud::CAPTION_STATE_HIDDEN;
    const bool isCovered = hasBanner || ui::hud::g_WinWork.openStep != ui::hud::WIN_OPEN_STEP_CLOSED || features::IsPageOpen() || field::IsSkippingScene();
    // Both count 60 frames a second, and this game has 30.
    for (int i = 0; i < 2; i++) {
        portDiscoverFrame();
        if (!isCovered) {
            portSettingsHintFrame();
        }
        portTipsFrame();
    }
});

}  // namespace

extern "C" {

// Both are pages here, which portWorldMenuUp counts.
int portWhatsNewShowing(void) { return 0; }
int portStoryRecapShowing(void) { return 0; }

// Only what the tip about paper notes and the one about four players say; whoever brings these to this game answers for
// them.
__attribute__((weak)) int portNotesReadByA(void) { return 1; }

int portDiscoverOpening(void) { return portWorldOpening(); }

int portDiscoverField(void) { return portWorldFilePlayed() && !wld::fld::g_Manager->isBattle() && !features::IsModeOn(); }

const char* portDiscoverBusy(void) {
    if (!portWorldFilePlayed()) {
        return "not in the game";
    }
    if (wld::fld::g_Manager->isBattle()) {
        return "a battle";
    }
    if (features::IsModeOn()) {
        return "a mode";
    }
    if (!portWorldFree() || portWorldMenuUp()) {
        return "a scene, a message or a menu";
    }
    return portDiscoverOthersUp() || portAskCardState() != 0 ? "another notice" : nullptr;
}

/** The features that wait for a place in the story, a partner or another game of the player's. */
void portDiscoverPollGame(void) {
    if (!portWorldFilePlayed()) {
        return;
    }
    if (strncmp(portWorldRoom(), "gor_", 4) == 0) {
        portDiscoverReadyInTown();
        if (portLabOn("mod_browser")) {
            portDiscoverReady("mod_browse");
        }
        portDiscoverReady("quick_states");
        portDiscoverReady("badge_favs");
        portDiscoverReady("clip_that");
    }
    const int BACK_FROM_GLITZVILLE = 172, LAST_CHAPTER = 382, AFTER_THE_STORY = 402;  // events of the story
    if (portStoryReached(BACK_FROM_GLITZVILLE)) {
        portDiscoverReady("after_story");
        portDiscoverReady("champ_pass");
    }
    if (portStoryReached(LAST_CHAPTER)) {
        portDiscoverReady("curtain_call");
    }
    if (portStoryReached(AFTER_THE_STORY)) {
        portDiscoverReady("directors_cut");
        portDiscoverReady("chapters2");
        portDiscoverReady("exhibition_medals");
    }
    if (portStateSyncOn()) {
        portDiscoverReady("online_rooms");
        portDiscoverReady("watch_crowd");
    }
    if (portPm64Linked()) {
        portDiscoverReady("pm64_linked");
        portDiscoverReady("pm64_save_gift");
    }
    if (portPm64Linked() || portSpmLinked()) {
        portDiscoverReady("linked_music_files");
    }
    if (portSpmLinked()) {
        portDiscoverReady("spm_linked");
    }
    if (portSsOn()) {
        portDiscoverReady("ss_linked");
    }
    if (portMoreMusicAnyFiles()) {
        portDiscoverReady("more_music");
    }
    const int* const travel = portSettingsFind("fast_travel");
    if (travel != nullptr && *travel != 0) {
        portDiscoverReady("fast_travel");
    }
    PollReady();
    int partners = 0;
    for (const auto& partner : pouch::g_PouchData->party) {
        partners += partner.joined ? 1 : 0;
    }
    if (partners >= 2) {
        portDiscoverReady("partner_wheel");
    }
}

}  // extern "C"
