// The host's scenes and talks, seen by everybody of the shared adventure who is in his map: they stand still, their camera
// is where his is, and what is said opens in their own game's windows, from their own copy of the text. The pages turn when
// his do, and the cursor of a choice goes where he puts it. When his Mario can walk again, theirs can. (Paper Cut:
// docs/STATE_SYNC.md, "scenes together".)
//
// Told is what the game's window functions were asked for (told_scenes.h), so that a window here is made as the host's was.
// The scene itself runs in his game alone; its people move here as online_room.cpp tells them. One who is in a scene of his
// own sees that one to its end.
#include "online_scene.h"
#include "online_seats.h"
#include "wld/fld/party/manager.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

#include <algorithm>
#include <deque>
#include <map>
#include <string>
#include <typeinfo>
#include <utility>
#include <vector>

#include "as/context.h"
#include "as/handle.h"
#include "as/manager.h"
#include "as/register.h"
#include "encore/told_scenes.h"
#include "fade/fade.h"
#include "framework/mode.h"
#include "framework/package.h"
#include "framework/scripts.h"
#include "gfx/cam/viewproj.h"
#include "mem/manager.h"
#include "msg/manager.h"
#include "msg/message.h"
#include "online/online.h"
#include "port/tr.h"
#include "tool_kit/pad.h"
#include "tool_kit/tools.h"
#include "ui/hud/message_window.h"
#include "ui/hud/selector.h"
#include "wld/fld/manager.h"
#include "wld/fld/maplink/manager.h"
#include "wld/fld/npc/npc.h"
#include "wld/fld/party/party.h"
#include "wld/fld/player/player.h"
#include "wld/fld/state.h"
#include "wld/manager.h"
#include "wld/gfx_obj.h"

namespace pce {
namespace online {
namespace {

namespace fld = ::wld::fld;
using ui::hud::MessageWindow;
using ui::hud::Selector;


enum Step : u8 {
    STEP_VIEW = 1,  // the scene is on, and where its camera is
    STEP_PRINT,
    STEP_ADD,
    STEP_GO_ON,     // a text that had stopped prints on
    STEP_SELECT,
    STEP_KEYS,      // how often a window's text has been read on
    STEP_CHOICE,    // the cursor, and whether it has decided
    STEP_CLOSED,    // a window is gone
    STEP_END,
    STEP_FADE,      // the picture goes dark or gets the bars of a scene, or loses them
    STEP_RIDE,      // the host's camera outside of scenes, for those who play somebody in his game
    STEP_SPEAK,     // a text in a window of the messages' own (script/msg.cpp), not one of the ten of the HUD
};

const double SCENE_SECONDS = 0.5;  // Mario has to stand so long before a scene without words counts as one
const double RIDE_SECONDS = 0.05;
const double VIEW_SECONDS = 0.1, VIEW_LOST_SECONDS = 3.0;
const double BARS_SECONDS = 1.0;
const double CLOSE_SECONDS = 1.5;  // a window that is behind the host's has so long to end by itself
const s32 END_FRAMES = 6;          // between two of a scene's stops
const f32 VIEW_EASE = 0.3f, VIEW_JUMP = 25.0f;
const int WINDOWS = ui::hud::MESSAGE_WINDOW_COUNT;

struct View {
    f32 eye[3] = {}, at[3] = {}, up[3] = {0.0f, 1.0f, 0.0f};
};

struct Choice {
    s32 row = 0, cursor = 0;
    bool isDecided = false;

