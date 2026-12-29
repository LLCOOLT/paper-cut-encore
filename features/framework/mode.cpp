// Runs a mode: keeps the player's file and place, runs framework/run.as, which calls the mode's functions, and at the end
// starts the game again from what was kept, as if it had been loaded from a save. So nothing that a mode does to the map,
// the characters or the partner stays. PCE_MODE=NAME starts the mode of that name once Mario can walk.
#include "mode.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <memory>
#include <string>
#include <vector>

#include "as/context.h"
#include "as/handle.h"
#include "as/manager.h"
#include "as/register.h"
#include "as/string.h"
#include "encore/features.h"
#include "fade/fade.h"
#include "fs/elf_file.h"
#include "fs/manager.h"
#include "fs/memory.h"
#include "kit.h"
#include "menu.h"
#include "msg/manager.h"
#include "msg/message_file.h"
#include "package.h"
#include "pouch/pouch.h"
#include "pouch/switch.h"
#include "quick_resume/place.h"
#include "scripts.h"
#include "save/manager.h"
#include "scene/manager.h"
#include "ui/hud/items.h"
#include "ui/manager.h"
#include "wld/btl/battle.h"
#include "wld/btl/data/unit_data.h"
#include "wld/btl/seq/steps.h"
#include "wld/btl/work.h"
#include "wld/fld/gmap/gmap.h"
#include "wld/fld/gmap/manager.h"
#include "wld/fld/manager.h"
#include "wld/fld/maplink/manager.h"
#include "ui/hud/hud.h"
#include "wld/fld/npc/npc.h"
#include "wld/fld/player/manager.h"
#include "wld/fld/player/player.h"
#include "wld/fld/state.h"

