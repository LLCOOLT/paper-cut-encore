// Where a run is, for the shared halves of the runs (port/runs_game.h): the leaderboard run's clock, the Pit of 100 Trials
// in co-op, which is this game's own Pit played with its second player, and the daily file. And the Pit Mover.
#include <string.h>

#include <chrono>
#include <string>

#include "encore/features.h"
#include "encore/steady.h"
#include "encore/tools.h"
#include "evt/evt_story.h"
#include "framework/kit.h"
#include "framework/mode.h"
#include "framework/package.h"
#include "framework/settings.h"
#include "hud/hud.h"
#include "mode_kit/kit.h"
#include "mode_kit/story.h"
#include "online/online.h"
#include "port/boards.h"
#include "port/haven_rivals.h"
#include "port/open_world.h"
#include "port/party.h"
#include "port/playmodes.h"
#include "port/postgame_extra.h"
#include "port/results.h"
#include "port/run_history.h"
#include "port/runs_game.h"
#include "port/save_access.h"
#include "port/settings.h"
#include "port/replay.h"
#include "port/tr.h"
#include "pouch/pouch.h"
#include "pouch/switch.h"
#include "scene/manager.h"
#include "tool_kit/tools.h"
#include "travel/travel.h"
#include "wld/fld/gmap/manager.h"
#include "wld/fld/manager.h"
#include "wld/fld/maplink/manager.h"

extern "C" int portSettingsIsOpen(void);
bool pce_IsGuestFile();  // features/online/world.cpp

namespace {

using namespace pce;

const char FLOOR[] = "GSW_JON_FLOOR";            // the game's word for the floor, counted from 0
const char DEEPEST[] = "GSW_MAP_JON_MAX_FLOOR";  // the deepest floor reached, counted from 1
const char BONETAIL[] = "GSWF_JON_ZONBABA_DEAD";
const char ROOM_ABOVE[] = "tik_06";  // where the Pit's pipes lead
const char PLAYERS[] = "second_player";  // Paper Cut's row for a second player
const int MOVER_FLOOR = 50;  // a floor of rest, where the trip ends

std::string GetRoom() { return pouch::g_PouchData->mapName; }
bool IsInRoom(const char* room) { return GetRoom() == room; }

/** A file is played and Mario is in a room of it. */
bool IsInField() { return features::IsInGame() && pouch::g_PouchData != nullptr && !hud::IsInBattle(); }

bool IsScene(const char* name) {
    const scene::Manager* const manager = scene::g_Manager;
    return manager != nullptr && manager->m_CurrentEntry != nullptr &&
           strcmp(*reinterpret_cast<const char* const*>(manager->m_CurrentEntry), name) == 0;
}

std::string s_ReturnRoom;        // where a run in the Pit began
bool s_HasTurnedPlayersOn = false;  // the option for several players was off
bool s_IsMoverAsked = false;

/** The fiftieth floor is a room of rest; the word counts from 0. */
void GoDown() {
    pouch::g_Switch->setGsw(FLOOR, MOVER_FLOOR - 1);
    travel::RequestTravel("jon_04", "dokan_2");
}

/** The day's rules aren't as they were when its file began: from now on its time is no longer the day's. */
void EndDay(int date, const char* rule, const char* whose) {
    portSaveBytePut(PORT_OPEN_FLAGS, portSaveByte(PORT_OPEN_FLAGS) | PORT_OPEN_FLAG_OTHER_DAY);
    tools::Notify(features::ToWide(portTr(portDailyOtherText())));
    printf("[daily] %08d: %s%s isn't as the day has it any more, so the file doesn't count for it\n", date, whose, rule);
    fflush(stdout);
}

/**
 * Asked once a second while a file of the day is played. Rules that the player changed himself: he is told after some seconds,
 * and only a minute later the file is marked, which can't be undone. In a friend's room the host's rules may be easier than
 * the day's: he is told while he walks about there, and a battle that he begins after that marks the file.
 */
void WatchDaysRules(int date) {
    const int MOVED_SAID = 5, MOVED_ENDS = 60;
    const int ROOM_SAID = 5, ROOM_KNOWS = 9, ROOM_AGAIN = 25;  // (another notice may have come over the first)
    static int s_Moved = 0, s_Walked = 0;
    static bool s_IsFight = false, s_IsFightKnown = false;
    const bool isFight = hud::IsInBattle(), isShared = isFight && online::IsBattleShared();
    if (features::IsModeOn() || portPitCoopActive() != 0 || pce_IsGuestFile()) {
        s_Moved = 0;
        return;  // (nothing of it is the file's)
    }
    const char* const moved = isShared ? nullptr : portDailyRuleMoved(date);
    if (moved == nullptr) {
        s_Moved = 0;
    } else if (portSettingsIsOpen() == 0 && (isFight || features::IsFieldFree())) {
        s_Moved++;
        if (s_Moved == MOVED_SAID) {
            tools::Notify(features::ToWide(portTr(portDailyMovedText())));
        } else if (s_Moved >= MOVED_ENDS) {
            s_Moved = 0;
            EndDay(date, moved, "");
            return;
        }
    }
    const char* const easier = online::IsTogether() ? portDailyRuleRoom(date, !isFight || isShared ? 1 : 0) : nullptr;
    if (!online::IsTogether() || (easier == nullptr && !isFight)) {
        s_Walked = 0;
        s_IsFight = s_IsFightKnown = false;
        return;
    }
    if (isFight) {
        s_IsFightKnown = s_IsFight ? s_IsFightKnown : s_Walked >= ROOM_KNOWS;
        s_IsFight = true;
        if (s_IsFightKnown && easier != nullptr) {
            s_Walked = 0;
            EndDay(date, easier, "a battle in a friend's room, whose ");
        }
        return;
    }
    s_IsFight = false;
    if (portSettingsIsOpen() == 0 && features::IsFieldFree() && (++s_Walked == ROOM_SAID || s_Walked == ROOM_AGAIN)) {
        tools::Notify(features::ToWide(portTr(portDailyRoomText())));
    }
}

features::EachFrame s_Frame([] {
    static bool s_IsReady = false;
    if (!s_IsReady) {
        s_IsReady = true;
        portRogueHistoryInit();
        portPit1000HistoryInit();
    }
    if (s_IsMoverAsked && features::IsFieldFree() && !features::IsModeOn()) {
        s_IsMoverAsked = false;
        if (portPitMoverReady()) {
            GoDown();
        }
    }
    portPitCoopFrame();
    static bool s_WasFree = false;
    const bool isFree = features::IsFieldFree();
    if (isFree && !s_WasFree) {
        portPitCoopAutosave();  // (a floor that is reached counts from then on, however the program ends)
    }
    s_WasFree = isFree;
    portBoardRunFrame();
    portDailyFrame();
    static unsigned long long s_Second = 0;
    if (portRunClock() - s_Second >= 1000) {
        s_Second = portRunClock();
        const int date = portReplayPlaying() == 0 ? portDailyFileDate() : 0;
        if (date != 0 && portDailyDoneFrames() == 0) {  // (once it is done, what it is played with is the player's own)
            WatchDaysRules(date);
        }
    }
});

}  // namespace

