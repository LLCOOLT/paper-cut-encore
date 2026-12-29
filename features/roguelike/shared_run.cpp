// A run that a room plays together, as in Paper Cut (rogue_net_aurora.c, docs/ROGUELIKE.md "Online"): the host's Start a run is
// everyone's. Each game goes through the floors by itself, from the same seed and with the same answers to every window, so the same
// follows in all of them; the battles are shared (online/room_mode.h). An answer comes from the host with everything that Mario has
// at that moment, so that a difference never lasts longer than one floor.
//
// The host answers. A reward can be picked in a guest's game too, with a click or a tap, and from three players on they pick in turn.
//
// The rooms of a chapter's floor are walked across by everybody at once, each with his own Mario. Whoever meets an enemy there leads
// that battle and calls the others (online/battle.cpp). The run goes on from a room as soon as the host is through it.

#include "shared_run.h"

#include <stdio.h>

#include <map>
#include <vector>

#include "framework/kit.h"
#include "framework/mode.h"
#include "framework/package.h"
#include "hud/hud.h"
#include "online/online.h"
#include "online/room_mode.h"
#include "port/rogue.h"
#include "port/tr.h"
#include "pouch/pouch.h"
#include "run.h"
#include "tool_kit/tools.h"

namespace pce {
namespace rogue {
namespace {

using online::Bytes;
using online::GetRoom;
using online::GetTime;
using online::Reader;
using online::Writer;

enum Step : u8 { STEP_ANSWER = 1, STEP_ASK, STEP_CURSOR, STEP_LEFT, STEP_THROUGH };
const double LOST_SECONDS = 120.0;  // so long the room waits for a host who is gone, too
const double STUCK_SECONDS = 60.0;  // an answer for a window that never comes

struct Answer {
    int row = -1;
    Bytes party;
    double since = 0.0;
};
std::map<unsigned, Answer> s_Answers;  // by the windows' numbers
std::string s_Asked;
bool s_IsShared = false, s_IsFollowing = false;
unsigned s_CursorWindow = 0;
int s_Cursor = -1, s_ToldCursor = -1;
double s_HostSeenAt = 0.0;
int s_ThroughFloor = 0, s_ThroughRoom = -1;  // the last room that the host is through

unsigned GetNumber() { return GetWindow() != nullptr ? GetWindow()->number : 0; }

void Send(Step step, unsigned number, int value, const Bytes& party, int to) {
    GetRoom().send(online::MESSAGE_RUN_TOGETHER, Writer().put(step).put<u32>(number).put<s32>(value).block(party).bytes, to, true);
}

void Take(const online::Room::Message& message) {
    Reader reader(message.bytes);
    const Step step = reader.get<Step>();
    const u32 number = reader.get<u32>();
    const s32 value = reader.get<s32>();
    Answer answer;
    answer.party = reader.block();
    if (!reader.isGood) {
        return;
    }
    const bool isFromHost = message.from == 0 && !GetRoom().isHost();
    if (step == STEP_ANSWER && isFromHost) {
        // (also before the run has begun here: the host may be quicker)
        answer.row = value;
        answer.since = GetTime();
        s_Answers[number] = answer;
    } else if (step == STEP_THROUGH && isFromHost) {
        s_ThroughFloor = static_cast<int>(number);
        s_ThroughRoom = value;
    } else if (step == STEP_LEFT && isFromHost && s_IsFollowing) {
        tools::Notify(features::ToWide(portTr("The host left the run.")));
        portRogueStop();
    } else if (step == STEP_ASK && s_IsShared && GetRoom().isHost() && number == GetNumber() && GetWindow()->look == Window::LOOK_DRAFT) {
        if (value >= -1 && value < static_cast<s32>(GetWindow()->rows.size()) && !(value < 0 && GetWindow()->mustChoose)) {
            AnswerWindow(value);
        }
    } else if (step == STEP_CURSOR && number == GetNumber() && message.from == GetChooserSeat()) {
        s_CursorWindow = number;
        s_Cursor = value;
    }
}

/** The host's answers, one after the other, each once its window is open here. */
void TakeAnswers() {
    if (s_Answers.empty()) {
        return;
    }
    const auto first = s_Answers.begin();
    if (GetWindow() != nullptr && first->first < GetNumber()) {
        s_Answers.erase(first);  // (of a window from before this game came along)
    } else if (GetWindow() != nullptr && first->first == GetNumber()) {
        const Answer answer = std::move(first->second);
        s_Answers.erase(first);
        online::TakeParty(answer.party);
        TakeAnswer(answer.row);
    } else if (GetTime() - first->second.since > STUCK_SECONDS && GetWindow() != nullptr && !tools::IsInBattle()) {
        fprintf(stderr, "[online] the run here is at window %u and the host's at %u: this game leaves it\n", GetNumber(), first->first);
        portRogueStop();
    }
}

tools::Task s_Task([] {
    static const bool s_IsListening = (online::Listen(online::MESSAGE_RUN_TOGETHER, Take), true);
    static_cast<void>(s_IsListening);
    if (!s_IsShared) {
        return;
    }
    if (!GetRun().isOn) {
        if (!s_IsFollowing && GetRoom().isInRoom() && GetLastResult() == RESULT_LEFT) {
            Send(STEP_LEFT, 0, 0, Bytes(), online::EVERYONE);
        }
        s_IsShared = s_IsFollowing = false;
        s_Answers.clear();
        return;
    }
    if (!s_IsFollowing) {
        return;
    }
    if (GetRoom().isInRoom() && !GetRoom().isHost() && GetRoom().getPlayer(0).isHere) {
        s_HostSeenAt = GetTime();
    } else if (GetTime() - s_HostSeenAt > LOST_SECONDS || !GetRoom().isInRoom()) {
        portRogueStop();
        return;
    }
    TakeAnswers();
});

/** The windows without pictures are the game's lists, which only the host has open: the others see what they say. */
hud::Painter s_Painter([](hud::Canvas& canvas) {
    const Window* const window = s_IsFollowing ? GetWindow() : nullptr;
    if (window == nullptr || window->look != Window::LOOK_LIST || tools::IsInBattle()) {
        return;
    }
    const f32 LEFT = 340.0f, WIDTH = hud::WIDTH - 2.0f * LEFT, EDGE = 50.0f, ROW = 44.0f;
    const size_t MOST = 8;
    size_t lines = 1;
    for (const char16_t letter : window->text) {
        lines += letter == u'\n';
    }
    const size_t rows = std::min(window->rows.size(), MOST);
    const f32 height = 2.0f * EDGE + ROW * static_cast<f32>(lines + rows + 1);
    f32 y = hud::HEIGHT - height - 60.0f;
    canvas.window(LEFT, y, WIDTH, height);
    y += EDGE;
    hud::TextStyle style;
    style.color = hud::INK;
    style.size = 32.0f;
    style.maxWidth = WIDTH - 2.0f * EDGE;
    canvas.text(LEFT + EDGE, y, window->text, style);
    y += ROW * static_cast<f32>(lines);
    for (size_t i = 0; i < rows; i++, y += ROW) {
        canvas.text(LEFT + EDGE + 40.0f, y, window->rows[i].text, style);
    }
    canvas.text(LEFT + EDGE + 40.0f, y, window->last, style);
});

// What a guest gets when the run begins, or when he comes into the room between two floors.
const online::RoomMode s_RoomMode(
    "roguelike",
    [](bool isUnderWay) {
        const Window* const window = GetWindow();
        if (isUnderWay && (!GetRun().isOn || window == nullptr || window->look != Window::LOOK_TOUR)) {
            return Bytes();  // he comes along at the next floor
        }
        const std::string run = PackRun();
        Writer writer;
        // (the tour's window opens there as well, under the same number)
        writer.put<u32>(isUnderWay ? window->number - 1 : GetWindowCount()).block(Bytes(run.begin(), run.end()));
        return writer.bytes;
    },
    [](Reader& reader) {
        const u32 number = reader.get<u32>();
        const Bytes run = reader.block();
        if (reader.isGood) {
            s_Asked.assign(run.begin(), run.end());
            SetWindowCount(number);
            s_Answers.erase(s_Answers.begin(), s_Answers.upper_bound(number));
        }
    },
    nullptr, nullptr, "The host started a roguelike run: everyone comes along.");

}  // namespace

bool TakeAskedRun(std::string* run) {
    if (s_Asked.empty() || !online::IsRoomModeAsked("roguelike")) {
        s_Asked.clear();
        return false;
    }
    *run = std::move(s_Asked);
    s_Asked.clear();
    return true;
}

void BeginSharedRun() {
    online::BeginRoomMode("roguelike");
    online::ForgetRoomModeParty();  // (each answer brings a newer one)
    s_IsShared = online::IsRoomModeOn();
    s_IsFollowing = s_IsShared && !GetRoom().isHost();
    s_CursorWindow = 0;
    s_ToldCursor = -1;
    s_ThroughFloor = 0;
    s_HostSeenAt = GetTime();
    if (!s_IsFollowing) {
        s_Answers.clear();
    }
}

bool IsRunShared() { return s_IsShared && GetRun().isOn; }
bool IsFollowing() { return s_IsFollowing; }

int GetChooserSeat() {
    if (!IsRunShared()) {
        return -1;
    }
    std::vector<int> seats;
    for (int seat = 0; seat < online::MAX_PLAYERS; seat++) {
        if (seat == GetRoom().getSeat() || GetRoom().getPlayer(seat).isHere) {
            seats.push_back(seat);
        }
    }
    const Window* const window = GetWindow();
    // By the floor: every floor has one reward at most, and all games are on the same.
    return window != nullptr && window->look == Window::LOOK_DRAFT && seats.size() > 2 ? seats[static_cast<size_t>(GetRun().floor - 1) % seats.size()] : 0;
}

bool TellAnswer(int row) {
    if (!IsRunShared() || GetWindow() == nullptr) {
        return true;
    }
    if (s_IsFollowing) {
        if (GetWindow()->look == Window::LOOK_DRAFT) {
            Send(STEP_ASK, GetNumber(), row, Bytes(), 0);
        }
        return false;
    }
    Send(STEP_ANSWER, GetNumber(), row, online::PackParty(false), online::EVERYONE);
    return true;
}

void TellCursor(int cursor) {
    if (IsRunShared() && (cursor != s_ToldCursor || s_CursorWindow != GetNumber()) && GetChooserSeat() == GetRoom().getSeat()) {
        s_CursorWindow = GetNumber();
        s_ToldCursor = cursor;
        Send(STEP_CURSOR, GetNumber(), cursor, Bytes(), online::EVERYONE);
    }
}

void TellThrough(int index) {
    if (IsRunShared() && !s_IsFollowing) {
        Send(STEP_THROUGH, static_cast<unsigned>(GetRun().floor), index, Bytes(), online::EVERYONE);
    }
}

bool IsThrough(int index) {
    // (the host may be a room or a floor ahead by now)
    return s_ThroughFloor > GetRun().floor || (s_ThroughFloor == GetRun().floor && s_ThroughRoom >= index);
}

int TakeCursor() { return s_CursorWindow == GetNumber() ? s_Cursor : -1; }

}  // namespace rogue
}  // namespace pce

using namespace pce::rogue;

/** Over the picture of a guest: the floor of the host's run. */
extern "C" int portRogueNetHostFloor(int* floor, int* floors) {
    const bool isOn = IsFollowing() && GetRun().isOn;
    *floor = isOn ? GetRun().floor : 0;
    *floors = isOn ? GetRun().floors : 0;
    return isOn ? 1 : 0;
}