    bool operator==(const Choice& other) const { return row == other.row && cursor == other.cursor && isDecided == other.isDecided; }
};

// --- The host's side ---
struct Told {
    bool isOpen = false, isIdle = false, isAdded = false;
    u32 keys = 0, saidKeys = 0;
};
Told s_Told[WINDOWS];
// What a window was asked for before Mario stood: a person begins to speak a moment earlier. It is told once he does.
std::vector<std::pair<Step, Writer>> s_Held;

// The messages that have no window of the HUD are told by numbers from here on.
const int FIRST_FREE = 100, FREE_NUMBERS = 100;
struct Spoken {
    const msg::Message* message;
    std::string label;
    int window;
    u32 keys = 0, saidKeys = 0;
};
std::vector<Spoken> s_Spoken;
int s_NextFree = 0;
bool s_IsOn = false;           // this player's scene is told
double s_StoppedAt = 0.0;      // Mario stands since; 0: he can walk
s32 s_FreeFrames = 0;
double s_ViewAt = 0.0, s_BarsAt = 0.0;
const Selector* s_LastChoice = nullptr;
u32 s_Choices = 0;
Choice s_SaidChoice;

// --- The others' side ---
struct Event {
    Step step;
    int window;
    Bytes bytes;
};
struct Shown {
    s32 window = -1;  // this game's
    msg::Message* message = nullptr;  // or a message with no window of the HUD
    bool isChoice = false;
    u32 keys = 0, passed = 0;
    bool isClosed = false;  // for the host
    double closedAt = 0.0;
};
std::deque<Event> s_Events;
std::map<int, Shown> s_Shown;  // by the host's window
int s_From = -1;               // whose scene is on
double s_HeardAt = 0.0;
bool s_IsWatching = false;     // and seen here
bool s_IsRiding = false;       // this player plays somebody in the host's game (online_seats.cpp)
bool s_IsRideOn = false;       // and the script that stops his own Mario runs
bool s_IsAsked = false;        // the script that stops Mario has been started
View s_Target, s_View;
bool s_HasView = false;
std::map<u32, Choice> s_HeardChoices;
const Selector* s_ShownChoice = nullptr;
u32 s_ShownChoices = 0;
bool s_HasFade[fade::Manager::CHANNEL_COUNT] = {};  // of the host's
std::string s_WaitingBars;     // the bars of his scene, until it is seen here

/** The bars of a scene over the picture, which goes "out" with them; null: none. */
const fade::Fade* GetBars() {
    const fade::Fade* const bars = fade::g_Manager != nullptr ? fade::g_Manager->m_Fades[fade::CH_Cinema] : nullptr;
    return bars != nullptr && bars->m_Name.find("cinema_out_") != std::string::npos ? bars : nullptr;
}

/** A scene that a room begins with runs before Mario has come in for good. He stands at every entrance for a moment, so there it takes
 * words or the bars to be one. */
bool IsSceneOfEntrance() {
    return s_IsOn || !s_Held.empty() || !s_Spoken.empty() || GetBars() != nullptr ||
           std::any_of(std::begin(s_Told), std::end(s_Told), [](const Told& one) { return one.isOpen; });
}

fld::player::Player* GetStopped() {
    const fld::Manager* const field = fld::g_Manager;
    fld::player::Player* const mario = tools::GetMario();
    const bool isField = tools::IsInGame() && !tools::IsLoadingMap() && !tools::IsInBattle() && field != nullptr && mario != nullptr &&
                         field->m_StateManager != nullptr && field->m_StateManager->m_Current != nullptr &&
                         field->m_StateManager->m_Current->m_Id == fld::STATE_FIELD_MAIN && field->m_MaplinkManager != nullptr &&
                         (field->m_MaplinkManager->m_Step == fld::maplink::Manager::STEP_FIELD ||
                          (field->m_MaplinkManager->m_Step == fld::maplink::Manager::STEP_ENTER && IsSceneOfEntrance()));
    return isField && mario->m_StopWait != nullptr && mario->m_StopWait->isStop() ? mario : nullptr;
}

/** The stops of this program's own pages, which are nobody else's business. */
bool IsOwnPage(const std::string& name) {
    static const char* const OWN[] = {"adventure_notice", "badge_draft", "controllers", "game_ui",      "item_wheel", "list_window", "menu",
                                      "mode",             "mode_kit",    "pages",       "paper_cut_items", "shared",  "tools",       "online_scene"};
    return std::any_of(std::begin(OWN), std::end(OWN), [&](const char* one) { return name == one; });
}

bool IsTeller() { return IsTogether() && IsWorldShared() && GetRoom().isHost() && !features::IsModeOn(); }
bool CanTell() { return IsTeller() && GetStopped() != nullptr && !IsOwnPage(GetStopped()->m_StopWait->name); }

void Say(Step step, const Writer& rest, bool isReliable = true) {
    Writer writer;
    writer.put(step).text(GetMapName());
    writer.bytes.insert(writer.bytes.end(), rest.bytes.begin(), rest.bytes.end());
    GetRoom().send(MESSAGE_SCENE, writer.bytes, EVERYONE, isReliable);
}

const ::gfx::cam::View* GetView() {
    return ::g_Wld != nullptr && ::g_Wld->m_GfxObj != nullptr && ::g_Wld->m_GfxObj->m_Camera3d != nullptr ? ::g_Wld->m_GfxObj->m_Camera3d->m_View
                                                                                                         : nullptr;
}

void SayView(bool isReliable, Step step = STEP_VIEW) {
    const ::gfx::cam::View* const view = GetView();
    if (view == nullptr) {
        return;
    }
    Writer writer;
    for (const math::Vec3& place : {math::Vec3(view->m_Eye), math::Vec3(view->m_At), math::Vec3(view->m_Up)}) {
        writer.put<f32>(place.get_x()).put<f32>(place.get_y()).put<f32>(place.get_z());
    }
    Say(step, writer, isReliable);
}

void Begin() {
    if (!s_IsOn) {
        s_IsOn = true;
        s_FreeFrames = 0;
        s_BarsAt = 0.0;
        fprintf(stderr, "[online] scene: the others see this one\n");
        SayView(true);
        for (const auto& [step, writer] : s_Held) {
            Say(step, writer);
        }
        s_Held.clear();
    }
}

void SayOrHold(Step step, const Writer& writer) {
    if (CanTell()) {
        Begin();
    }
    if (s_IsOn) {
        Say(step, writer);
    } else {
        s_Held.push_back({step, writer});
    }
}

/** Somebody spoke while Mario went on: nobody's scene. */
void DropHeld() {
    bool isOpen = !s_Spoken.empty();
    for (int i = 0; i < WINDOWS && ui::hud::g_MessageWindowManager != nullptr; i++) {
        s_Told[i].isOpen = s_Told[i].isOpen && ui::hud::g_MessageWindowManager->m_Windows[i].m_Owner != nullptr;
        isOpen = isOpen || s_Told[i].isOpen;
    }
    if (!isOpen) {
        s_Held.clear();
    }
}

void ForgetTold() {
    s_IsOn = false;
    s_Held.clear();
    s_Spoken.clear();
    s_StoppedAt = 0.0;
    s_LastChoice = nullptr;
    s_Choices = 0;
    s_SaidChoice = Choice();
    for (Told& told : s_Told) {
        told = Told();
    }
}

/** A character of the map by the name that the host's has: a person, a partner or Mario. */
wld::chr::Chr* FindSpeaker(const std::string& name) {
    if (name.empty() || fld::g_Manager == nullptr) {
        return nullptr;
    }
    if (wld::chr::Chr* const party = fld::party::GetHandle(name.c_str(), fld::party::PartyHandle()).get()) {
        return party;
    }
    if (wld::chr::Chr* const npc = fld::npc::GetHandle(name.c_str(), fld::npc::NpcHandle()).get()) {
        return npc;
    }
    fld::player::Player* const mario = tools::GetMario();
    return mario != nullptr && name == mario->m_Name ? mario : nullptr;
}

void PutValues(Writer* writer, const msg::Value* values);
void PutLabel(Writer* writer, const char* label);

/** The choice that is up, in a window of its own or in a text. */
const Selector* FindChoice() {
    const Selector* found = nullptr;
    if (ui::hud::g_MessageWindowManager != nullptr) {
        for (const MessageWindow& window : ui::hud::g_MessageWindowManager->m_Windows) {
            found = (window.m_Flags & MessageWindow::FLAG_OPEN) != 0 && window.m_Selector != nullptr && window.m_Selector->m_Opened ? window.m_Selector : found;
        }
    }
    if (msg::g_Manager != nullptr) {
        for (const msg::Message& message : msg::g_Manager->m_Messages) {
            found = message.m_Selector != nullptr && message.m_Selector->m_Opened ? message.m_Selector : found;
        }
    }
    return found;
}

/** The host: what has changed in the told windows since the last frame. */
void TellWindows() {
    for (int i = 0; i < WINDOWS && ui::hud::g_MessageWindowManager != nullptr; i++) {
        Told& told = s_Told[i];
        if (!told.isOpen) {
            continue;
        }
        const MessageWindow& window = ui::hud::g_MessageWindowManager->m_Windows[i];
        if (told.keys != told.saidKeys) {
            told.saidKeys = told.keys;
            Say(STEP_KEYS, Writer().put<u8>(static_cast<u8>(i)).put<u32>(told.keys));
        }
        const bool isIdle = window.m_Request == MessageWindow::REQUEST_IDLE;
        if (told.isIdle && !isIdle && !told.isAdded && window.m_Request == MessageWindow::REQUEST_CONTINUE) {
            Say(STEP_GO_ON, Writer().put<u8>(static_cast<u8>(i)));
        }
        told.isIdle = isIdle;
        told.isAdded = false;
        if (window.m_Owner == nullptr || window.m_Request >= MessageWindow::REQUEST_FORCE_CLOSE && window.m_Request <= MessageWindow::REQUEST_RELEASE) {
            told = Told();
            Say(STEP_CLOSED, Writer().put<u8>(static_cast<u8>(i)));
        }
    }
    const Selector* const choice = FindChoice();
    if (choice == nullptr) {
        s_LastChoice = nullptr;
        return;
    }
    const bool isNew = choice != s_LastChoice;
    s_Choices += isNew;
    s_LastChoice = choice;
    Choice now;
    now.row = choice->m_CursorRow;
    now.cursor = choice->m_Cursor;
    now.isDecided = choice->m_Answered;
    if (isNew || !(now == s_SaidChoice)) {
        s_SaidChoice = now;
        Say(STEP_CHOICE, Writer().put<u32>(s_Choices).put<s32>(now.row).put<s32>(now.cursor).put<u8>(now.isDecided));
    }
}

bool IsListed(const msg::Message* message) {
    return msg::g_Manager != nullptr && std::any_of(msg::g_Manager->m_Messages.begin(), msg::g_Manager->m_Messages.end(),
                                                    [message](const msg::Message& one) { return &one == message; });
}

/** The host: the messages that have come and gone. Small talk that passes over people's heads is nobody's scene. */
void TellMessages() {
    if (msg::g_Manager == nullptr || !IsTeller() || !tools::IsInGame() || tools::IsInBattle()) {
        return;
    }
    for (size_t i = 0; i < s_Spoken.size();) {
        Spoken& one = s_Spoken[i];
        if (IsListed(one.message) && one.label == one.message->m_Label) {
            if (s_IsOn && one.keys != one.saidKeys) {
                one.saidKeys = one.keys;
                Say(STEP_KEYS, Writer().put<u8>(static_cast<u8>(one.window)).put<u32>(one.keys));
            }
            i++;
            continue;
        }
        if (s_IsOn) {
            Say(STEP_CLOSED, Writer().put<u8>(static_cast<u8>(one.window)));
        }
        s_Spoken.erase(s_Spoken.begin() + i);
    }
    for (const msg::Message& message : msg::g_Manager->m_Messages) {
        const bool isKnown = std::any_of(s_Spoken.begin(), s_Spoken.end(), [&](const Spoken& one) { return one.message == &message; });
        if (isKnown || message.m_WindowIndex >= 0 || !message.m_OpenRequest ||
            message.m_Scene != g_Wld->m_GfxObj->m_Scenes[0].m_SceneObj2d || features::FindText(message.m_Label) != nullptr) {
            continue;
        }
        if (message.m_Toge.m_TargetChr.get() != nullptr && !s_IsOn && !CanTell()) {
            continue;  // people talking as he walks by
        }
        Spoken one = {&message, message.m_Label, FIRST_FREE + s_NextFree++ % FREE_NUMBERS};
        s_Spoken.push_back(one);
        const wld::chr::Chr* const speaker = message.m_Toge.m_TargetChr.get();
        Writer writer;
        writer.put<u8>(static_cast<u8>(one.window));
        PutLabel(&writer, message.m_Label);
        writer.text(speaker != nullptr ? speaker->m_Name : "").put<u8>(message.m_Toge.m_Visible).text(message.m_Holder).text(message.m_Voice);
        PutValues(&writer, message.m_Values.values);
        SayOrHold(STEP_SPEAK, writer);
    }
}

void UpdateHost() {
    static double s_RideAt = 0.0;
    if (HasRiders() && GetTime() >= s_RideAt && tools::IsInGame() && !tools::IsLoadingMap() && !tools::IsInBattle()) {
        s_RideAt = GetTime() + RIDE_SECONDS;
        SayView(false, STEP_RIDE);
    }
    TellMessages();
    const bool isStopped = CanTell();
    if (!isStopped) {
        s_StoppedAt = 0.0;
        if (s_IsOn && (++s_FreeFrames >= END_FRAMES || tools::IsInBattle() || tools::IsLoadingMap())) {
            fprintf(stderr, "[online] scene: over\n");
            Say(STEP_END, Writer());
            ForgetTold();
        } else if (!s_IsOn) {
            DropHeld();
        }
        return;
    }
    s_FreeFrames = 0;
    s_StoppedAt = s_StoppedAt == 0.0 ? GetTime() : s_StoppedAt;
    if (GetTime() - s_StoppedAt > SCENE_SECONDS || !s_Held.empty()) {
        Begin();
    }
    if (!s_IsOn) {
        return;
    }
    if (GetTime() >= s_ViewAt) {
        s_ViewAt = GetTime() + VIEW_SECONDS;
        SayView(false);
    }
    // The bars often come before the scene is one to tell of, or while the others still load the room: so they are told again and again.
    const fade::Fade* const bars = GetBars();
    if (bars != nullptr && GetTime() >= s_BarsAt) {
        s_BarsAt = GetTime() + BARS_SECONDS;
        Say(STEP_FADE, Writer().put<u8>(static_cast<u8>(fade::CH_Cinema)).put<s32>(300).put<f32>(0.0f).put<f32>(0.0f).put<f32>(0.0f).text(bars->m_Name));
    }
    TellWindows();
}

// --- What the others show ---

void PutValues(Writer* writer, const msg::Value* values) {
    for (int i = 0; i < 8; i++) {
        const msg::Value* const value = values != nullptr ? &values[i] : nullptr;
        const bool isNumber = value != nullptr && value->type != nullptr && *value->type == typeid(s32);
        const bool isText = value != nullptr && value->type != nullptr && *value->type == typeid(std::string);
        writer->put<u8>(isNumber ? 1 : isText ? 2 : 0);
        if (isNumber) {
            writer->put<s32>(value->intValue);
        } else if (isText) {
            writer->text(value->text);
        }
    }
}
void TakeValues(Reader* reader, msg::pm2::PrintValues* values) {
    for (int i = 0; i < 8; i++) {
        const u8 kind = reader->get<u8>();
        if (kind == 1) {
            values->values.values[i] = msg::Value(reader->get<s32>());
        } else if (kind == 2) {
            values->values.values[i] = msg::Value(reader->text().c_str());
        }
    }
}

void PutParam(Writer* writer, const msg::pm2::WindowParam& param) {
    PutValues(writer, param.values.values.values);
    for (int i = 0; i < 8; i++) {
        writer->put<u8>(param.selectable[i]).put<s32>(param.coins[i]).put<s32>(param.monte[i]);
    }
    writer->put<s32>(param.cursorDefault).put<s32>(param.cursorDisable).put<u8>(param.cancelPlusMinus).text(param.closeSE);
}
void TakeParam(Reader* reader, msg::pm2::WindowParam* param) {
    TakeValues(reader, &param->values);
    for (int i = 0; i < 8; i++) {
        param->selectable[i] = reader->get<u8>() != 0;
        param->coins[i] = reader->get<s32>();
        param->monte[i] = reader->get<s32>();
    }
    param->cursorDefault = reader->get<s32>();
    param->cursorDisable = reader->get<s32>();
    param->cancelPlusMinus = reader->get<u8>() != 0;
    param->closeSE = reader->text();
}

std::string TakeLabel(Reader* reader) {
    const Bytes label = reader->block();
    return std::string(label.begin(), label.end());
}
void PutLabel(Writer* writer, const char* label) {
    const std::string text = label != nullptr ? label : "";
    writer->block(Bytes(text.begin(), text.end()));
}

/** Whether this game has the text: another one's mods may have added it. A text that is sent as it is has to fit the game's place for it. */
bool HasText(const std::string& label, s32 kind) {
    const size_t MOST_BYTES = 0xa00;  // (g_HelpText)
    return (kind & 1) != 0 ? label.size() < MOST_BYTES : label.size() < sizeof(msg::Message::m_Label) && msg::g_Manager->getText(label.c_str()) != nullptr;
}

/** Whether one more window can open: the game writes in front of its table when all are in use. */
bool HasFreeWindow() {
    const auto* const manager = ui::hud::g_MessageWindowManager;
    return manager != nullptr && std::any_of(std::begin(manager->m_Windows), std::end(manager->m_Windows),
                                             [](const MessageWindow& window) { return (window.m_Flags & MessageWindow::FLAG_OPEN) == 0; });
}

/** What a window of a scene on the field can be asked for. In a battle a speaker is a number, which this is not. */
bool CanOpen(const std::string& label, s32 kind) { return (kind & msg::pm2::PRINT_BATTLE) == 0 && HasFreeWindow() && HasText(label, kind); }

MessageWindow* GetShownWindow(const Shown& shown) {
    MessageWindow* const window =
        shown.window >= 0 && ui::hud::g_MessageWindowManager != nullptr ? &ui::hud::g_MessageWindowManager->m_Windows[shown.window] : nullptr;
    return window != nullptr && window->m_Owner != nullptr ? window : nullptr;
}

/** Takes a window with a choice away: nobody asks for its answer here. */
void DropChoice(MessageWindow* window) {
    ui::hud::MessageWindowOwner** const owner = window->m_Owner;
    window->clearAll();
    if (owner != nullptr) {
        wld::WorkBlock* const block = ui::hud::WorkBlockOf(owner);
        mem::g_Manager->Free(block->ptr);
        block->ptr = nullptr;
        block->lifetime = wld::WORK_BLOCK_FREE;
    }
}

/** Lets a message go as the script that shows one does (script/msg.cpp's PrintWait). */
void CloseMessage(msg::Message* message) {
    message->m_StopOnFinish = true;  // the manager deletes it then
    message->m_OpenRequest = false;
    if (message->m_State >= msg::Message::STATE_READY) {
        message->m_State = msg::Message::STATE_CLOSE;
    } else {
        message->m_CloseRequest = true;
    }
}

void Speak(Reader* reader, Shown* made) {
    const std::string label = TakeLabel(reader), speaker = reader->text();
    const bool hasTail = reader->get<u8>() != 0;
    const std::string holder = reader->text(), voice = reader->text();
    msg::pm2::PrintValues values;
    TakeValues(reader, &values);
    if (!reader->isGood || label.empty() || label.size() >= sizeof(msg::Message::m_Label) || !HasText(label, 0)) {
        return;
    }
    msg::MessageParam param = {};
    param.clipScroll = true;
    param.label = label.c_str();
    param.scene = g_Wld->m_GfxObj->m_Scenes[0].m_SceneObj2d;
    if (wld::chr::Chr* const chr = FindSpeaker(speaker)) {
        param.speaker.assign(chr);
    }
    msg::Message* const message = new msg::Message(msg::g_Manager, param);
    msg::g_Manager->m_Messages.push_back(*message);
    message->m_Toge.m_Visible = hasTail && !speaker.empty();
    message->m_Holder = holder;
    message->m_Voice = voice;
    for (int i = 0; i < 8; i++) {
        message->m_Values.values[i] = values.values.values[i];
    }
    message->m_OpenRequest = true;
    made->message = message;
}

void Drop(const Shown& shown) {
    if (shown.message != nullptr) {
        if (IsListed(shown.message) && !shown.message->m_StopOnFinish) {
            CloseMessage(shown.message);
        }
        return;
    }
    MessageWindow* const window = GetShownWindow(shown);
    if (window == nullptr) {
        return;
    }
    if (shown.isChoice) {
        DropChoice(window);
    } else if (window->m_Request != MessageWindow::REQUEST_RELEASE) {
        window->m_Request = MessageWindow::REQUEST_FORCE_CLOSE;
    }
}

/** One word of the host's; false: it has to wait for the window that is there. */
bool Show(const Event& event) {
    const auto place = s_Shown.find(event.window);
    Shown* const shown = place != s_Shown.end() ? &place->second : nullptr;
    MessageWindow* const window = shown != nullptr ? GetShownWindow(*shown) : nullptr;
    Reader reader(event.bytes);
    if (event.step == STEP_SPEAK) {
        Shown made;
        Speak(&reader, &made);
        fprintf(stderr, "[online] scene: a message, %s\n", made.message != nullptr ? made.message->m_Label : "not shown");
        s_Shown[event.window] = made;
        return true;
    }
    if (shown != nullptr && shown->message != nullptr) {
        if (event.step == STEP_KEYS) {
            shown->keys = std::max(shown->keys, reader.get<u32>());
        } else if (event.step == STEP_CLOSED) {
            shown->isClosed = true;
            shown->closedAt = GetTime();
        }
        return true;
    }
    if (event.step == STEP_PRINT || event.step == STEP_SELECT) {
        if (window != nullptr) {
            shown->isClosed = true;
            shown->closedAt = shown->closedAt == 0.0 ? GetTime() : shown->closedAt;
            return false;
        }
        Shown made;
        const s32 kind = reader.get<s32>();
        const std::string label = TakeLabel(&reader);
        if (!reader.isGood) {
            return true;
        }
        if (event.step == STEP_PRINT) {
            const s32 index = reader.get<s32>();
            u32 toge = reader.get<u32>();
            math::Vec3 pos;
            const f32 x = reader.get<f32>(), y = reader.get<f32>(), z = reader.get<f32>();
            pos = math::Vec3(x, y, z);
            const std::string speaker = reader.text(), voice = reader.text(), talk = reader.text(), stay = reader.text();
            const f32 pan = reader.get<f32>();
            msg::pm2::PrintValues values;
            TakeValues(&reader, &values);
            if (reader.isGood && isfinite(x) && isfinite(y) && isfinite(z) && CanOpen(label, kind)) {
                s32 state = 0;
                msg::pm2::PrintCore(true, &made.window, &state, &toge, index, &pos, kind, label.c_str(), nullptr,
                                    speaker.empty() ? nullptr : speaker.c_str(), wld::chr::ChrHandle(), values, voice, talk, stay, pan);
            }
        } else {
            const s32 cursor = reader.get<s32>();
            const f32 x = reader.get<f32>(), y = reader.get<f32>(), z = reader.get<f32>();
            msg::pm2::WindowParam param;
            TakeParam(&reader, &param);
            if (reader.isGood && isfinite(x) && isfinite(y) && isfinite(z) && CanOpen(label, kind)) {
                const math::Vec3 pos(x, y, z);
                s32 result = 0;
                made.isChoice = true;
                msg::pm2::SelectCore(true, &made.window, &result, kind, label.c_str(), cursor, &param, &pos);
            }
        }
        fprintf(stderr, "[online] scene: %s, kind %d, in window %d%s\n", label.c_str(), kind, made.window, reader.isGood ? "" : ", cut short");
        if (made.window >= 0) {
            // What it reads on by has often come already.
            for (const Event& later : s_Events) {
                if (&later != &event && later.window == event.window && (later.step == STEP_PRINT || later.step == STEP_SELECT)) {
                    break;
                }
                if (later.window == event.window && later.step == STEP_KEYS) {
                    made.keys = std::max(made.keys, Reader(later.bytes).get<u32>());
                }
            }
        }
        s_Shown[event.window] = made;
        return true;
    }
    if (window == nullptr) {
        return true;  // (it was open before this game looked)
    }
    if (event.step == STEP_KEYS) {
        shown->keys = std::max(shown->keys, reader.get<u32>());
    } else if (event.step == STEP_CLOSED) {
        shown->isClosed = true;
        shown->closedAt = GetTime();
    } else if (event.step == STEP_ADD || event.step == STEP_GO_ON) {
        if ((window->m_Flags & MessageWindow::FLAG_BUSY) != 0) {
            return false;  // still at the text before
        }
        if (event.step == STEP_GO_ON) {
            ui::hud::ContinueMessage(shown->window);
            return true;
        }
        const s32 kind = reader.get<s32>();
        const std::string label = TakeLabel(&reader);
        msg::pm2::WindowParam param;
        TakeValues(&reader, &param.values);
        param.label = label.c_str();
        if (reader.isGood && HasText(label, kind)) {
            msg::pm2::AddInsertCore(true, &shown->window, (kind & 1) != 0, label.c_str(), &param);
        }
    }
    return true;
}

/** The host's scene may end while it is dark, as his map changes; here nothing would light the picture again. */
void EndFades() {
    for (u32 channel = 0; channel < fade::Manager::CHANNEL_COUNT; channel++) {
        if (s_HasFade[channel] && fade::g_Manager != nullptr && !fade::g_Manager->isBright(channel)) {
            fade::g_Manager->run(channel, channel == fade::CH_Cinema ? "cinema_in_2d" : "black_in", 200, math::Vec3());
        }
        s_HasFade[channel] = false;
    }
}

void ForgetShown(bool areWindowsThere) {
    EndFades();
    if (areWindowsThere) {
        for (const auto& one : s_Shown) {
            Drop(one.second);
        }
    }
    s_Shown.clear();
    s_Events.clear();
    s_HeardChoices.clear();
    s_ShownChoice = nullptr;
    s_ShownChoices = 0;
    s_From = -1;
    s_IsWatching = s_IsAsked = s_HasView = false;
    s_WaitingBars.clear();
}

/** Those who come late see what is open from the next window on. */
void DropClosedEvents() {
    for (size_t i = 0; i < s_Events.size();) {
        if (s_Events[i].step == STEP_CLOSED) {
            const int window = s_Events[i].window;
            size_t to = i;
            for (size_t k = 0; k <= to;) {
                if (s_Events[k].window == window) {
                    s_Events.erase(s_Events.begin() + k);
                    if (to == 0) {
                        break;
                    }
                    to--;
                } else {
                    k++;
                }
            }
            i = 0;
        } else {
            i++;
        }
    }
}

void UpdateGuest() {
    if (s_From < 0) {
        return;
    }
    if (GetTime() - s_HeardAt > VIEW_LOST_SECONDS || !IsWorldShared() || !tools::IsInGame() || tools::IsLoadingMap() || tools::IsInBattle()) {
        ForgetShown(tools::IsInGame() && !tools::IsLoadingMap());
        return;
    }
    if (!s_IsWatching) {
        DropClosedEvents();
        if (!s_IsAsked && (tools::IsFieldFree() || s_IsRideOn)) {
            static as::ScriptHandle& s_Script = *new as::ScriptHandle;
            if (s_Script.get() == nullptr) {
                s_Script = features::LoadScript("paper_cut/online_scene.as");
            }
            if (s_Script.get() == nullptr) {
                ForgetShown(false);
                return;
            }
            s_IsAsked = s_IsWatching = true;
            if (!s_WaitingBars.empty() && fade::g_Manager != nullptr && fade::g_Manager->findData(s_WaitingBars.c_str()) != nullptr) {
                s_HasFade[fade::CH_Cinema] = true;
                fade::g_Manager->run(fade::CH_Cinema, s_WaitingBars.c_str(), 300, math::Vec3());
            }
            s_WaitingBars.clear();
            s_HasView = false;
            fprintf(stderr, "[online] scene: sees that of player %d\n", s_From + 1);
            static uint32_t s_ToldBy = 0;  // once for each host is enough
            const uint32_t host = GetRoom().getPlayer(s_From).id;
            if (host != s_ToldBy) {
                s_ToldBy = host;
                tools::Notify(features::ToWide(portTr("Watching the other player's scene: you can move again once it's over.")));
            }
            if (!s_IsRideOn) {  // (else it runs already)
                as::g_Manager->createNamedContext("online_scene", s_Script, "void online_scene::Watch()", 0, 0, as::CONTEXT_MAIN_THREAD);
            }
        }
        return;
    }
    while (!s_Events.empty() && Show(s_Events.front())) {
        s_Events.pop_front();
    }
    for (auto it = s_Shown.begin(); it != s_Shown.end();) {
        if (msg::Message* const message = it->second.message) {
            const bool isThere = IsListed(message);
            if (isThere && !message->m_StopOnFinish) {
                const bool isLate = it->second.isClosed && GetTime() - it->second.closedAt > CLOSE_SECONDS;
                if (message->isTextEnd() || isLate) {
                    CloseMessage(message);
                } else if (message->m_State == msg::Message::STATE_IDLE) {
                    message->m_State = msg::Message::STATE_PRINT;
                }
            }
            it = isThere ? std::next(it) : s_Shown.erase(it);
            continue;
        }
        MessageWindow* const window = GetShownWindow(it->second);
        if (window != nullptr && it->second.isChoice && (window->m_Flags & MessageWindow::FLAG_BUSY) == 0) {
            DropChoice(window);  // decided, as the host's
        } else if (window != nullptr && it->second.isClosed && GetTime() - it->second.closedAt > (it->second.passed < it->second.keys ? CLOSE_SECONDS : 0.3)) {
            Drop(it->second);
        }
        it = window == nullptr ? s_Shown.erase(it) : std::next(it);
    }
}

/** Begins and ends the script that holds Mario, which a scene has one of as well. */
void UpdateRide() {
    wld::fld::player::Player* const mario = tools::GetMario();
    if (mario == nullptr || tools::IsLoadingMap() || tools::IsInBattle()) {
        s_IsRideOn = false;
        return;
    }
    if (s_IsRiding && !s_IsRideOn && !s_IsWatching && tools::IsFieldFree()) {
        static as::ScriptHandle& s_Script = *new as::ScriptHandle;
        if (s_Script.get() == nullptr) {
            s_Script = features::LoadScript("paper_cut/online_scene.as");
        }
        if (s_Script.get() != nullptr) {
            s_IsRideOn = true;
            s_HasView = false;
            as::g_Manager->createNamedContext("online_scene", s_Script, "void online_scene::Watch()", 0, 0, as::CONTEXT_MAIN_THREAD);
            fprintf(stderr, "[online] scene: with the host's camera\n");
        }
    } else if (!s_IsRiding && s_IsRideOn) {
        s_IsRideOn = false;
    }
    static bool s_IsAway = false;
    if (s_IsRideOn != s_IsAway) {
        s_IsAway = s_IsRideOn;
        fld::party::Party* const partner = fld::party::g_Manager != nullptr ? fld::party::g_Manager->m_Following : nullptr;
        for (wld::chr::Chr* one : {static_cast<wld::chr::Chr*>(mario), static_cast<wld::chr::Chr*>(partner)}) {
            if (one != nullptr && s_IsAway) {
                one->hide();
                one->m_StatusFlags |= wld::chr::STATUS_NO_TOUCH;
            } else if (one != nullptr) {
                one->show();
                one->m_StatusFlags &= ~wld::chr::STATUS_NO_TOUCH;
            }
        }
    }
}

void Take(const Room::Message& message) {
    Reader reader(message.bytes);
    const Step step = static_cast<Step>(reader.get<u8>());
    const std::string map = reader.text();
    if (!reader.isGood || message.from != 0 || GetRoom().isHost()) {
        return;
    }
    if (step == STEP_END) {
        if (s_From == message.from) {
            fprintf(stderr, "[online] scene: over, with %d words left\n", static_cast<int>(s_Events.size()));
            ForgetShown(tools::IsInGame() && !tools::IsLoadingMap());
        }
        return;
    }
    if (map != GetMapName() || !IsWorldShared()) {
        return;
    }
    if (step == STEP_VIEW || step == STEP_RIDE) {
        View view;
        for (f32* place : {view.eye, view.at, view.up}) {
            for (int i = 0; i < 3; i++) {
                place[i] = reader.get<f32>();
                reader.isGood = reader.isGood && isfinite(place[i]);
            }
        }
        if (reader.isGood && step == STEP_RIDE) {
            s_Target = view;
        } else if (reader.isGood) {
            s_Target = view;
            s_From = message.from;
            s_HeardAt = GetTime();
        }
    } else if (s_From == message.from) {
        s_HeardAt = GetTime();
        if (step == STEP_CHOICE) {
            const u32 number = reader.get<u32>();
            Choice choice;
            choice.row = reader.get<s32>();
            choice.cursor = reader.get<s32>();
            choice.isDecided = reader.get<u8>() != 0;
            if (reader.isGood && s_HeardChoices.size() < 1000) {
                s_HeardChoices[number] = choice;
            }
            return;
        }
        if (step == STEP_FADE) {
            const u8 channel = reader.get<u8>();
            const s32 msec = reader.get<s32>();
            const f32 x = reader.get<f32>(), y = reader.get<f32>(), z = reader.get<f32>();
            const std::string name = reader.text();
            const bool isKnown = channel == fade::CH_Field || channel == fade::CH_Cinema || channel == fade::CH_Event;
            if (!s_IsWatching && reader.isGood && channel == fade::CH_Cinema) {
                s_WaitingBars = name;
            }
            if (channel == fade::CH_Cinema && GetBars() != nullptr && GetBars()->m_Name == name) {
                return;  // told again
            }
            if (s_IsWatching && reader.isGood && isKnown && msec >= 0 && msec < 60000 && isfinite(x) && isfinite(y) && isfinite(z) &&
                fade::g_Manager != nullptr && fade::g_Manager->findData(name.c_str()) != nullptr) {
                s_HasFade[channel] = true;
                fade::g_Manager->run(channel, name.c_str(), msec, math::Vec3(x, y, z));
            }
            return;
        }
        const int window = reader.get<u8>();
        if (reader.isGood && s_Events.size() < 1000) {
            Event event = {step, window, reader.rest()};
            // How far it is read counts at once, also for a text that waits its turn.
            const auto shown = s_Shown.find(window);
            const bool isNext = std::any_of(s_Events.begin(), s_Events.end(),
                                            [&](const Event& one) { return one.window == window && (one.step == STEP_PRINT || one.step == STEP_SELECT); });
            if (step == STEP_KEYS && shown != s_Shown.end() && !isNext) {
                shown->second.keys = std::max(shown->second.keys, Reader(event.bytes).get<u32>());
                return;
            }
            s_Events.push_back(std::move(event));
        }
    }
}

tools::Task s_Task([] {
    static const bool s_IsListening = [] {
        Listen(MESSAGE_SCENE, Take);
        return true;
    }();
    (void)s_IsListening;
    if (!IsTogether()) {
        ForgetTold();
        ForgetShown(tools::IsInGame() && !tools::IsLoadingMap() && s_IsWatching);
        s_IsRiding = false;
    } else if (GetRoom().isHost()) {
        s_IsRiding = false;  // (he may have had a place in the host's game, and then taken over the room)
        UpdateHost();
    } else {
        UpdateGuest();
    }
    UpdateRide();  // (whatever became of the room: his own Mario must come back)
});

/** The buttons are the host's as long as his scene is seen. */
tools::PadFilter s_Filter(tools::PAD_ORDER_REPLAY, [](tools::Pad* pad) {
    if (s_IsWatching || s_IsRideOn) {
        *pad = tools::Pad();
    }
});

bool IsWatching() {
    as::Context::current()->done();
    return s_IsWatching || s_IsRideOn;
}
as::RegisterNamespace s_Namespace("online_scene");
as::RegisterGlobalFunction s_IsWatchingFunction("online_scene", asFUNCTION(IsWatching), "bool IsWatching()");

Shown* FindShown(s32 window) {
    if (s_IsWatching) {
        for (auto& one : s_Shown) {
            if (one.second.window == window) {
                return &one.second;
            }
        }
    }
    return nullptr;
}

/** Whether the words of a window are told: not those of this program's own pages. */
bool IsTold(s32 window, s32 kind, const char* label) {
    return window >= 0 && window < WINDOWS && label != nullptr && (kind & msg::pm2::PRINT_BATTLE) == 0 && IsTeller() && tools::IsInGame() &&
           !tools::IsInBattle() &&
           ((kind & 1) != 0 || features::FindText(label) == nullptr);
}

}  // namespace

bool IsSceneShared() { return s_IsOn || s_IsWatching; }
void SetRiding(bool isRiding) { s_IsRiding = isRiding; }
int GetWatchedScene() { return s_IsWatching ? s_From : -1; }
bool IsInOwnScene() {
    static double s_Since = 0.0;
    s_Since = s_IsWatching || GetStopped() == nullptr ? 0.0 : s_Since == 0.0 ? GetTime() : s_Since;
    return s_Since != 0.0 && GetTime() - s_Since > SCENE_SECONDS;
}

}  // namespace online
}  // namespace pce

