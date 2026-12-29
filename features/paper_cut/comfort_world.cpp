// Where the story is now, for what Paper Cut does at a place or after some play (port/world_now.h): the check-in after the
// first hour, the settings that go with a place, and a changed look tried for a few seconds.
#include "port/world_now.h"

#include <string.h>

#include "framework/kit.h"
#include "pcc/story_events.h"
#include "port/ask_card.h"
#include "port/settings.h"
#include "pouch/pouch.h"
#include "story_events/story_events.h"
#include "wld/fld/manager.h"
#include "wld/fld/player/player.h"

extern "C" int portSettingsPageIsOpen(void);  // core/settings/settings_ui.cpp

namespace {

using namespace pce;

/** The place of an event in the story, -1 for one that isn't of the story. */
int FindEvent(const char* name) {
    for (const pcc::story::StoryEvent& event : pcc::story::STORY_EVENTS) {
        if (strcmp(event.name, name) == 0) {
            return event.number;
        }
    }
    return -1;
}

/** The rooms of the story's bosses, and the last event before each is beaten. */
const struct {
    const char* room;
    const char* event;
} BOSSES[] = {
    {"tik_02", "STG0_19"}, {"hei_10", "STG1_06_01"}, {"gon_11", "STG1_16"},   {"win_00", "STG2_07"},
    {"mri_20", "STG2_22"}, {"jin_04", "STG4_15"},    {"muj_12", "STG5_33"},   {"rsh_06_a", "STG6_48"},
    {"aji_00", "STG7_20"}, {"las_26", "STG8_04"},    {"las_28", "STG8_15"},   {"las_29", "STG8_16"},
};

bool IsMenuOpen() {
    const wld::fld::StateManager* const states = features::IsInGame() ? wld::fld::g_Manager->m_StateManager : nullptr;
    return states != nullptr && states->m_Current != nullptr && states->m_Current->m_Id == wld::fld::STATE_MENU;
}

features::EachFrame s_Frame([] {
    // Both count 60 frames a second, and this game has 30.
    for (int i = 0; i < 2; i++) {
        portCheckinFrame();
        portTryChangesFrame();
    }
});

}  // namespace

extern "C" {

int portWorldFilePlayed(void) { return features::IsInGame() && pouch::g_PouchData != nullptr; }

int portWorldPlaying(void) { return portWorldFilePlayed(); }

// The opening is a scene of its own here, before any file.
int portWorldOpening(void) { return 0; }

int portWorldAt(int place) {
    if (place == PORT_WORLD_FILES || !portWorldFilePlayed()) {
        return 0;  // the title screen's files have no tips here
    }
    const bool isBattle = wld::fld::g_Manager->isBattle();
    return place == PORT_WORLD_BATTLE ? isBattle : !isBattle && !wld::fld::g_Manager->m_SceneMap && !portWorldMenuUp();
}

// The game lets a partner's advice and some talks go on with Mario counted as free; to Paper Cut he isn't.
int portWorldFree(void) {
    const u32 TALKS = wld::fld::player::EVENT_TALK | wld::fld::player::EVENT_PARTY_COMMAND;
    return features::IsFieldFree() && (features::GetPlayer()->m_Flags->event & TALKS) == 0;
}

int portWorldMenuUp(void) { return features::IsPageOpen() || portSettingsPageIsOpen() || IsMenuOpen(); }

const char* portWorldRoom(void) { return portWorldFilePlayed() ? &pouch::g_PouchData->mapName[0] : ""; }

int portWorldHero(void) { return portWorldFilePlayed() ? pouch::g_PouchData->side : -1; }

int portWorldBossNear(void) {
    if (portWorldHero() != pouch::SIDE_MARIO) {
        return 0;
    }
    const char* const room = portWorldRoom();
    for (const auto& boss : BOSSES) {
        if (strcmp(room, boss.room) == 0) {
            const int now = story_events::GetHere();
            return now >= 0 && now <= FindEvent(boss.event);
        }
    }
    return 0;
}

}  // extern "C"