extern "C" {

void portRunPlace(PortRunPlace* out) {
    *out = PortRunPlace();
    out->frames = 2;  // (thirty steps a second)
    if (pouch::g_PouchData == nullptr || pouch::g_Switch == nullptr) {
        return;  // (PORT_RUN_AT_NONE)
    }
    // The title has no field any more, and a run has to end there.
    out->at = IsScene("F_GameOver") ? PORT_RUN_AT_OVER
              : IsScene("B_Title")  ? PORT_RUN_AT_TITLE
              : IsInField()         ? PORT_RUN_AT_FIELD
                                    : PORT_RUN_AT_ELSE;
    const wld::fld::maplink::Manager* const links =
        wld::fld::g_Manager != nullptr ? wld::fld::g_Manager->m_MaplinkManager : nullptr;
    out->changing = links == nullptr || links->m_Step != wld::fld::maplink::Manager::STEP_FIELD;
    out->inBattle = hud::IsInBattle();
    out->inPit = GetRoom().compare(0, 4, "jon_") == 0;
    out->pitFloor = pouch::g_Switch->getGsw(FLOOR);
    out->pitBeaten = pouch::g_Switch->getGswf(BONETAIL) ? 1 : 0;
}

int portRunMarioFree(void) { return features::IsFieldFree() ? 1 : 0; }

unsigned long long portRunClock(void) {
    using namespace std::chrono;
    return static_cast<unsigned long long>(pce_GetSteadyMilliseconds(duration_cast<milliseconds>(steady_clock::now().time_since_epoch()).count()));
}

// ---------------------------------------------------------------------------------------------------------------------
// The Pit in co-op
// ---------------------------------------------------------------------------------------------------------------------

int portPitCoopGameUnlocked(void) {
    return IsInField() && (pouch::g_Switch->getGsw(DEEPEST) > 0 || modes::HasReached(PORT_HAVEN_AFTER_CH2)) ? 1 : 0;
}

const char* portPitCoopGameRefusal(void) {
    if (features::IsModeOn()) {
        return "Another mode is running: finish it first.";
    }
    return travel::CanLeave() ? nullptr : "Not available here.";
}

int portPitCoopGameReady(void) { return features::IsFieldFree() && !features::IsPageOpen() ? 1 : 0; }

void portPitCoopGameFrame(void) {}  // (Paper Cut's own tests)

void portPitCoopGameBegin(int online) {
    s_ReturnRoom = GetRoom();
    // The second player joins with a controller's button here, so all there is to turn on is that they may.
    int* const players = portSettingsFind(PLAYERS);
    if (!online && players != nullptr && *players == 0) {
        *players = 1;
        s_HasTurnedPlayersOn = true;
    }
    if (online && !pce::online::GetRoom().isHost()) {
        return;  // (a guest goes where the host goes)
    }
    pouch::g_Switch->setGsw(FLOOR, 0);
    travel::RequestTravel("jon_00", "dokan_2");
}

void portPitCoopGameResults(int floor, unsigned long long ms, int bottom, int lost, int online) {
    // "New run" of the page.
    static const auto choose = [](unsigned action) {
        const char* why = nullptr;
        if (action != PORT_RESULTS_RETRY) {
            return 0;
        }
        portPitCoopStart(&why);
        return 1;
    };
    portResultsBegin("pit_coop", "Pit of 100 Trials in co-op",
                     bottom != 0 ? PORT_RESULTS_WON : lost != 0 ? PORT_RESULTS_LOST : PORT_RESULTS_LEFT, 0);
    portResultsSubtitleInts("Floor %d", floor, 0);
    portResultsTime(ms, bottom != 0 ? PORT_RESULTS_AUTO : 0);
    portResultsStatInt("Deepest floor", floor, PORT_RESULTS_HIGHER);
    portResultsActions((online != 0 ? 0u : PORT_RESULTS_RETRY) | PORT_RESULTS_MODES | PORT_RESULTS_LEAVE, choose);
    portResultsRetryLabel("New run");
    portResultsShow(PORT_RESULTS_IN_FIELD);
}

void portPitCoopGameEnd(int goHome) {
    if (s_HasTurnedPlayersOn) {
        s_HasTurnedPlayersOn = false;
        *portSettingsFind(PLAYERS) = 0;
    }
    const bool isGuest = pce::online::IsWorldShared() && !pce::online::GetRoom().isHost();
    if (!goHome || isGuest || !IsInField() || GetRoom().compare(0, 3, "tik") == 0 || GetRoom().compare(0, 3, "gor") == 0) {
        return;
    }
    const auto& rooms = travel::GetRooms();
    const auto room = rooms.find(s_ReturnRoom);
    if (room != rooms.end() && !room->second.entrance.empty()) {
        travel::RequestTravel(room->first, room->second.entrance);
    } else {
        travel::RequestTravel("gor_01", "s_bero");  // Rogueport's square, above the Pit
    }
}

// ---------------------------------------------------------------------------------------------------------------------
// The daily file
// ---------------------------------------------------------------------------------------------------------------------

int portDailyGameFile(int* same, int* logic) {
    *same = *logic = 0;
    const int date = features::IsInGame() && !pce_IsGuestFile() && portOpenOn() != 0 ? portDailySeedDate(portOpenFileSeed()) : 0;
    if (date != 0) {
        char seed[PORT_OPEN_SEED_MAX];
        PortOpenRules rules;
        unsigned pools = 0;
        int goal = 0;
        portOpenStampRead(seed, sizeof(seed), &pools, &goal, logic);
        portOpenRulesRead(&rules);
        *same = (portSaveByte(PORT_OPEN_FLAGS) & PORT_OPEN_FLAG_OTHER_DAY) == 0 && portDailyStampIs(date, pools, goal, &rules) != 0 ? 1 : 0;
    }
    return date;
}

int portDailyGameCounts(void) { return features::IsInGame() || IsScene("F_GameOver") ? 1 : 0; }

int portDailyGameStars(void) {
    int count = 0;
    for (const char* star : {"ITEM_KEY_DIAMOND_STAR", "ITEM_KEY_EMERALDSTAR", "ITEM_KEY_GOLD_STAR", "ITEM_KEY_RUBYSTAR",
                             "ITEM_KEY_SAPPHIRESTAR", "ITEM_KEY_GARNETSTAR", "ITEM_KEY_CRYSTAL_STAR"}) {
        count += pouch::g_PouchData != nullptr && pouch::g_PouchData->checkItem(star) ? 1 : 0;
    }
    return count;
}

// ---------------------------------------------------------------------------------------------------------------------
// The Pit Mover: from the Pit's entrance to its 50th floor, once the Pit is cleared (port/postgame_extra.h)
// ---------------------------------------------------------------------------------------------------------------------

// (this game has a Mover of its own by the Pit's pipe, who takes coins: a second one, free, isn't shown)
int portPitMoverReady(void) {
    return IsInField() && !features::IsModeOn() && IsInRoom(ROOM_ABOVE) && pouch::g_Switch->getGswf(BONETAIL) ? 1 : 0;
}

int portPitMoverGo(const char** why) {
    if (!IsInField()) {
        *why = "Use it in the field, with a file loaded.";
    } else if (!pouch::g_Switch->getGswf(BONETAIL)) {
        *why = "The Pit Mover runs once the Pit has been cleared.";
    } else if (!IsInRoom(ROOM_ABOVE)) {
        *why = "Stand by the Pit's entrance, under Rogueport.";
    } else if (online::IsTogether() || !pce_IsReplayOff()) {
        *why = "Not online or in a replay.";
    } else if (features::IsModeOn()) {
        *why = "Another mode is running: finish it first.";
    } else {
        s_IsMoverAsked = true;
        return 1;
    }
    return 0;
}

// This game has Whacka in the Pit by itself.
int portPitWhackaBeaten(void) { return pouch::g_PouchData != nullptr && pouch::g_Switch->getGswf("GSWF_JON_KOBURON_KILLED") ? 1 : 0; }

}  // extern "C"