using namespace pce::online;

void pce_TellPrint(const pce_ToldPrint& print) {
    if (!IsTold(print.window, print.kind, print.label)) {
        return;
    }
    s_Told[print.window] = Told();
    s_Told[print.window].isOpen = true;
    Writer writer;
    writer.put<u8>(static_cast<u8>(print.window)).put<s32>(print.kind);
    PutLabel(&writer, print.label);
    writer.put<s32>(print.index).put<u32>(print.toge);
    const math::Vec3 pos = print.pos != nullptr ? *print.pos : math::Vec3(0.0f, 0.0f, 0.0f);
    writer.put<f32>(pos.get_x()).put<f32>(pos.get_y()).put<f32>(pos.get_z());
    writer.text(print.speaker != nullptr ? print.speaker : "").text(print.voice).text(print.talk).text(print.stay).put<f32>(print.voicePan);
    PutValues(&writer, print.values != nullptr ? print.values->values.values : nullptr);
    SayOrHold(STEP_PRINT, writer);
}

void pce_TellAdd(s32 window, s32 kind, const char* label, const msg::pm2::WindowParam* param) {
    if (!IsTold(window, kind, label) || !s_Told[window].isOpen) {
        return;
    }
    s_Told[window].isAdded = true;
    Writer writer;
    writer.put<u8>(static_cast<u8>(window)).put<s32>(kind);
    PutLabel(&writer, label);
    PutValues(&writer, param != nullptr ? param->values.values.values : nullptr);
    SayOrHold(STEP_ADD, writer);
}

