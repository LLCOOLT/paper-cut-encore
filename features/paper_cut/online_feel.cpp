// The recorder of how an online game felt (Multiplayer > Online recording, extern/paper_cut/include/port/net_feel.h): when
// it runs, and the lines between the games. The figures say what they show themselves (features/online/figures.cpp). What
// has no counterpart here is never told: no player's own character is held by another game, and presses act at once.
#include "framework/kit.h"
#include "online/online.h"
#include "port/net_feel.h"

extern "C" {
unsigned long long ssNetMs(void);
int ssNetDirect(int player);
int ssNetRttMs(int player);
long long ssNetPongMs(int player);
int portTurnReady(void);
}

namespace {

namespace online = pce::online;

void TellLine(PortNetFeel* feel, unsigned long long now, int player, const online::Player& one) {
    static bool s_WasHere[online::MAX_PLAYERS + 1];
    static unsigned long long s_PongAt[online::MAX_PLAYERS + 1];
    if (!one.isHere) {
        if (s_WasHere[player]) {
            portNetFeelRoute(feel, now, player, PORT_FEEL_NONE);
        }
        s_WasHere[player] = false;
        return;
    }
    s_WasHere[player] = true;
    // Guests hear of each other through the host.
    const int over = online::GetRoom().isHost() ? player : 1;
    portNetFeelRoute(feel, now, player,
                     !ssNetDirect(over) ? PORT_FEEL_RELAY : portTurnReady() ? PORT_FEEL_TURN : PORT_FEEL_DIRECT);
    if (over != player) {
        return;
    }
    const long long pong = ssNetPongMs(player);
    if (pong >= 0 && now - static_cast<unsigned long long>(pong) > s_PongAt[player] + 5) {
        s_PongAt[player] = now - static_cast<unsigned long long>(pong);
        portNetFeelRtt(feel, now, player, ssNetRttMs(player));
    }
}

pce::features::EachFrame s_Frame([] {
    static bool s_IsRunning = false;
    const online::Room& room = online::GetRoom();
    if (!room.isInRoom()) {
        if (s_IsRunning) {
            portNetFeelEnd();
        }
        s_IsRunning = false;
        return;
    }
    if (!online::IsTogether() || room.getSeat() < 0) {
        return;
    }
    s_IsRunning = true;
    PortNetFeel* const feel = portNetFeelGo(room.getSeat() + 1, room.isHost() ? 1 : 0);
    const unsigned long long now = ssNetMs();
    for (int seat = 0; feel != nullptr && seat < online::MAX_PLAYERS; seat++) {
        if (seat != room.getSeat()) {
            TellLine(feel, now, seat + 1, room.getPlayer(seat));
        }
    }
    portNetFeelDone();
});

}  // namespace
