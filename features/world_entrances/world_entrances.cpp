// Paper Cut's "Modes in the world" in this game: people on the maps who offer its modes (host_talk.h: what they ask, and how it
// begins). What they offer comes and goes with the modes' own switches, and they stay away while Paper Cut's row (world_entrances) is
// off. The town's own people who offer modes after their talk are in features/town_offers.
#include <string>
#include <vector>

#include "framework/kit.h"
#include "framework/mode.h"
#include "mode_kit/kit.h"
#include "mode_kit/story.h"
#include "port/labs.h"
#include "port/settings.h"
#include "port/statesync.h"
#include "pouch/pouch.h"
#include "wld/fld/npc/manager.h"
#include "wld/fld/npc/npc.h"
#include "world_entrances/host_talk.h"

namespace pce {
namespace {

using namespace modes;
using host_talk::Pick;

struct Host {
    const char* id;
    const char* model;  // each has a colour of his own
    const char* map;
    float x, y, z;  // as in the GameCube version (modes::ToRoom)
    const char* since;
    const char* line;  // English, as Paper Cut has it in every language
    const char* who;   // where he is, on a mode's page
    Pick picks[8];
};

const Host HOSTS[] = {
    {"plaza", "キノピオ", "gor_01", -110, 0, 300, "STG0_END",
     "We're building new sets for the stage! Want to build a room of your own, or play one somebody made?",
     "the stagehand in the plaza", {{"map_editor"}, {"levels"}, {"dungeon_master"}}},
    {"pit", "キノピオ", "tik_06", -175, 0, -150, "STG0_END",
     "Down this pipe, the Pit of 100 Trials. Looking for something deeper? Or a tour of the old floors?",
     "the Pit's attendant", {{"pit1000"}, {"rogue"}, {"paper_tower", nullptr, "STG8_END"}, {"pit_coop"}}},
    {"arena", "キノピオ", "tou_02", 250, 0, 60, "STG3_33",
     "Welcome to the Glitz Pit! Booking a fight? The career, the endless ring, the bosses, or a friend?",
     "the Glitz Pit's clerk",
     {{"career"}, {"endless_pit"}, {"boss_rush"}, {"remixed_rush"}, {"refights"}, {"versus"}, {"exhibitions", nullptr, "STG8_END"}}},
    {"door", "キノピオ", "tik_05", -200, 0, 300, "STG8_END",
     "The Door opened onto every chapter, Mario. Play one again, take a bow, or visit your trophies?",
     "the stage manager by the Thousand-Year Door", {{"chapters"}, {"screening"}, {"curtain_call"}, {"trophy_room"}, {"remix"}}},
};

/** The switch of all of them: Paper Cut's feature and its row. */
bool IsOn() {
    const int* const setting = portSettingsFind("world_entrances");
    return portLabOn("world_entrances") != 0 && (setting == nullptr || *setting != 0) && portStateSyncOn() == 0;
}

std::vector<Pick> GetPicks(const Host& host) { return host_talk::GetOn(host.picks, sizeof(host.picks) / sizeof(host.picks[0])); }

/** The stagehand, the attendant and the clerk speak only of what they offer. */
const char* GetLine(const Host& host, const std::vector<Pick>& picks) {
    const auto has = [&picks](const char* id) {
        for (const Pick& pick : picks) {
            if (pick.id == id) {
                return true;
            }
        }
        return false;
    };
    const std::string id = host.id;
    if (id == "plaza") {
        static const char* const LINES[] = {
            nullptr,
            "We're building new sets for the stage! Want to build a room of your own?",
            "We're building new sets for the stage! Want to play a room somebody made?",
            nullptr,
            "We're building new sets for the stage! Want to play the enemies' side of the story's battles, as dungeon master?",
            "We're building new sets for the stage! Build a room of your own, or run the story's battles as dungeon master?",
            "We're building new sets for the stage! Play a room somebody made, or run the story's battles as dungeon master?",
            "We're building new sets for the stage! Build a room, play somebody's, or run the story's battles as dungeon master?",
        };
        const int offered = (has("map_editor") ? 1 : 0) + (has("levels") ? 2 : 0) + (has("dungeon_master") ? 4 : 0);
        return LINES[offered] != nullptr ? LINES[offered] : host.line;
    }
    if (id == "pit" && has("pit_coop")) {
        return picks.size() == 1 ? "Down this pipe, the Pit of 100 Trials. Want to take it on together, with your friends?"
                                 : "Down this pipe, the Pit of 100 Trials, alone or with friends. Looking for something deeper? Or a tour of "
                                   "the old floors?";
    }
    if (id == "arena" && !(has("endless_pit") && has("versus"))) {
        return has("endless_pit") ? "Welcome to the Glitz Pit! Booking a fight? The career, the endless ring, or the bosses?"
               : has("versus")    ? "Welcome to the Glitz Pit! Booking a fight? The career, the bosses, or a friend?"
                                  : "Welcome to the Glitz Pit! Booking a fight? The career or the bosses?";
    }
    return host.line;
}

void Greet(const Host& host) {
    host_talk::Open(std::string("world_entrances_") + host.id, host.id, GetPicks(host),
                    [&host](const std::vector<Pick>& picks) { return GetLine(host, picks); });
}

bool IsThere(const Host& host) { return !features::IsModeOn() && modes::HasReached(host.since) && !GetPicks(host).empty(); }

void AddHosts(bool) {
    static bool s_IsDone = false;
    if (s_IsDone) {
        return;
    }
    s_IsDone = true;
    for (const Host& host : HOSTS) {
        AddPerson({std::string("world_entrances_") + host.id, host.model, host.map, host.x, host.y, host.z,
                   [&host] { return IsOn() && IsThere(host); }, [&host] { Greet(host); }});
    }
}
FrameFunction s_AddHosts(AddHosts);

/** A host leaves the room at once when the row is switched off, and is back when it is on: else that waited for the next visit. */
void HideOrShow(bool isFree) {
    if (!isFree || features::IsModeOn() || wld::fld::npc::g_Manager == nullptr) {
        return;
    }
    static std::string s_Hidden;  // the one hidden here: somebody hidden by the game isn't shown
    for (const Host& host : HOSTS) {
        const std::string name = std::string("world_entrances_") + host.id;
        wld::fld::npc::Npc* const npc = pouch::g_PouchData->mapName == host.map ? wld::fld::npc::g_Manager->find(name.c_str()) : nullptr;
        if (npc == nullptr || !npc->m_StateReady) {
            continue;
        }
        const bool isWanted = IsOn() && IsThere(host);
        if (!isWanted && npc->isVisible()) {
            npc->hide();
            s_Hidden = name;
        } else if (isWanted && !npc->isVisible() && s_Hidden == name) {
            npc->show();
            s_Hidden.clear();
        }
    }
}
FrameFunction s_HideOrShow(HideOrShow);

}  // namespace
}  // namespace pce

const char* pce_FindTownHost(const char* mode);  // features/town_offers

/** Who offers the mode, for its own page; null: nobody now. */
extern "C" const char* portWorldEntranceHostOf(const char* modeId) {
    if (modeId == nullptr || !pce::modes::IsInGame() || !pce::IsOn()) {
        return nullptr;
    }
    for (const pce::Host& host : pce::HOSTS) {
        for (const pce::host_talk::Pick& pick : host.picks) {
            if (pick.id == modeId && pce::modes::HasReached(host.since) &&
                (pick.since == nullptr || pce::modes::HasReached(pick.since))) {
                return host.who;
            }
        }
    }
    return pce_FindTownHost(modeId);
}