namespace pce {
namespace features {
namespace {

using wld::fld::player::Player;

/** The mode that is on. */
struct Run {
    std::string id;
    as::ScriptHandle script, driver;
    as::ContextHandle context;
    std::string battle;  // what the mode chose with mode::Fight
    std::string area;    // whose battles are loaded
    std::string goal, entrance;  // where mode::GoTo is on the way to
    std::string lastMap;
    bool isFree = false;  // Mario can walk
    bool isOver = false, isWon = false;  // mode::End
    bool isLeaving = false;
    bool isExitAsked = false;  // the map is about to be taken down
    bool isStopped = false;    // the mode's script
    int darkFrames = 0;  // in a row that the picture has been black on the way into a map (IsStuck)
    s64 startTime = 0;
    // The player's file as it was, and where he stood.
    pouch::PouchData pouch;
    pouch::Switch flags;
    std::string map, place;
    f32 direction = 0.0f;
};
std::unique_ptr<Run> s_Run;
const Package* s_Wanted = nullptr;
std::unique_ptr<f32> s_ReturnDirection;  // which way Mario has to look once he is back

/** Whether a map runs and nothing else: no battle, no menu, nobody coming or going. */
bool IsField() {
    const wld::fld::Manager* field = wld::fld::g_Manager;
    return GetPlayer() != nullptr && field->m_StateManager != nullptr && field->m_StateManager->m_Current != nullptr &&
           field->m_StateManager->m_Current->m_Id == wld::fld::STATE_FIELD_MAIN && !field->isBattle() &&
           ui::hud::g_WinWork.openStep == ui::hud::WIN_OPEN_STEP_CLOSED &&  // (the pause menu is no state of its own)
           field->m_MaplinkManager->m_Step == wld::fld::maplink::Manager::STEP_FIELD;
}

/**
 * A map that keeps the picture black: a scene of its own waits for something that this file doesn't have, and nothing the
 * player could press would get him out. No map takes this long to load, and a scene that is seen or speaks isn't meant.
 * (The bars above and below a scene are a fade too, on a channel of their own.)
 */
const int STUCK_FRAMES = 1200;
bool IsStuck() {
    const wld::fld::Manager* field = wld::fld::g_Manager;
    const bool isDark = !IsField() && !field->isBattle() && field->m_MapLoaded && ui::hud::g_WinWork.openStep == ui::hud::WIN_OPEN_STEP_CLOSED &&
                        (!fade::g_Manager->isBright(fade::CH_Field) || !fade::g_Manager->isBright(fade::CH_System)) &&
                        (msg::g_Manager == nullptr || msg::g_Manager->m_Messages.empty());
    s_Run->darkFrames = isDark ? s_Run->darkFrames + 1 : 0;
    return s_Run->darkFrames >= STUCK_FRAMES;
}

/** Whether a battle goes on: one that is still being loaded can't be taken down (its stage's model isn't there yet). */
bool IsBattleUp() {
    const wld::btl::BattleWork* const work = wld::btl::g_BattleWork;
    // (while a battle is loaded it isn't active, and the stage is the last one's)
    return wld::fld::g_Manager->isBattle() && work != nullptr && work->m_Active && work->m_SeqStage >= wld::btl::BATTLE_STAGE_FIRST_ACT &&
           work->m_SeqStage < wld::btl::BATTLE_STAGE_DONE;
}

/** The area a map or a battle belongs to: what is before the first '_' of its name. */
std::string GetArea(const std::string& name) { return name.substr(0, name.find('_')); }

/** The battles of one area can be used at a time. */
void LoadBattles(const std::string& area) {
    if (s_Run->area != area) {
        s_Run->area = area;
        wld::btl::data::LoadMapDispos(area.c_str());
    }
}

/** Mario stands still until the next map has another Mario. */
void HoldPlayer() {
    Player* player = GetPlayer();
    player->m_StopWait->requestStop(player, "mode", as::ContextHandle(), true, true, 100, true, true, true, true);
}

/** The clock of the field, in milliseconds. */
s64 GetFieldTime() { return nn::os::ConvertToTimeSpan(nn::os::Tick(pouch::g_PouchData->fieldTime)).GetMilliSeconds(); }

void PutFileBack() {
    *pouch::g_PouchData = s_Run->pouch;
    *pouch::g_Switch = s_Run->flags;
    // With all that it started: a script of another feature (mode_kit) would go on after a mode that is left in the middle,
    // and stop Mario on his own map for good.
    as::g_Manager->stopContextTree(s_Run->context, false);
    UnloadScript(s_Run->script);
    UnloadScript(s_Run->driver);
    // A scene that was cut short (a chapter's title card) leaves its own fade on, and nobody would take it off: the file
    // would go on under a white picture. The field's own channel is dark now and opens with the next map.
    for (s32 channel = fade::CH_System; channel < fade::CH_Max; channel++) {
        fade::g_Manager->clear(channel);
    }
    fprintf(stderr, "[mode] %s: left\n", s_Run->id.c_str());
    s_Run.reset();
}

void Enter(const Package& package) {
    s_Run.reset(new Run);
    s_Run->id = package.id;
    s_Run->pouch = *pouch::g_PouchData;
    s_Run->flags = *pouch::g_Switch;
    s_Run->map = wld::fld::g_Manager->m_MapData->m_Name;
    s_Run->lastMap = s_Run->map;
    s_Run->area = GetArea(s_Run->map);
    s_Run->startTime = GetFieldTime();
    const Player* player = GetPlayer();
    char place[100];
    snprintf(place, sizeof(place), "*%f,%f,%f,%f", player->m_Position.get_x(), player->m_Position.get_y(), player->m_Position.get_z(),
             player->m_Dir);
    // Inside a house whose front opens for him he comes back outside its door, as the map begins with every house closed.
    const std::string outside = quick_resume::GetPlace();
    s_Run->place = outside.empty() ? place : outside;
    s_Run->direction = player->m_Dir;
    fprintf(stderr, "[mode] %s: entered\n", package.id.c_str());
    HoldPlayer();
    s_Run->script = LoadScript(package.id + "/" + package.modeScript);
    s_Run->driver = LoadScript("framework/run.as");
    if (s_Run->script.get() != nullptr && s_Run->driver.get() != nullptr) {
        s_Run->context = as::g_Manager->createNamedContext("mode", s_Run->driver, "void mode::main()", 0, 0, as::CONTEXT_MAIN_THREAD);
    }
}

/** Watches for the mode's end; the way back is pce_RestartGame, which D_GamePlay asks once it has ended the map. */
void UpdateRun() {
    if (!IsInGame()) {
        // The player went to the title.
        PutFileBack();
        return;
    }
    wld::fld::Manager* field = wld::fld::g_Manager;
    const as::Context* context = s_Run->context.get();
    if (IsField() && s_Run->lastMap != field->m_MapData->m_Name) {
        // Each map brings the battles of its area.
        s_Run->lastMap = field->m_MapData->m_Name;
        s_Run->area = GetArea(s_Run->lastMap);
    }
    const bool isStuck = IsStuck();
    if (isStuck && s_Run->darkFrames == STUCK_FRAMES) {
        fprintf(stderr, "[mode] %s never lets Mario in\n", field->m_MapData->m_Name);
        s_Run->isLeaving = true;  // (it is dark already)
    }
    if (field->m_GameOverEnd) {
        // A game over in a mode leads back to where the mode began, too.
        field->m_GameOverEnd = false;
        field->m_ExitRequest = true;
        s_Run->isLeaving = true;
    } else if (s_Run->isLeaving) {
        fade::Fade* fade = fade::g_Manager->getFade(fade::CH_Field);
        const bool isDark = fade == nullptr || fade->isEnd();
        field->m_ExitRequest = field->m_ExitRequest || (isDark && (IsField() || IsBattleUp() || isStuck));
        s_Run->isExitAsked = s_Run->isExitAsked || field->m_ExitRequest;
        if (s_Run->isExitAsked && !s_Run->isStopped && !field->isBattle()) {
            // The script would go on while the map is taken down, and ask for its next foe, who can't come any more, or
            // open a window that goes with the map. In a battle it waits for the end of that, which comes first.
            s_Run->isStopped = true;
            as::g_Manager->stopContextTree(s_Run->context, false);
        }
    } else if (context == nullptr || context->m_State != as::Context::STATE_RUNNING) {
        LeaveMode();
    }
}

// ---------------------------------------------------------------------------------------------------------------------
// The script functions, in the namespace "mode"
// ---------------------------------------------------------------------------------------------------------------------

as::string GetId() {
    as::Context::current()->done();
    return as::string(s_Run != nullptr ? s_Run->id.c_str() : "");
}

void Log(const as::string& text) {
    fprintf(stderr, "[mode] %s\n", text.c_str());
    as::Context::current()->done();
}

void Fight(const as::string& battle) {
    if (s_Run != nullptr) {
        s_Run->battle = battle.c_str();
    }
    as::Context::current()->done();
}

/** The battle that was chosen since the last call, or nothing. */
as::string TakeBattle() {
    as::Context::current()->done();
    std::string battle;
    if (s_Run != nullptr) {
        battle.swap(s_Run->battle);
    }
    return as::string(battle.c_str());
}

/** The fighters' lines stand in the text file of the battle's own area, which another area's room hasn't loaded. */
void LoadLines(const std::string& area) {
    if (area == "hei") {
        LoadLines("gor");  // (Lord Crump's, from the harbour)
    }
    if (area.empty() || msg::g_Manager == nullptr) {
        return;
    }
    const std::string file = "/" + area + ".msbt";
    for (const msg::Manager::FileEntry& entry : msg::g_Manager->m_Files) {
        const char* const path = entry.first->getName();
        if (path != nullptr && std::string(path).find(file) != std::string::npos) {
            return;
        }
    }
    msg::g_Manager->loadFile(area.c_str(), 1);
}

/** Gives the enemy the battle; a loss brings the player back to the field. False: there is no such battle. */
bool PrepareBattle(wld::fld::npc::NpcHandle handle, const as::string& battle) {
    as::Context::current()->done();
    wld::fld::npc::Npc* enemy = handle.get();
    if (s_Run == nullptr || enemy == nullptr) {
        return false;
    }
    LoadBattles(GetArea(battle.c_str()));
    LoadLines(GetArea(battle.c_str()));
    enemy->m_BattleSetData.m_Group = nullptr;
    enemy->setBattleSetIdDirect(battle.c_str());
    if (enemy->m_BattleSetData.m_Group == nullptr) {
        fprintf(stderr, "[mode] no battle is called %s\n", battle.c_str());
        return false;
    }
    enemy->m_BattleSetData.m_Flags |= wld::btl::BATTLESET_FLAG_LOSS_ALLOWED;
    return true;
}

/**
 * The entrance to arrive at: `entrance`, or the map's first for "". Nothing if there is no such map or entrance; the log
 * then says which entrances there are.
 */
std::string FindEntrance(const std::string& map, const std::string& entrance) {
    if (wld::fld::gmap::FindMapDataByName(map.c_str()) == nullptr) {
        fprintf(stderr, "[mode] no map is called %s\n", map.c_str());
        return "";
    }
    if (!entrance.empty() && entrance[0] == '*') {
        return entrance;
    }
    const std::string path = "contents:/data/map/" + map + "/data_MapLink.elf";
    fs::ElfFile* file = fs::g_Manager->exists(path.c_str()) ? fs::g_Manager->openNow<fs::ElfFile>(path.c_str(), &fs::g_Memory) : nullptr;
    const wld::fld::maplink::MapLinkData* links = wld::fld::maplink::FindMapLinks(file, map.c_str());
    std::string names, found;
    for (u32 i = 0; links != nullptr && i < links->m_Count; i++) {
        if (found.empty() && (entrance.empty() || entrance == links->m_Links[i].m_Name)) {
            found = links->m_Links[i].m_Name;
        }
        names += std::string(" ") + links->m_Links[i].m_Name;
    }
    if (found.empty()) {
        fprintf(stderr, "[mode] %s has no entrance %s; it has:%s\n", map.c_str(), entrance.c_str(), names.c_str());
    }
    if (file != nullptr) {
        file->m_Manager->release(file);
    }
    return found;
}

/** Goes to the map and waits until Mario is there. False: there is no such place. */
bool GoTo(const as::string& map, const as::string& entrance) {
    as::Context* context = as::Context::current();
    if (s_Run == nullptr) {
        context->done();
        return false;
    }
    if (s_Run->isLeaving) {
        // The script is ended soon. With "no such place" it would say so, in a window on a map that is being taken down.
        context->wait();
        return false;
    }
    if (as::Context::running()->isFirstCall()) {
        s_Run->goal.clear();
        s_Run->entrance = FindEntrance(map.c_str(), entrance.c_str());
        if (s_Run->entrance.empty()) {
            context->done();
            return false;
        }
    }
    context->wait();
    if (!IsField()) {
        return false;
    }
    wld::fld::maplink::Manager* links = wld::fld::g_Manager->m_MaplinkManager;
    if (s_Run->goal.empty()) {
        // The way out is a link of the kind that the game's own events use, made for this.
        s_Run->goal = map.c_str();
        // As in the game's own tables, no text is missing: "" and "none" stand for the default.
        wld::fld::maplink::LinkData data = {};
        data.m_Locate = data.m_ExitFadeOut = data.m_NextFadeIn = data.m_DirSub = "";
        data.m_GoalLocate = data.m_EnterLocate = data.m_Dir = data.m_EnterFunc = data.m_ExitFunc = "none";
        data.m_DokanLobj = data.m_DokanAnim = data.m_DokanCamera = "";
        data.m_OnOff = "OFF";
        data.m_Map = wld::fld::g_Manager->m_MapData->m_Name;
        data.m_Name = "mode_exit";
        data.m_NextMap = map.c_str();
        data.m_NextName = s_Run->entrance.c_str();
        data.m_ForceChange = true;
        data.m_PlayerKind = "マリオ";
        data.m_Kind = "イベント";
        links->addLink(data);
        links->exitEvent(wld::fld::g_Manager->m_GmapManager->getGmap(), data.m_Name, wld::fld::maplink::Manager::EXIT_EVENT_PRIORITY);
        return false;
    }
    if ((links->m_Flags & wld::fld::maplink::Manager::FLAG_EXIT) != 0) {
        return false;  // still on the way out
    }
    fprintf(stderr, "[mode] on %s\n", wld::fld::g_Manager->m_MapData->m_Name);
    if (!s_Run->isFree) {
        HoldPlayer();
    }
    context->done();
    return true;
}

/** Lets Mario walk, or stops him; waits until no battle and no way to another map is in between. */
void SetFree(bool isFree) {
    as::Context* context = as::Context::current();
    if (s_Run != nullptr && !s_Run->isLeaving && !IsField()) {
        context->wait();
        return;
    }
    if (s_Run != nullptr && !s_Run->isLeaving && s_Run->isFree != isFree) {
        s_Run->isFree = isFree;
        if (isFree) {
            GetPlayer()->m_StopWait->restart(GetPlayer(), "mode", true);
        } else {
            HoldPlayer();
        }
    }
    context->done();
}

/** The mode is over, won or lost. Only the first call counts. */
void End(bool isWon) {
    if (s_Run != nullptr && !s_Run->isOver) {
        s_Run->isOver = true;
        s_Run->isWon = isWon;
        fprintf(stderr, "[mode] %s\n", isWon ? "ended, won" : "ended, lost");
    }
    as::Context::current()->done();
}

bool IsOver() {
    as::Context::current()->done();
    return s_Run == nullptr || s_Run->isOver;
}

bool IsWon() {
    as::Context::current()->done();
    return s_Run != nullptr && s_Run->isWon;
}

/** Starts the game's own count-down, which is on the screen; 0 takes it away. */
void SetTimeLimit(f32 seconds) {
    pouch::CountDown& clock = pouch::g_PouchData->countDown;
    clock = pouch::CountDown();
    clock.scale = 1.0f;
    clock.msec = static_cast<u32>(seconds * 1000.0f);
    clock.startTime = pouch::g_PouchData->fieldTime;
    clock.flags = seconds > 0.0f ? pouch::COUNTDOWN_RUNNING : 0;
    if (seconds <= 0.0f && ui::g_Manager != nullptr && ui::g_Manager->m_Timer != nullptr) {
        ui::g_Manager->m_Timer->setTime(0, 0, false);
    }
    as::Context::current()->done();
}

/** The seconds left; -1 without a limit. */
f32 GetTimeLeft() {
    as::Context::current()->done();
    const pouch::CountDown& clock = pouch::g_PouchData->countDown;
    if ((clock.flags & pouch::COUNTDOWN_RUNNING) == 0) {
        return -1.0f;
    }
    const s64 left = clock.msec - nn::os::ConvertToTimeSpan(nn::os::Tick(clock.elapsed)).GetMilliSeconds();
    return (clock.flags & pouch::COUNTDOWN_ENDED) != 0 || left < 0 ? 0.0f : left / 1000.0f;
}

/** The seconds since the mode began. */
f32 GetTime() {
    as::Context::current()->done();
    return s_Run != nullptr ? (GetFieldTime() - s_Run->startTime) / 1000.0f : 0.0f;
}

void SetStarPoints(s32 points) {
    pouch::g_PouchData->starPoint = static_cast<s16>(points);
    as::Context::current()->done();
}

void SetModeText(const as::string& label, const as::string& text) {
    SetText(label.c_str(), ToWide(text.c_str()));
    as::Context::current()->done();
}

as::RegisterNamespace s_Namespace("mode");
as::RegisterGlobalFunction s_GetId("mode", asFUNCTION(GetId), "string GetId()");
as::RegisterGlobalFunction s_Log("mode", asFUNCTION(Log), "void Log(const string& text)");
as::RegisterGlobalFunction s_Fight("mode", asFUNCTION(Fight), "void Fight(const string& battle)");
as::RegisterGlobalFunction s_TakeBattle("mode", asFUNCTION(TakeBattle), "string TakeBattle()");
as::RegisterGlobalFunction s_PrepareBattle("mode", asFUNCTION(PrepareBattle), "bool PrepareBattle(npc::Handle enemy, const string& battle)");
as::RegisterGlobalFunction s_GoTo("mode", asFUNCTION(GoTo), "bool GoTo(const string& map, const string& entrance)");
as::RegisterGlobalFunction s_SetFree("mode", asFUNCTION(SetFree), "void SetFree(bool is_free)");
as::RegisterGlobalFunction s_End("mode", asFUNCTION(End), "void End(bool is_won)");
as::RegisterGlobalFunction s_IsOver("mode", asFUNCTION(IsOver), "bool IsOver()");
as::RegisterGlobalFunction s_IsWon("mode", asFUNCTION(IsWon), "bool IsWon()");
as::RegisterGlobalFunction s_SetTimeLimit("mode", asFUNCTION(SetTimeLimit), "void SetTimeLimit(as_f32 seconds)");
as::RegisterGlobalFunction s_GetTimeLeft("mode", asFUNCTION(GetTimeLeft), "as_f32 GetTimeLeft()");
as::RegisterGlobalFunction s_GetTime("mode", asFUNCTION(GetTime), "as_f32 GetTime()");
as::RegisterGlobalFunction s_SetStarPoints("mode", asFUNCTION(SetStarPoints), "void SetStarPoints(int points)");
as::RegisterGlobalFunction s_SetText("mode", asFUNCTION(SetModeText), "void SetText(const string& label, const string& text)");

}  // namespace

bool IsModeOn() { return s_Run != nullptr; }
bool IsModeWanted() { return s_Wanted != nullptr; }

std::string GetModeId() { return s_Run != nullptr ? s_Run->id : std::string(); }

void LeaveMode() {
    if (s_Run != nullptr && !s_Run->isLeaving) {
        s_Run->isLeaving = true;
        fade::g_Manager->runOrNext(fade::CH_Field, "black_out", 300, math::Vec3());
    }
}

void RequestMode(const std::string& id) {
    const Package* package = FindPackage(id);
    if (package != nullptr && !package->modeScript.empty()) {
        s_Wanted = package;
        return;
    }
    fprintf(stderr, "[mode] there is no mode %s; there are:", id.c_str());
    for (const Package& other : GetPackages()) {
        if (!other.modeScript.empty()) {
            fprintf(stderr, " %s", other.id.c_str());
        }
    }
    fprintf(stderr, "\n");
}

}  // namespace features
}  // namespace pce