void pce_TellSelect(s32 window, s32 kind, const char* label, s32 cursor, const msg::pm2::WindowParam* param, const math::Vec3* pos) {
    if (!IsTold(window, kind, label)) {
        return;
    }
    s_Told[window] = Told();
    s_Told[window].isOpen = true;
    Writer writer;
    writer.put<u8>(static_cast<u8>(window)).put<s32>(kind);
    PutLabel(&writer, label);
    writer.put<s32>(cursor).put<f32>(pos->get_x()).put<f32>(pos->get_y()).put<f32>(pos->get_z());
    PutParam(&writer, *param);
    SayOrHold(STEP_SELECT, writer);
}

bool pce_GoesOn(const msg::Message& message, bool isKey) {
    Shown* shown = message.m_WindowIndex >= 0 ? FindShown(message.m_WindowIndex) : nullptr;
    for (auto& one : s_Shown) {
        shown = s_IsWatching && one.second.message == &message ? &one.second : shown;
    }
    if (shown != nullptr) {
        const bool goesOn = shown->passed < shown->keys;
        shown->passed += goesOn;
        return goesOn;
    }
    if (isKey && message.m_WindowIndex >= 0 && message.m_WindowIndex < WINDOWS && s_Told[message.m_WindowIndex].isOpen) {
        s_Told[message.m_WindowIndex].keys++;
    }
    for (Spoken& one : s_Spoken) {
        one.keys += isKey && one.message == &message;
    }
    return isKey;
}

