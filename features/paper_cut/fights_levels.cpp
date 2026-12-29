// The player's own levels played (extern/paper_cut/include/port/levels.h): the file held while one is made or played, the
// goals, the clock and the results. Paper Cut's editor makes them and world_map_editor.cpp puts their things into the rooms.
//
// The hold is a state of the game (save_states/state.h) taken as it begins and put back at its end. In between the game is
// told that it plays no save file, so that a level never gets into the player's.
#include <SDL3/SDL_filesystem.h>
#include <math.h>
#include <stdio.h>
#include <string.h>

#include <algorithm>
#include <mutex>
#include <string>

#include "framework/kit.h"
#include "framework/mode.h"
#include "hud/hud.h"
#include "kit_window.h"
#include "mode_kit/kit.h"
#include "pcc/story_events.h"
#include "port/file_pc.h"
#include "port/file_write.h"
#include "port/levels.h"
#include "port/modes.h"
#include "port/replay.h"
#include "port/statesync.h"
#include "port/map_edits.h"
#include "port/mode_hud.h"
#include "port/mode_lending.h"
#include "port/playbill.h"
#include "port/pou.h"
#include "port/results.h"
#include "port/settings.h"
#include "port/ui_kit.h"
#include "pouch/pouch.h"
#include "runs_start.h"
#include "save/data/pouch.h"
#include "save/manager.h"
#include "save_states/state.h"
#include "scene/manager.h"
#include "tool_kit/tools.h"
#include "wld/fld/manager.h"
#include "wld/fld/player/player.h"
#include "wld/fld/state.h"

