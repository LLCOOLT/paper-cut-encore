// The roguelike against the others of a room, as in Paper Cut (rogue_net_aurora.c): the host's start gives everybody the same seed,
// difficulty and floors, and each player goes through a run of his own, on his own file put aside. Each tells the others which
// floor he is on; Paper Cut's boxes at the top right show it (settings/features/rogue_online.cpp). In a race the first who wins
// ends the runs of the others. The run that all play together is in shared_run.cpp.

#include <stdio.h>

#include <algorithm>

#include "framework/mode.h"
#include "framework/package.h"
#include "online/online.h"
#include "port/labs.h"
#include "port/rogue.h"
#include "port/statesync.h"
#include "port/tr.h"
#include "run.h"
#include "tool_kit/tools.h"

namespace pce {
namespace rogue {
namespace {

using online::GetRoom;
using online::GetTime;
using online::MAX_PLAYERS;
using online::Reader;
using online::Writer;

enum Step : u8 { STEP_START = 1, STEP_STATE = 2 };
const double WAIT_SECONDS = 30.0, TELL_SECONDS = 2.0;

struct State {
    bool isKnown = false;
    int floor = 0, floors = 0;
    int result = -1;  // -1: under way
    u32 ms = 0;
};

int s_Kind = ROGUE_NET_NONE;  // of the run that everybody has
u32 s_Number = 0;             // of that start, so that what belongs to the one before it isn't taken for it
State s_States[MAX_PLAYERS];
bool s_IsWaiting = false;     // a guest: the host has started, and this game isn't free yet
Plan s_Plan;
double s_WaitsSince = 0.0;
bool s_HasBegun = false;
int s_EndCount = 0;
double s_ToldAt = 0.0;

void Expect(int kind, u32 number) {
    s_Kind = kind;
    s_Number = number;
    s_HasBegun = false;
    s_EndCount = GetEndCount();
    s_ToldAt = 0.0;
    std::fill(s_States, s_States + MAX_PLAYERS, State());
}

void Tell() {
    const State& own = s_States[GetRoom().getSeat()];
    Writer writer;
    writer.put(STEP_STATE).put<u32>(s_Number).put<u8>(static_cast<u8>(own.floor)).put<u8>(static_cast<u8>(own.floors)).put<s8>(static_cast<s8>(own.result)).put<u32>(own.ms);
    GetRoom().send(online::MESSAGE_RUN, writer.bytes, online::EVERYONE, true);
    s_ToldAt = GetTime();
}

/** In a race somebody has won: the run here is over as well. */
void EndRace() {
    if (s_Kind == ROGUE_NET_RACE && GetRun().isOn) {
        tools::Notify(features::ToWide(portTr("Another player won the race: the run is over.")));
        portRogueStop();
    }
}

void Take(const online::Room::Message& message) {
    Reader reader(message.bytes);
    const Step step = reader.get<Step>();
    const u32 number = reader.get<u32>();
    if (step == STEP_START) {
        const int kind = reader.get<u8>();
        Plan plan;
        plan.seed = reader.get<u32>();
        plan.difficulty = reader.get<u8>();
        plan.floors = reader.get<u8>();
        if (reader.isGood && message.from == 0 && !GetRoom().isHost() && (kind == ROGUE_NET_VERSUS || kind == ROGUE_NET_RACE)) {
            Expect(kind, number);
            s_Plan = plan;
            s_IsWaiting = true;
            s_WaitsSince = GetTime();
        }
    } else if (step == STEP_STATE && s_Kind != ROGUE_NET_NONE && number == s_Number && message.from != GetRoom().getSeat()) {
        State state;
        state.isKnown = true;
        state.floor = reader.get<u8>();
        state.floors = reader.get<u8>();
        state.result = reader.get<s8>();
        state.ms = reader.get<u32>();
        if (!reader.isGood || state.floor > FLOORS_MAX || state.floors > FLOORS_MAX || state.result < -1 || state.result > RESULT_LOST) {
            return;
        }
        const bool hasWon = state.result == RESULT_WON && s_States[message.from].result != RESULT_WON;
        s_States[message.from] = state;
        if (hasWon) {
            EndRace();
        }
    }
}

void Follow() {
    if (!s_IsWaiting) {
        return;
    }
    if (GetTime() - s_WaitsSince > WAIT_SECONDS) {
        s_IsWaiting = false;
        s_Kind = ROGUE_NET_NONE;
        return;
    }
    if (!tools::IsFieldFree() || features::IsModeOn()) {
        return;
    }
    s_IsWaiting = false;
    if (const char* const why = StartInRoom(s_Plan)) {
        s_Kind = ROGUE_NET_NONE;
        tools::Notify(features::ToWide(portTr(why)));
        return;
    }
    tools::Notify(features::ToWide(portTr(s_Kind == ROGUE_NET_RACE ? "The host started a roguelike race: the first to win ends it."
                                                                   : "The host started a roguelike versus run: the same floors, each your own.")));
}

tools::Task s_Task([] {
    static const bool s_IsListening = (online::Listen(online::MESSAGE_RUN, Take), true);
    static_cast<void>(s_IsListening);
    if (!GetRoom().isInRoom()) {
        s_Kind = ROGUE_NET_NONE;  // (the run itself goes on)
        s_IsWaiting = false;
        return;
    }
    Follow();
    if (s_Kind == ROGUE_NET_NONE || s_IsWaiting || GetRoom().getSeat() < 0) {
        return;
    }
    State& own = s_States[GetRoom().getSeat()];
    const State before = own;
    if (GetRun().isOn) {
        s_HasBegun = own.isKnown = true;
        own.floor = GetRun().floor;
        own.floors = GetRun().floors;
        own.ms = static_cast<u32>(GetRunTime());
        own.result = -1;
    } else if (s_HasBegun && s_EndCount != GetEndCount()) {
        own.result = GetLastResult();
    }
    if (own.isKnown && (own.floor != before.floor || own.result != before.result || (own.result < 0 && GetTime() - s_ToldAt > TELL_SECONDS))) {
        Tell();
    }
});

}  // namespace
}  // namespace rogue
}  // namespace pce