void pce_TellFade(u32 channel, const char* name, s32 msec, const math::Vec3& center) {
    if (!s_IsOn || name == nullptr || !CanTell()) {
        return;
    }
    Writer writer;
    writer.put<u8>(static_cast<u8>(channel)).put<s32>(msec).put<f32>(center.get_x()).put<f32>(center.get_y()).put<f32>(center.get_z()).text(name);
    Say(STEP_FADE, writer);
}

bool pce_IsToldWindow(s32 window) { return FindShown(window) != nullptr; }

void pce_FollowChoice(Selector* selector, u32* trigger) {
    if (!s_IsWatching) {
        return;
    }
    if (selector != s_ShownChoice) {
        s_ShownChoice = selector;
        s_ShownChoices++;
    }
    *trigger = 0;
    const auto heard = s_HeardChoices.find(s_ShownChoices);
    if (heard == s_HeardChoices.end()) {
        return;
    }
    const Choice& choice = heard->second;
    const s32 last = static_cast<s32>(selector->m_Cells.size()) - 1;
    const s32 row = std::clamp(choice.row, 0, std::max(last, 0));
    if (row != selector->m_CursorRow) {
        selector->playButtonAnim(selector->m_CursorRow, "Btn_Select_Talk_Default", 0);
        selector->playButtonAnim(row, "Btn_Select_Talk_Select", 0);
        selector->m_CursorRow = row;
    }
    if (choice.isDecided) {
        *trigger = choice.cursor >= 0 ? hid::PAD_A : hid::PAD_B;
    }
}