extern "C" int portSettingsIsOpen(void);
namespace {

using namespace pce;

const unsigned PAPER_CUT_FRAMES = 2;  // its frames are half as long as this game's
const float GOAL_RADIUS = 40.0f;

/** What the pages ask for, from their own thread; each is done when Mario can walk. */
struct Asked {
    int story = -1;  // a hold at this step of the story
    bool isEnd = false, isPlay = false, isRestart = false, isStop = false, isGo = false;
    PortLevelRules rules = {};
    std::string room;
    float at[3] = {};
};
std::mutex s_Lock;
Asked s_Asked;

bool s_IsHeld = false, s_IsReturning = false;
states::State s_Before;  // the player's game
s32 s_Slot = 0;          // the save file it is in
int s_FileStory = 0, s_Story = 0;

bool s_IsGoing = false, s_IsThere = false;
std::string s_GoRoom, s_GoPlace;
float s_GoAt[3] = {};  // in the GameCube room's units

PortLevelStatus s_Status = {};
bool s_IsPlaying = false, s_IsEditable = false, s_IsAdded = false, s_IsResultShown = false;
int s_Coins = 0, s_CoinsGained = 0;

// ---------------------------------------------------------------------------------------------------------------------
// The best times (Paper Cut's file)
// ---------------------------------------------------------------------------------------------------------------------

std::string GetBestPath() { return std::string(portSettingsUserPath()) + "/levels/best.txt"; }

/** The level's best time, 0 without one; with `others` the lines of the other levels too. `isLocked`: the file is there but can't be read. */
unsigned ReadBest(const char* id, std::string* others = nullptr, bool* isLocked = nullptr) {
    unsigned best = 0;
    char line[160], key[64];
    FILE* const file = portFopen(GetBestPath().c_str(), "r");
    if (isLocked != nullptr) {
        *isLocked = file == nullptr && SDL_GetPathInfo(GetBestPath().c_str(), nullptr);
    }
    while (file != nullptr && fgets(line, sizeof(line), file) != nullptr) {
        unsigned frames = 0;
        if (sscanf(line, "%63s %u", key, &frames) != 2) {
            continue;
        }
        if (strcmp(key, id) == 0) {
            best = frames;
        } else if (others != nullptr) {
            *others += std::string(key) + " " + std::to_string(frames) + "\n";
        }
    }
    if (file != nullptr) {
        fclose(file);
    }
    return best;
}

void WriteBest(const char* id, unsigned frames) {
    std::string text;
    bool isLocked = false;
    ReadBest(id, &text, &isLocked);
    if (isLocked) {
        return;  // (the other levels' times would be lost)
    }
    text += std::string(id) + " " + std::to_string(frames) + "\n";
    const std::string path = GetBestPath();
    FILE* const file = portFileWriteOpen(path.c_str(), "w");
    if (file != nullptr) {
        fputs(text.c_str(), file);
        portFileWriteClose(file, path.c_str());
    }
}

// ---------------------------------------------------------------------------------------------------------------------
// The hold
// ---------------------------------------------------------------------------------------------------------------------

/** This game's event for a step of the GameCube story: the last one that isn't past it. */
std::string GetStoryEvent(int story) {
    std::string event;
    int best = -1;
    for (const pcc::story::StoryEvent& one : pcc::story::STORY_EVENTS) {
        if (one.number <= story && one.number > best && states::HasStoryEvent(one.name)) {
            best = one.number;
            event = one.name;
        }
    }
    return event;
}

/** Forgets the hold: the player's game is back, or another one was chosen. */
void Drop() {
    if (s_IsHeld || s_IsReturning) {
        save::g_Manager->m_Pouch->m_Slot = s_Slot;
        fprintf(stderr, "[levels] the hold is over\n");
    }
    s_IsHeld = s_IsReturning = s_IsPlaying = s_IsGoing = s_IsThere = false;
    portMapEditsLevelOn(0);
    portMapEditsLevelClear();
    const std::lock_guard<std::mutex> lock(s_Lock);
    s_Asked = Asked();
}

bool Hold(int story) {
    if (!states::Take(&s_Before)) {
        return false;  // (in the next frame again)
    }
    s_FileStory = pce::modes::GetStory();
    s_Slot = save::g_Manager->m_Pouch->m_Slot;
    s_Story = story;
    s_IsHeld = true;
    s_IsReturning = false;
    // From now on nothing is written into the player's save file.
    save::g_Manager->m_Pouch->m_Slot = save::data::Pouch::SLOT_TEMP;
    fprintf(stderr, "[levels] the hold: the file is kept, the level's story is %d\n", story);
    return true;
}

/** To the place, with everything as it was in the player's game but the story. */
bool Go() {
    states::State state = s_Before;
    state.map = s_GoRoom;
    state.place = s_GoPlace;
    if (!states::HasMap(state.map)) {
        fprintf(stderr, "[levels] there is no room %s\n", state.map.c_str());
        s_IsGoing = false;
        return false;
    }
    const std::string event = GetStoryEvent(s_Story);
    return states::Load(state, false, [event] {
        save::g_Manager->m_Pouch->m_Slot = save::data::Pouch::SLOT_TEMP;
        if (!event.empty()) {
            snprintf(pouch::g_PouchData->gswEvent, sizeof(pouch::g_PouchData->gswEvent), "%s", event.c_str());
        }
    });
}

void SetGoal(const std::string& room, const float at[3]) {
    char place[96];
    const math::Vec3 to = pce::modes::ToRoom(room, at[0], at[1], at[2]);
    snprintf(place, sizeof(place), "*%.2f,%.2f,%.2f,%.2f", to.get_x(), to.get_y(), to.get_z(), 90.0f);
    s_GoRoom = room;
    s_GoPlace = place;
    memcpy(s_GoAt, at, sizeof(s_GoAt));
    s_IsGoing = true;
    s_IsThere = false;
}

/** This game's floor is a little higher in places than the GameCube's, where a level may have been made: Mario would sink through it. */
void StandOnFloor() {
    float at[3] = {s_GoAt[0], s_GoAt[1], s_GoAt[2]};
    if (portMapEditsFloor(at) != 0 && at[1] > s_GoAt[1] + 0.5f) {
        portMapEditsPutMario(at, 0.0f);
    }
}

// ---------------------------------------------------------------------------------------------------------------------
// The play
// ---------------------------------------------------------------------------------------------------------------------

void StartPlay(const PortLevelRules& rules) {
    s_Status = PortLevelStatus();
    s_Status.playing = 1;
    s_Status.rules = rules;
    s_Status.best = ReadBest(rules.id);
    PortMapThing thing;
    if (portMapEditsLevelFind(PORT_MT_GOAL, s_Status.goalRoom, &thing) != 0) {
        memcpy(s_Status.goalPos, thing.pos, sizeof(s_Status.goalPos));
        s_Status.goalRadius = thing.radius > 0.0f ? thing.radius : GOAL_RADIUS;
    }
    s_Story = rules.story;
    s_IsResultShown = false;
    portMapEditsLevelReset();
    char room[16];
    s_IsPlaying = portMapEditsLevelFind(PORT_MT_START, room, &thing) != 0;
    if (!s_IsPlaying) {
        fprintf(stderr, "[levels] %s: no start\n", rules.name);
        s_Status.playing = 0;
        return;
    }
    SetGoal(room, thing.pos);
}

void Finish(int result) {
    s_Status.result = result;
    if (result == PORT_LEVEL_WON && s_Status.rules.id[0] != '\0' && (s_Status.best == 0 || s_Status.frames < s_Status.best)) {
        s_Status.newBest = 1;
        s_Status.best = s_Status.frames;
        WriteBest(s_Status.rules.id, s_Status.frames);
    }
    fprintf(stderr, "[levels] %s: result %d after %u frames\n", s_Status.rules.name, result, s_Status.frames);
    if (result != PORT_LEVEL_LEFT) {
        portModePlayed(PB_EDITOR);
    }
    if (result == PORT_LEVEL_WON && s_IsAdded) {
        portModeGoal(PB_EDITOR, "played");
        portModeRank(PB_EDITOR, 3);
    }
}

int ActOnResults(unsigned action) {
    if (action == PORT_RESULTS_RETRY) {
        portLevelPlayRestart();
    } else if (action == PORT_RESULTS_NEXT) {
        portLevelPlayStop();  // (the hold is left to the editor)
    } else {
        portLevelLeave();
    }
    return 1;
}

void ShowResults() {
    static const char* const s_Goals[PORT_LEVEL_GOAL_COUNT] = {"Free play",     "Reach the goal",   "Collect coins",
                                                               "Collect items", "Beat every enemy", "Last out the timer"};
    const PortLevelStatus& status = s_Status;
    char text[32];
    portResultsBegin("levels", "Your levels",
                     status.result == PORT_LEVEL_WON    ? PORT_RESULTS_WON
                     : status.result == PORT_LEVEL_LEFT ? PORT_RESULTS_LEFT
                                                        : PORT_RESULTS_LOST,
                     PORT_RESULTS_NO_RECORDS);  // (a level keeps its own best)
    portResultsSubtitle(status.rules.name);
    portResultsTime(status.frames * 1000ull / 60ull, status.newBest != 0 ? 0 : status.best * 1000ull / 60ull);
    portResultsNewBest(status.newBest != 0 && status.result == PORT_LEVEL_WON);
    if (status.rules.goal >= 0 && status.rules.goal < PORT_LEVEL_GOAL_COUNT) {
        portResultsStat("Goal", s_Goals[status.rules.goal]);
    }
    if (status.target > 0) {
        snprintf(text, sizeof(text), "%d/%d", status.progress, status.target);
        portResultsStat("Progress", text);
    }
    if (status.rules.timeLimit > 0) {
        snprintf(text, sizeof(text), "%d:%02d", status.rules.timeLimit / 60, status.rules.timeLimit % 60);
        portResultsStat("Time limit", text);
    }
    if (status.result == PORT_LEVEL_TIME_UP) {
        portResultsFell(nullptr, "Time's up!");
    }
    portResultsActions(PORT_RESULTS_RETRY | (s_IsEditable ? PORT_RESULTS_NEXT : 0u) | PORT_RESULTS_LEAVE, ActOnResults);
    portResultsRetryLabel("Play again");
    portResultsNextLabel("Edit");
    portResultsShow(PORT_RESULTS_NOW);
}

bool IsAtGoal() {
    if (tools::GetMario() == nullptr || pouch::g_PouchData->mapName != s_Status.goalRoom) {
        return false;
    }
    const math::Vec3 at = pce::modes::FromRoom(s_Status.goalRoom, tools::GetMario()->getPos());
    const float x = at.get_x() - s_Status.goalPos[0], y = at.get_y() - s_Status.goalPos[1], z = at.get_z() - s_Status.goalPos[2];
    return x * x + z * z <= s_Status.goalRadius * s_Status.goalRadius && y > -40.0f && y < 100.0f;
}

void Play(bool isFree) {
    PortLevelStatus& status = s_Status;
    pouch::PouchData* const pouch = pouch::g_PouchData;
    if (status.started == 0) {
        if (!s_IsThere) {
            return;
        }
        status.started = 1;
        s_Coins = pouch->coin;
        s_CoinsGained = 0;
    }
    if (status.result != PORT_LEVEL_RUNNING) {
        if (!s_IsResultShown && isFree) {
            s_IsResultShown = true;
            ShowResults();
        }
        return;
    }
    // The clock stands still in the pause menu.
    if (wld::fld::g_Manager->m_StateManager->m_Current->m_Id != wld::fld::STATE_MENU) {
        status.frames += PAPER_CUT_FRAMES;
    }
    int items = 0, coins = 0, beaten = 0, enemies = 0;
    portMapEditsLevelCounts(&items, &coins, &beaten, &enemies);
    s_CoinsGained += std::max(0, pouch->coin - s_Coins);
    s_Coins = pouch->coin;
    const PortLevelRules& rules = status.rules;
    switch (rules.goal) {
    case PORT_LEVEL_GOAL_COINS:
        status.progress = std::max(coins, s_CoinsGained);
        status.target = rules.goalCount;
        break;
    case PORT_LEVEL_GOAL_ITEMS:
        status.progress = items;
        status.target = rules.goalCount;
        break;
    case PORT_LEVEL_GOAL_DEFEAT:
        status.progress = beaten;
        status.target = enemies;
        break;
    default:
        break;
    }
    if (!isFree) {
        return;
    }
    const bool isTimeUp = rules.timeLimit > 0 && status.frames >= static_cast<unsigned>(rules.timeLimit) * 60u;
    if (portMapEditsLevelHas(pouch->mapName.c_str()) == 0) {
        Finish(PORT_LEVEL_LEFT);
    } else if ((rules.goal == PORT_LEVEL_GOAL_REACH && IsAtGoal()) || (status.target > 0 && status.progress >= status.target) ||
               (rules.goal == PORT_LEVEL_GOAL_SURVIVE && isTimeUp)) {
        Finish(PORT_LEVEL_WON);
    } else if (isTimeUp) {
        Finish(PORT_LEVEL_TIME_UP);
    }
}

/** Follows the game when it leaves the field by itself: a game over is the level's, the title or a save file end the hold. */
void WatchScene() {
    static bool s_WasGameOver = false;
    const scene::Manager* const manager = scene::g_Manager;
    const char* const scene =
        manager != nullptr && manager->m_CurrentEntry != nullptr ? *reinterpret_cast<const char* const*>(manager->m_CurrentEntry) : "";
    if (strcmp(scene, "F_GameOver") == 0) {
        s_WasGameOver = true;
        return;
    }
    if (*scene == '\0') {
        return;
    }
    const bool isField = strcmp(scene, "D_GamePlay") == 0;
    if (!isField || (s_WasGameOver && pouch::g_PouchData->startMode != pouch::START_AUTO_SAVE)) {
        Drop();
    } else if (s_WasGameOver && s_IsPlaying && s_Status.result == PORT_LEVEL_RUNNING) {
        Finish(PORT_LEVEL_LOST);
    }
    s_WasGameOver = false;
}

// ---------------------------------------------------------------------------------------------------------------------
// Over the game while a level is played: the marker of the goal's spot, and the timer's two keys for a click or a tap
// (Paper Cut's levels_aurora.c). In the kit's units: from the middle of the picture, y up, 480 high.
// ---------------------------------------------------------------------------------------------------------------------

const float KEY_WIDTH = 120.0f, KEY_HEIGHT = 28.0f, KEY_GAP = 12.0f;
const char* const KEYS[] = {"Start again", "Leave"};
float s_KeysLeft = 0.0f, s_KeysTop = 0.0f;

float GetKeyLeft(int key) { return s_KeysLeft + static_cast<float>(key) * (KEY_WIDTH + KEY_GAP); }

bool StepOverGame() {
    if (!s_IsPlaying || s_Status.result != PORT_LEVEL_RUNNING || s_Status.started == 0 || !hud::IsFieldFree() || portSettingsIsOpen() != 0 || portReplayActive() != 0) {
        return false;
    }
    const float bottom = portModeHudBoxesBottom();  // (the timer's box, as a part of the picture's height)
    s_KeysLeft = -KEY_WIDTH - KEY_GAP * 0.5f;
    s_KeysTop = (bottom > 0.0f ? 240.0f - bottom * 480.0f : 200.0f) - 8.0f;
    portUiTouchPlace(&s_KeysLeft, &s_KeysTop, KEY_WIDTH * 2.0f + KEY_GAP, KEY_HEIGHT);
    portModeHudReserveUnder(GetKeyLeft(0), GetKeyLeft(1) + KEY_WIDTH, s_KeysTop - KEY_HEIGHT - 2.0f);
    for (int key = 0; key < 2; key++) {
        if (portPouBoxTap(key == 0 ? "level_again" : "level_leave", GetKeyLeft(key), s_KeysTop, KEY_WIDTH, KEY_HEIGHT) != 0) {
            portUiSfx(PORT_UI_SFX_OK);
            key == 0 ? portLevelPlayRestart() : portLevelLeave();
        }
    }
    return true;
}

void DrawOverGame() {
    hud::Point at;
    if (s_Status.rules.goal == PORT_LEVEL_GOAL_REACH && pouch::g_PouchData->mapName == s_Status.goalRoom &&
        hud::Project(pce::modes::ToRoom(s_Status.goalRoom, s_Status.goalPos[0], s_Status.goalPos[1] + 40.0f, s_Status.goalPos[2]), &at)) {
        const float edge = portUiHalfWidth() - 20.0f, unit = hud::HEIGHT / 480.0f;
        const float x = std::clamp((at.x - hud::WIDTH * 0.5f) / unit, -edge, edge), y = (hud::HEIGHT * 0.5f - at.y) / unit;
        const float size = 45.0f * (1.0f + 0.12f * sinf(static_cast<float>(s_Status.frames) * 0.1f));
        paper_cut::DrawKitPicture("menu/MainMenu_MAR/Common_StarPoint_S", x - size * 0.5f, y + size * 0.5f, size, size, 0xff);
        portUiText(x, y - 18.0f, 0.7f, PORT_UI_WHITE, PORT_UI_CENTRE | PORT_UI_EDGE, 0.0f, portUiGameText("Goal"));
    }
    for (int key = 0; key < 2; key++) {
        portUiKey(GetKeyLeft(key), s_KeysTop, KEY_WIDTH, KEY_HEIGHT, 0, 0xff);
        portUiText(GetKeyLeft(key) + KEY_WIDTH * 0.5f, s_KeysTop - 4.0f, 0.75f, PORT_UI_INK, PORT_UI_CENTRE | PORT_UI_SQUEEZE, KEY_WIDTH - 10.0f,
                   portUiGameText(KEYS[key]));
    }
}

paper_cut::KitWindow s_OverGame(StepOverGame, DrawOverGame);

features::EachFrame s_Frame([] {
    Asked asked;
    {
        const std::lock_guard<std::mutex> lock(s_Lock);
        asked = s_Asked;
    }
    if (s_IsHeld || s_IsReturning) {
        WatchScene();
    }
    if (!tools::IsInGame() || states::IsLoading() || tools::IsLoadingMap()) {
        return;
    }
    const bool isFree = tools::IsFieldFree();
    const auto take = [](void (*function)(Asked*)) {
        const std::lock_guard<std::mutex> lock(s_Lock);
        function(&s_Asked);
    };
    if (s_IsReturning && isFree) {
        Drop();
        return;
    }
    if (asked.isEnd || (asked.isStop && !asked.isPlay)) {
        const bool isEnd = asked.isEnd;
        s_IsPlaying = false;
        s_Status.playing = 0;
        take([](Asked* all) { all->isStop = false; });
        if (isEnd) {
            if (!s_IsHeld) {
                take([](Asked* all) { *all = Asked(); });  // (taken back before it began)
            } else if (isFree && states::Load(s_Before, false, [] { save::g_Manager->m_Pouch->m_Slot = s_Slot; })) {
                portMapEditsLevelOn(0);
                portMapEditsLevelClear();
                s_IsReturning = true;
                s_IsHeld = false;
            }
            return;
        }
    }
    if (asked.story >= 0) {
        if (s_IsHeld) {
            s_Story = asked.story;
        } else if (!isFree || !Hold(asked.story)) {
            return;
        }
        take([](Asked* all) { all->story = -1; });
    }
    if (!s_IsHeld) {
        return;
    }
    if (asked.isPlay || (asked.isRestart && s_IsPlaying)) {
        take([](Asked* all) { all->isPlay = all->isRestart = false; });
        StartPlay(asked.isPlay ? asked.rules : PortLevelRules(s_Status.rules));
    } else if (asked.isGo) {
        take([](Asked* all) { all->isGo = false; });
        SetGoal(asked.room, asked.at);
    }
    if (s_IsGoing && isFree && Go()) {
        s_IsGoing = false;
        s_IsThere = false;
        return;
    }
    // (an enemy beside the start may touch him before he is free: the clock counts that battle, too)
    if (!s_IsThere && !s_IsGoing && (isFree || tools::IsInBattle()) && pouch::g_PouchData->mapName == s_GoRoom) {
        s_IsThere = true;
        StandOnFloor();
    }
    if (s_IsPlaying && !s_IsGoing) {
        Play(isFree);
    }
});

}  // namespace