using namespace pce;
using namespace pce::rogue;

extern "C" {

int portRogueNetStart(int kind, const char** why) {
    *why = nullptr;
    if (portLabOn("rogue") == 0) {
        *why = "Roguelike mode is in Labs: switch it on there first.";
    } else if (kind != ROGUE_NET_VERSUS && kind != ROGUE_NET_RACE) {
        *why = "That isn't one of the roguelike's online runs.";
    } else if (!online::IsTogether()) {
        *why = "Not connected to the other player.";
    } else if (!GetRoom().isHost()) {
        *why = "The host starts the run: everyone comes along.";
    } else {
        const Plan plan = GetNextPlan();
        *why = StartInRoom(plan);
        if (*why == nullptr) {
            Expect(kind, s_Number + 1);
            Writer writer;
            writer.put(STEP_START).put<u32>(s_Number).put<u8>(static_cast<u8>(kind)).put<u32>(plan.seed);
            writer.put<u8>(static_cast<u8>(plan.difficulty)).put<u8>(static_cast<u8>(plan.floors));
            GetRoom().send(online::MESSAGE_RUN, writer.bytes, online::EVERYONE, true);
            fprintf(stderr, "[online] everybody has a run of seed %u, %d floors%s\n", plan.seed, plan.floors, kind == ROGUE_NET_RACE ? ", as a race" : "");
        }
    }
    return *why == nullptr ? 1 : 0;
}

int portRogueNetApart(void) { return s_Kind != ROGUE_NET_NONE && GetRoom().isInRoom() ? 1 : 0; }

int portRogueNetRival(int i, char* name, int size, int* floor, int* floors, int* state, unsigned long long* ms) {
    for (int seat = 0; seat < MAX_PLAYERS; seat++) {
        if (seat == GetRoom().getSeat() || !s_States[seat].isKnown || !GetRoom().getPlayer(seat).isHere || i-- != 0) {
            continue;
        }
        portStateSyncPlayerNameShown(seat + 1, name, static_cast<size_t>(size));
        *floor = s_States[seat].floor;
        *floors = s_States[seat].floors;
        *state = s_States[seat].result;
        *ms = s_States[seat].ms;
        return 1;
    }
    return 0;
}

}  // extern "C"