using namespace pce::features;

/** On the title or in the list of files, whose pages have texts too. The game's language is chosen by then. */
static bool IsBeforeFile() {
    const scene::Manager* const manager = scene::g_Manager;
    if (manager == nullptr || manager->m_CurrentEntry == nullptr) {
        return false;
    }
    const char* const name = *reinterpret_cast<const char* const*>(manager->m_CurrentEntry);
    return strcmp(name, "B_Title") == 0 || strcmp(name, "C_Load") == 0;
}

void pce_FeatureFrame() {
    static bool s_IsStarted = false;
    static int s_FreeFrames = 0;
    static bool s_HasTexts = false;
    if (!s_HasTexts && (IsInGame() || IsBeforeFile())) {
        s_HasTexts = true;
        LoadTexts();
    }
    if (!s_IsStarted && IsInGame()) {
        s_IsStarted = true;
        LoadOptionScripts();
        if (const char* mode = getenv("PCE_MODE"); mode != nullptr && *mode != '\0') {
            RequestMode(mode);
        }
    }
    RunFrame();
    if (s_Run != nullptr) {
        UpdateRun();
        return;
    }
    const bool isFree = IsFieldFree();
    if (isFree && s_ReturnDirection != nullptr) {
        // The script of the arrival may turn him.
        Player* player = GetPlayer();
        fprintf(stderr, "[feature] back, looking to %.2f, was %.2f\n", player->m_Dir, *s_ReturnDirection);
        player->m_Dir = *s_ReturnDirection;
        player->m_Direction.m_Flags &= ~wld::chr::DIRECTION_DIR_OVERRIDE;
        player->applyDir(true, false);
        s_ReturnDirection.reset();
    }
    UpdateMenu(isFree);
    s_FreeFrames = isFree && s_Wanted != nullptr ? s_FreeFrames + 1 : 0;
    if (s_FreeFrames >= 60 && save::g_Manager->m_Storage->m_Tasks->isIdle()) {
        const Package* package = s_Wanted;
        s_Wanted = nullptr;
        Enter(*package);
    }
}

bool pce_RestartGame(scene::Manager* scenes) {
    if (s_Run == nullptr) {
        return false;
    }
    scenes->m_Params->set("mapId", "%s", s_Run->map.c_str());
    scenes->m_Params->set("linkId", "%s", s_Run->place.c_str());
    scenes->m_NextEntry = scenes->m_CurrentEntry;
    scenes->m_HasNextEntry = true;
    scenes->m_ChangeRequest = true;
    wld::fld::g_Manager->m_ExitRequest = false;
    s_ReturnDirection.reset(new f32(s_Run->direction));
    PutFileBack();
    pouch::g_PouchData->startMode = pouch::START_LOAD_GAME;
    return true;
}

bool pce_IsSavingAllowed() { return s_Run == nullptr; }