extern "C" {

const char* portLevelRefusal(void) {
    if (!tools::IsInGame() || tools::IsInBattle()) {
        return runs::NO_FIELD;
    }
    if (portLevelHeld() != 0) {
        return nullptr;
    }
    // (a level isn't one of the modes in features/, so it is asked here what runs::GetStartRefusal asks for those)
    if (portStateSyncOn() != 0) {
        return "Leave the room first.";
    }
    return portReplayActive() != 0 ? runs::NO_FIELD : portModeStartRefusal();
}

void portLevelHoldBegin(int story) {
    const std::lock_guard<std::mutex> lock(s_Lock);
    s_Asked.story = std::clamp(story, 0, PORT_LEVEL_STORY_MAX);
}
void portLevelHoldEnd(void) {
    const std::lock_guard<std::mutex> lock(s_Lock);
    s_Asked.isEnd = true;
}
int portLevelHeld(void) {
    const std::lock_guard<std::mutex> lock(s_Lock);
    return s_IsHeld || s_IsReturning || s_Asked.story >= 0 ? 1 : 0;
}
int portLevelHoldKept(void) {
    const std::lock_guard<std::mutex> lock(s_Lock);
    return s_IsHeld && !s_Asked.isEnd ? 1 : 0;
}
int portLevelLending(void) { return portLevelHeld() != 0 ? PORT_LEND_POUCH | PORT_LEND_MAP | PORT_LEND_WORDS : 0; }

void portLevelGo(const char* room, const float at[3]) {
    const std::lock_guard<std::mutex> lock(s_Lock);
    s_Asked.room = room != nullptr ? room : "";
    memcpy(s_Asked.at, at, sizeof(s_Asked.at));
    s_Asked.isGo = true;
}
int portLevelArrived(void) {
    const std::lock_guard<std::mutex> lock(s_Lock);
    return s_IsHeld && s_IsThere && !s_Asked.isGo ? 1 : 0;
}

void portLevelPlayBegin(const PortLevelRules* rules) {
    const std::lock_guard<std::mutex> lock(s_Lock);
    s_Asked.rules = *rules;
    s_Asked.isPlay = true;
    if (!s_IsHeld) {
        s_Asked.story = std::clamp(rules->story, 0, PORT_LEVEL_STORY_MAX);
    }
}
void portLevelPlayEditable(int on) {
    s_IsEditable = on != 0;
    s_IsAdded = false;
}
void portLevelPlayAdded(int on) { s_IsAdded = on != 0; }
void portLevelPlayRestart(void) {
    const std::lock_guard<std::mutex> lock(s_Lock);
    s_Asked.isRestart = true;
}
void portLevelPlayStop(void) {
    const std::lock_guard<std::mutex> lock(s_Lock);
    s_Asked.isStop = true;
}
void portLevelLeave(void) {
    const std::lock_guard<std::mutex> lock(s_Lock);
    s_Asked.isStop = s_Asked.isEnd = true;
}
int portLevelPlaying(void) {
    const std::lock_guard<std::mutex> lock(s_Lock);
    return s_IsPlaying || s_Asked.isPlay ? 1 : 0;
}
void portLevelStatusGet(PortLevelStatus* out) {
    *out = s_Status;
    out->playing = s_IsPlaying ? 1 : 0;
}

// The story's step of the file in play, by the GameCube game's number.
int portLevelStoryNow(void) {
    return s_IsHeld ? s_FileStory : tools::IsInGame() && pouch::g_PouchData != nullptr ? pce::modes::GetStory() : 0;
}

}  // extern "C"
