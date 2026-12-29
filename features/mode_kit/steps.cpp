// The steps of the modes, the script functions that pass them on, and the way to other maps.
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <algorithm>
#include <map>
#include <memory>

#include "../framework/kit.h"
#include "../framework/mode.h"
#include "../framework/package.h"
#include "../framework/scripts.h"
#include "as/context.h"
#include "as/handle.h"
#include "as/manager.h"
#include "as/register.h"
#include "as/string.h"
#include "encore/open_world.h"
#include "fs/elf_file.h"
#include "fs/manager.h"
#include "fs/memory.h"
#include "hid/manager.h"
#include "kit.h"
#include "mode_kit/story.h"
#include "msg/lms.h"
#include "msg/tag.h"
#include "msg/text_writer.h"
#include "nn/swkbd/swkbd_Api.h"
#include "pcc/story_events.h"
#include "port/open_world.h"
#include "pouch/pouch.h"
#include "wld/fld/gmap/gmap.h"
#include "wld/fld/gmap/manager.h"
#include "wld/fld/manager.h"
#include "wld/fld/maplink/manager.h"
#include "wld/fld/npc/manager.h"
#include "wld/fld/npc/npc.h"
#include "wld/fld/state.h"

namespace pce {
namespace modes {
namespace {

namespace maplink = wld::fld::maplink;

/** What a script does next; talk.as and the modes' scripts know these numbers. */
enum StepKind {
    STEP_END = 0,
    STEP_SCREEN = 1,   // show the message, and tell the chosen row
    STEP_FRAME = 2,    // ask again on the next frame
    STEP_RELEASE = 3,  // let Mario walk
    STEP_STOP = 4,     // stop him
    STEP_CALL = 5,     // call the function modes::GetFunction() of the feature's own script
};

struct Step {
    enum Kind { NONE, SAY, ASK, WAIT, CALL } kind = NONE;
    std::string text;
    std::vector<std::string> rows;
    std::string back;
    size_t first = 0;  // the first row that is shown
    int cursor = 0;
    Next next;
    std::function<void(int)> choose;
    std::function<bool()> isDone;
    bool canWalk = false;
};
Step s_Step;
bool s_IsWalking = false;

std::string s_BattleId;
std::function<void(bool)> s_BattleNext;

Next s_TalkStart;
as::ScriptHandle s_TalkScript, s_FigureScript;
as::ContextHandle s_TalkContext;

/** Mario is on another map than the one the mode began on. */
bool s_IsAway = false;
/** Frames in a row that he has been on that map since the mode ended. */
int s_AwayFrames = 0;

std::vector<std::function<void()>> s_AfterMode;
std::map<std::string, std::string> s_ScriptValues;
bool s_IsFree = false;
const int STOP_FRAMES = 45;  // how long L and R are held to stop
/** Frames in a row that L and R have been held, and since they were let go. */
int s_StopFrames = 0, s_ReleasedFrames = 0;
bool s_WasFree = false;

/** The scripts that RunScript has started, by their files. */
struct Runner {
    as::ScriptHandle script;
    as::ContextHandle context;
};
std::map<std::string, Runner> s_Runners;

bool IsRunning(const as::ContextHandle& handle) {
    const as::Context* context = handle.get();
    return context != nullptr && context->m_State == as::Context::STATE_RUNNING;
}

struct ModeEntry {
    std::string id;
    void (*start)();
};
std::vector<ModeEntry>& GetModes() {
    static std::vector<ModeEntry> s_Modes;
    return s_Modes;
}

// The game's list has room for six rows. The last is always "Back"; a longer list also has "More".
const size_t SCREEN_ROWS = 6;
size_t GetShownRows() { return s_Step.rows.size() < SCREEN_ROWS ? s_Step.rows.size() : SCREEN_ROWS - 2; }

/** The tag that opens a list with the lines of the text MODE_KIT_ROWS. */
std::u16string MakeListTag(s32 count, s32 cursor) {
    const std::u16string label = u"MODE_KIT_ROWS";
    const u16 labelSize = static_cast<u16>(label.size() * sizeof(char16_t));
    const s32 numbers[] = {count - 1, cursor};
    std::u16string tag;
    for (const u16 part : {static_cast<u16>(LMS_CHAR_TAG), msg::TAG_GROUP_CONTROL, msg::TAG_SELECT,
                           static_cast<u16>(sizeof(labelSize) + labelSize + sizeof(numbers)), labelSize}) {
        tag.push_back(static_cast<char16_t>(part));
    }
    tag += label;
    tag.append(reinterpret_cast<const char16_t*>(numbers), sizeof(numbers) / sizeof(char16_t));
    return tag;
}

void PrepareScreen() {
    std::u16string text = MakePages(s_Step.text);
    if (s_Step.kind == Step::ASK) {
        const size_t shown = std::min(GetShownRows(), s_Step.rows.size() - s_Step.first);
        std::u16string rows;
        for (size_t i = 0; i < shown; i++) {
            rows += features::ToWide(s_Step.rows[s_Step.first + i]) + u"\n";
        }
        size_t count = shown + 1;
        if (GetShownRows() < s_Step.rows.size()) {
            rows += features::ToWide(GetText("MODE_KIT_MORE")) + u"\n";
            count++;
        }
        rows += features::ToWide(GetText(s_Step.back));
        features::SetText("MODE_KIT_ROWS", rows);
        text += MakeListTag(static_cast<s32>(count), s_Step.cursor);
        fprintf(stderr, "[kit] asks: %s\n", s_Step.text.c_str());
    } else {
        fprintf(stderr, "[kit] says: %s\n", s_Step.text.c_str());
    }
    features::SetText("MODE_KIT_SCREEN", text);
}

// ---------------------------------------------------------------------------------------------------------------------
// The script functions, in the namespace "modes"
// ---------------------------------------------------------------------------------------------------------------------

/** The first step of the mode that is on. */
void ScriptBegin(const as::string& id) {
    as::Context::current()->done();
    s_Step = Step();
    s_BattleId.clear();
    s_BattleNext = nullptr;
    s_IsWalking = false;
    for (const ModeEntry& mode : GetModes()) {
        if (mode.id == id.c_str()) {
            mode.start();
            return;
        }
    }
    fprintf(stderr, "[kit] no mode %s\n", id.c_str());
}

s32 ScriptNext() {
    as::Context::current()->done();
    const bool willStop = s_Step.kind == Step::WAIT ? s_Step.canWalk != s_IsWalking : s_IsWalking;
    if (willStop && features::GetPlayer() == nullptr) {
        return STEP_FRAME;  // he has walked out of the map: nobody to stop or let go until the next one is there
    }
    if (s_Step.kind == Step::WAIT) {
        if (s_Step.canWalk != s_IsWalking) {
            s_IsWalking = s_Step.canWalk;
            return s_IsWalking ? STEP_RELEASE : STEP_STOP;
        }
        if (!s_Step.isDone()) {
            return STEP_FRAME;
        }
        const Next next = std::move(s_Step.next);
        s_Step = Step();
        if (next) {
            next();
        }
        return STEP_FRAME;
    }
    if (s_IsWalking) {
        s_IsWalking = false;
        return STEP_STOP;
    }
    if (s_Step.kind == Step::NONE) {
        return STEP_END;
    }
    if (s_Step.kind == Step::CALL) {
        return STEP_CALL;
    }
    PrepareScreen();
    return STEP_SCREEN;
}

/** The player has read the screen, and chose `row` if it had a list. */
void ScriptChoose(s32 row) {
    as::Context::current()->done();
    Step step = std::move(s_Step);
    s_Step = Step();
    if (step.kind == Step::SAY || step.kind == Step::CALL) {
        if (step.next) {
            step.next();
        }
        return;
    }
    if (step.kind != Step::ASK) {
        return;
    }
    const size_t limit = step.rows.size() < SCREEN_ROWS ? step.rows.size() : SCREEN_ROWS - 2;
    const size_t shown = std::min(limit, step.rows.size() - step.first);
    if (row >= 0 && static_cast<size_t>(row) < shown) {
        step.choose(static_cast<int>(step.first) + row);
    } else if (limit < step.rows.size() && static_cast<size_t>(row) == shown) {
        step.first = step.first + shown < step.rows.size() ? step.first + shown : 0;
        step.cursor = 0;
        s_Step = std::move(step);
    } else {
        step.choose(-1);
    }
}

as::string ScriptTakeBattle() {
    as::Context::current()->done();
    std::string battle;
    battle.swap(s_BattleId);
    return as::string(battle.c_str());
}

void ScriptEndBattle(bool isWon) {
    as::Context::current()->done();
    const std::function<void(bool)> next = std::move(s_BattleNext);
    s_BattleNext = nullptr;
    if (next) {
        next(isWon);
    }
}

as::string ScriptGetFunction() {
    as::Context::current()->done();
    return as::string(s_Step.text.c_str());
}

/** What C++ has left for the script under this name (SetScriptValue). */
as::string ScriptGet(const as::string& name) {
    as::Context::current()->done();
    return as::string(s_ScriptValues[name.c_str()].c_str());
}
f32 ScriptGetNumber(const as::string& name) {
    as::Context::current()->done();
    return static_cast<f32>(atof(s_ScriptValues[name.c_str()].c_str()));
}
void ScriptSet(const as::string& name, const as::string& value) {
    s_ScriptValues[name.c_str()] = value.c_str();
    as::Context::current()->done();
}

/** The character with this name is on the map and can be talked to. */
bool ScriptIsReady(const as::string& name) {
    as::Context::current()->done();
    const wld::fld::npc::Npc* npc = wld::fld::npc::g_Manager != nullptr ? wld::fld::npc::g_Manager->find(name.c_str()) : nullptr;
    return npc != nullptr && npc->m_StateReady;
}

as::RegisterNamespace s_Namespace("modes");
as::RegisterGlobalFunction s_IsReady("modes", asFUNCTION(ScriptIsReady), "bool IsReady(const string& name)");
as::RegisterGlobalFunction s_Begin("modes", asFUNCTION(ScriptBegin), "void Begin(const string& id)");
as::RegisterGlobalFunction s_NextStep("modes", asFUNCTION(ScriptNext), "int Next()");
as::RegisterGlobalFunction s_Choose("modes", asFUNCTION(ScriptChoose), "void Choose(int row)");
as::RegisterGlobalFunction s_TakeBattle("modes", asFUNCTION(ScriptTakeBattle), "string TakeBattle()");
as::RegisterGlobalFunction s_EndBattle("modes", asFUNCTION(ScriptEndBattle), "void EndBattle(bool isWon)");
as::RegisterGlobalFunction s_GetFunction("modes", asFUNCTION(ScriptGetFunction), "string GetFunction()");
as::RegisterGlobalFunction s_Get("modes", asFUNCTION(ScriptGet), "string Get(const string& name)");
as::RegisterGlobalFunction s_GetNumber("modes", asFUNCTION(ScriptGetNumber), "float GetNumber(const string& name)");
as::RegisterGlobalFunction s_Set("modes", asFUNCTION(ScriptSet), "void Set(const string& name, const string& value)");

// ---------------------------------------------------------------------------------------------------------------------

/** Mario is in the map and nothing takes him out of it yet. */
bool IsOnMap() {
    const wld::fld::StateManager* states = IsInGame() ? wld::fld::g_Manager->m_StateManager : nullptr;
    const maplink::Manager* links = maplink::g_Instance;
    return states != nullptr && states->m_Current != nullptr && states->m_Current->m_Id == wld::fld::STATE_FIELD_MAIN &&
           !wld::fld::g_Manager->isBattle() && links != nullptr && links->m_Step == maplink::Manager::STEP_FIELD &&
           (links->m_Flags & maplink::Manager::FLAG_EXIT) == 0;
}

/**
 * The entrance to arrive at: `entrance`, or the map's first for "". Nothing if there is no such map or entrance. The game
 * itself would put Mario to where the last save was made, on whatever map, or stop at a null name.
 */
std::string FindEntrance(const std::string& map, const std::string& entrance) {
    if (wld::fld::gmap::FindMapDataByName(map.c_str()) == nullptr) {
        fprintf(stderr, "[kit] there is no map %s\n", map.c_str());
        return "";
    }
    if (!entrance.empty() && entrance[0] == '*') {
        return entrance;  // "*x,y,z,angle", as a save has it
    }
    const std::string path = "contents:/data/map/" + map + "/data_MapLink.elf";
    fs::ElfFile* file = fs::g_Manager->exists(path.c_str()) ? fs::g_Manager->openNow<fs::ElfFile>(path.c_str(), &fs::g_Memory) : nullptr;
    std::string found;
    const auto look = [&](const maplink::MapLinkData* links) {
        for (u32 i = 0; links != nullptr && i < links->m_Count && found.empty(); i++) {
            const char* name = links->m_Links[i].m_Name;
            if (name != nullptr && (entrance.empty() || entrance == name)) {
                found = name;
            }
        }
    };
    look(maplink::FindMapLinks(file, map.c_str()));
    if (!entrance.empty() && wld::fld::g_Manager->m_CommonElf.get() != nullptr) {
        look(maplink::FindMapLinks(wld::fld::g_Manager->m_CommonElf->m_File, "cmn"));  // those every map has, for events of the story
    }
    if (file != nullptr) {
        file->m_Manager->release(file);
    }
    if (found.empty()) {
        fprintf(stderr, "[kit] %s has no entrance %s\n", map.c_str(), entrance.c_str());
    }
    return found;
}

/** Leaves the map as an event of the story does, by a link of our own. */
bool Leave(const std::string& map, const std::string& wanted) {
    const std::string entrance = FindEntrance(map, wanted);
    if (entrance.empty()) {
        return false;
    }
    const std::string here = pouch::g_PouchData->mapName;
    maplink::LinkData data = {};
    data.m_Map = here.c_str();
    data.m_Name = "mode_kit";
    data.m_NextMap = map.c_str();
    data.m_NextName = entrance.c_str();
    data.m_ForceChange = true;
    data.m_PlayerKind = "マリオ";
    data.m_Kind = "イベント";
    data.m_Locate = data.m_ExitFadeOut = data.m_NextFadeIn = data.m_DirSub = "";
    data.m_DokanLobj = data.m_DokanAnim = data.m_DokanCamera = "";
    data.m_GoalLocate = data.m_EnterLocate = data.m_Dir = data.m_EnterFunc = data.m_ExitFunc = "none";
    data.m_OnOff = "OFF";
    maplink::Manager* links = maplink::g_Instance;
    if (maplink::LinkNode* old = links->find(data.m_Name)) {
        old->m_NextMap = map;
        old->m_NextName = entrance;
    } else {
        links->addLink(data);
    }
    links->exitEvent(wld::fld::g_Manager->m_GmapManager->getGmap(), data.m_Name, maplink::Manager::EXIT_EVENT_PRIORITY);
    return true;
}

void Update(bool isFree) {
    s_IsFree = isFree;
    // From the controller itself: the field's own copy of the buttons rests while the ring of partners is open, which L opens.
    const u64 buttons = hid::g_Manager != nullptr ? hid::g_Manager->m_PadHold : 0;
    if ((buttons & (hid::PAD_L | hid::PAD_ZL)) != 0 && (buttons & (hid::PAD_R | hid::PAD_ZR)) != 0) {
        s_StopFrames++;
        s_ReleasedFrames = 0;
    } else if (s_StopFrames <= STOP_FRAMES || s_WasFree || ++s_ReleasedFrames > 150) {
        // (Mario is not free before the ring has closed: until then it counts as held for those who wait for him.)
        s_StopFrames = 0;
    }
    s_WasFree = isFree;
    // A mode's script needs it as soon as the mode begins.
    static bool s_IsLoaded = false;
    if (!s_IsLoaded && IsInGame()) {
        s_IsLoaded = true;
        if (features::FindPackage("mode_kit") != nullptr) {  // the player may have only some of the packages
            s_TalkScript = features::LoadScript("mode_kit/talk.as");
            s_FigureScript = features::LoadScript("mode_kit/figure.as");
        }
    }
    // On the title there is no file that could get anything.
    if (!IsInGame()) {
        s_AfterMode.clear();
    }
    static bool s_WasOn = false;
    if (features::IsModeOn()) {
        s_AwayFrames = 0;
        s_WasOn = true;
        return;
    }
    if (s_WasOn) {
        // What a mode that was left in the middle had still to do.
        s_WasOn = false;
        s_Step = Step();
        s_IsWalking = false;
        s_BattleId.clear();
        s_BattleNext = nullptr;
    }
    // The player's file is back already, so that his own map is as he left it. If the game is on its way to a map by
    // itself, there is nothing to do.
    if (s_IsAway) {
        if (!IsOnMap()) {
            s_IsAway = false;
        } else if (++s_AwayFrames > 30) {
            s_IsAway = false;
            const std::string map = pouch::g_PouchData->mapName;
            // An entrance that all maps share isn't in the map's own list.
            if (!Leave(map, pouch::g_PouchData->beroName)) {
                Leave(map, "");
            }
            return;
        }
        return;
    }
    if (isFree && !s_AfterMode.empty()) {
        const std::vector<std::function<void()>> functions = std::move(s_AfterMode);
        s_AfterMode.clear();
        for (const auto& function : functions) {
            function();
        }
    }
    if (IsRunning(s_TalkContext)) {
        return;
    }
    s_TalkContext = as::ContextHandle();
    if (s_TalkStart && isFree) {
        const Next start = std::move(s_TalkStart);
        s_TalkStart = nullptr;
        s_Step = Step();
        s_IsWalking = false;
        if (s_TalkScript.get() != nullptr) {
            start();
            s_TalkContext = as::g_Manager->createNamedContext("mode_kit", s_TalkScript, "void mode_kit::main()", 0, 0, as::CONTEXT_MAIN_THREAD);
        }
    }
}
FrameFunction s_Update(Update);

}  // namespace

Mode::Mode(const char* id, void (*start)()) { GetModes().push_back({id, start}); }

void Say(const std::string& text, Next next) {
    s_Step = Step();
    s_Step.kind = Step::SAY;
    s_Step.text = text;
    s_Step.next = std::move(next);
}

void Ask(const std::string& text, const std::vector<std::string>& rows, std::function<void(int)> next, const std::string& backLabel,
         int cursor) {
    s_Step = Step();
    s_Step.kind = Step::ASK;
    s_Step.text = text;
    s_Step.rows = rows;
    s_Step.back = backLabel;
    s_Step.choose = std::move(next);
    const size_t limit = GetShownRows();
    if (cursor > 0 && static_cast<size_t>(cursor) < rows.size() && limit != 0) {
        s_Step.first = cursor / limit * limit;
        s_Step.cursor = static_cast<int>(cursor % limit);
    }
}

void Fight(const std::string& battle, std::function<void(bool)> next) {
    s_BattleId = battle;
    s_BattleNext = std::move(next);
}

void Call(const std::string& function, Next next) {
    s_Step = Step();
    s_Step.kind = Step::CALL;
    s_Step.text = function;
    s_Step.next = std::move(next);
}

void ShowFigure(const std::string& model, Next next) {
    SetScriptValue("figure.model", model);
    Call("mode_kit_figure::show", std::move(next));
}
void TurnFigure(Next next) { Call("mode_kit_figure::turn", std::move(next)); }
void BowFigure(Next next) { Call("mode_kit_figure::bow", std::move(next)); }
void HideFigure(Next next) { Call("mode_kit_figure::hide", std::move(next)); }
void OpenShow(Next next) { Call("mode_kit_figure::open_show", std::move(next)); }
void CloseShow(const std::vector<std::string>& models, Next next) {
    size_t index = 0;
    for (const std::string& model : models) {
        SetScriptValue("figure.cast" + std::to_string(index++), model);
    }
    SetScriptValue("figure.cast" + std::to_string(index), "");
    Call("mode_kit_figure::close_show", std::move(next));
}

void SetScriptValue(const std::string& name, const std::string& value) { s_ScriptValues[name] = value; }
std::string GetScriptValue(const std::string& name) { return s_ScriptValues[name]; }

bool RunScript(const std::string& file, const std::string& function) {
    Runner& runner = s_Runners[file];
    if (IsRunning(runner.context)) {
        return false;
    }
    if (runner.script.get() == nullptr) {
        runner.script = features::LoadScript(file);
    }
    if (runner.script.get() == nullptr) {
        return false;
    }
    runner.context = as::g_Manager->createNamedContext("mode_kit_runner", runner.script, ("void " + function + "()").c_str(), 0, 0, as::CONTEXT_MAIN_THREAD);
    return true;
}

bool IsInMode() { return features::IsModeOn(); }
bool IsFree() { return s_IsFree; }
bool IsStopHeld() { return s_StopFrames > STOP_FRAMES; }
void AfterMode(std::function<void()> function) { s_AfterMode.push_back(std::move(function)); }

void WaitFor(std::function<bool()> isDone, Next next, bool canWalk) {
    s_Step = Step();
    s_Step.kind = Step::WAIT;
    s_Step.isDone = std::move(isDone);
    s_Step.next = std::move(next);
    s_Step.canWalk = canWalk;
}

void GoTo(const std::string& map, const std::string& entrance, std::function<void(bool)> next) {
    auto phase = std::make_shared<int>(0);
    // Leaving has to wait until the map runs, and the arrival until Mario has walked in.
    WaitFor(
        [=] {
            if (*phase == 0 && IsOnMap()) {
                *phase = Leave(map, entrance) ? 1 : 3;
                s_IsAway = s_IsAway || (*phase == 1 && features::IsModeOn());
            } else if (*phase == 1 && !IsOnMap()) {
                *phase = 2;
            } else if (*phase == 2 && IsOnMap()) {
                *phase = 4;
            }
            return *phase >= 3;
        },
        [=] { next(*phase == 4); }, false);
}

void Talk(Next start) { s_TalkStart = std::move(start); }
bool IsTalking() { return s_TalkStart != nullptr || s_TalkContext.get() != nullptr; }

std::string AskText(const std::string& header, int maximum) {
    nn::swkbd::ShowKeyboardArg arg;
    nn::swkbd::InitializeKeyboardConfig(&arg.keyboardConfig);
    nn::swkbd::MakePreset(&arg.keyboardConfig, nn::swkbd::Preset_Default);
    arg.keyboardConfig.textMinLength = 0;
    arg.keyboardConfig.textMaxLength = maximum;
    arg.keyboardConfig.isUseUtf8 = true;
    arg.keyboardConfig.isPredictionEnabled = false;
    arg.keyboardConfig.keyboardMode = nn::swkbd::KeyboardMode_Alphabet;
    const std::u16string wide = features::ToWide(header);
    nn::swkbd::SetHeaderText(&arg.keyboardConfig, wide.c_str());
    std::vector<char> work(nn::swkbd::GetRequiredWorkBufferSize(false));
    arg.workBuf = work.data();
    arg.workBufSize = work.size();
    std::vector<char> typed(nn::swkbd::GetRequiredStringBufferSize());
    nn::swkbd::String text = {typed.data(), typed.size()};
    return nn::swkbd::ShowKeyboard(&text, arg).IsSuccess() ? std::string(typed.data()) : std::string();
}

int GetStory() {
    // Two events are this version's alone (STG6_49_00, STG6_71_01): they count as the ones before them, whose names are
    // theirs without the last part.
    std::string name = pouch::g_PouchData->gswEvent;
    while (!name.empty()) {
        const int number = FindStory(name);
        if (number >= 0) {
            return number;
        }
        const size_t end = name.find_last_of('_');
        name.resize(end == std::string::npos ? 0 : end);
    }
    return 0;
}

bool HasReached(int step) { return pce_IsOpenWorld() ? portStoryReached(step) != 0 : GetStory() >= step; }
bool HasReached(const std::string& event) { return HasReached(FindStory(event)); }

int FindStory(const std::string& name) {
    for (const pcc::story::StoryEvent& event : pcc::story::STORY_EVENTS) {
        if (name == event.name) {
            return event.number;
        }
    }
    return -1;
}

void SetStory(int number) {
    for (const pcc::story::StoryEvent& event : pcc::story::STORY_EVENTS) {
        if (event.number == number) {
            strcpy(pouch::g_PouchData->gswEvent, event.name);
            return;
        }
    }
    fprintf(stderr, "[kit] no story event %d\n", number);
}

}  // namespace modes
}  // namespace pce