void pce_FollowView(gfx::cam::View* view) {
    if ((!s_IsWatching && !s_IsRideOn) || view == nullptr) {
        return;
    }
    if (!s_IsWatching && IsWatchingAway()) {
        s_HasView = false;
        TurnWatchersView(view);
        return;
    }
    f32 away = 0.0f;
    for (int i = 0; i < 3; i++) {
        away = std::max({away, fabsf(s_Target.eye[i] - s_View.eye[i]), fabsf(s_Target.at[i] - s_View.at[i])});
    }
    const f32 part = !s_HasView || away > VIEW_JUMP ? 1.0f : VIEW_EASE;
    s_HasView = true;
    for (int i = 0; i < 3; i++) {
        s_View.eye[i] += (s_Target.eye[i] - s_View.eye[i]) * part;
        s_View.at[i] += (s_Target.at[i] - s_View.at[i]) * part;
        s_View.up[i] += (s_Target.up[i] - s_View.up[i]) * part;
    }
    view->m_Eye = math::Vec3(s_View.eye[0], s_View.eye[1], s_View.eye[2]);
    view->m_At = math::Vec3(s_View.at[0], s_View.at[1], s_View.at[2]);
    view->m_Up = math::Vec3(s_View.up[0], s_View.up[1], s_View.up[2]);
    view->calcLookAt(true);
}
