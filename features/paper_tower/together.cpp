// The Paper Tower climbed together in a room, as in Paper Cut, whose row starts it for the whole session: everybody climbs the tower of
// the host's seed on his own file put aside, and sees the others on the floors that they share (online/figures.cpp). The tower has no
// enemies, so nothing else has to be the same.

#include "together.h"

#include <stdio.h>

#include "framework/mode.h"
#include "framework/package.h"
#include "online/online.h"
#include "port/postgame.h"
#include "port/tr.h"
#include "tool_kit/tools.h"

namespace pce {
namespace paper_tower {
namespace {

using namespace online;

const double WAIT_SECONDS = 30.0;
unsigned s_Seed = 0;  // the host's, until this game is free; 0: none
double s_Since = 0.0;
bool s_IsFollowing = false;

void Take(const Room::Message& message) {
    Reader reader(message.bytes);
    const u32 seed = reader.get<u32>();
    if (reader.isGood && seed != 0 && message.from == 0 && !GetRoom().isHost()) {
        s_Seed = seed;
        s_Since = GetTime();
    }
}

tools::Task s_Task([] {
    static const bool s_IsListening = (Listen(MESSAGE_TOWER, Take), true);
    static_cast<void>(s_IsListening);
    if (s_Seed == 0) {
        return;
    }
    if (!GetRoom().isInRoom() || GetTime() - s_Since > WAIT_SECONDS) {
        s_Seed = 0;
        return;
    }
    if (!tools::IsFieldFree() || features::IsModeOn()) {
        return;
    }
    const char* why = nullptr;
    s_IsFollowing = true;
    const bool isStarted = portTowerStartSeed(s_Seed, &why) != 0;
    s_IsFollowing = false;
    s_Seed = 0;
    if (!isStarted && why != nullptr) {
        tools::Notify(features::ToWide(portTr(why)));
    }
});

}  // namespace

bool IsRoomClimb() { return IsTogether() && (GetRoom().isHost() || s_IsFollowing); }

void TellClimb(unsigned seed) {
    if (IsTogether() && GetRoom().isHost()) {
        GetRoom().send(MESSAGE_TOWER, Writer().put<u32>(seed).bytes, EVERYONE, true);
        fprintf(stderr, "[online] everybody climbs the tower of seed %u\n", seed);
    }
}

}  // namespace paper_tower
}  // namespace pce
