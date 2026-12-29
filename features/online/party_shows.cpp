// The quiz and the card duel in a room (extern/paper_cut/include/port/statesync.h, "The party games"): the host's game plays the show
// and sends its state whole, a guest's shows that and sends its player's presses. The shows themselves are Paper Cut's own code.
#include <algorithm>
#include <cstring>

#include "online.h"
#include "port/statesync.h"
#include "room_mode.h"
#include "tool_kit/tools.h"

namespace pce {
namespace online {
namespace {

enum Step : u8 {
    STEP_STATE = 1,  // the host
    STEP_PRESS,      // a guest
    STEP_LEAVE,
};
const int GAMES = PORT_PARTY_CARDS + 1;
const size_t STATE_SIZE = 16384;

struct Show {
    Bytes state;           // a guest: the host's last one
    unsigned version = 0;
    unsigned left = 0;     // the host: bit p for player p who left it
};
Show s_Shows[GAMES];
u16 s_Pressed[MAX_PLAYERS] = {};  // the host: what the others pressed and nobody took yet

void Take(const Room::Message& message) {
    Reader reader(message.bytes);
    const Step step = reader.get<Step>();
    const int game = reader.get<u8>();
    if (!reader.isGood || game <= 0 || game >= GAMES) {
        return;
    }
    Show& show = s_Shows[game];
    if (step == STEP_STATE && message.from == 0 && !GetRoom().isHost()) {
        const Bytes state = reader.rest();
        if (state.size() <= STATE_SIZE) {
            show.state = state;
            show.version++;
        }
    } else if (step == STEP_PRESS && GetRoom().isHost()) {
        s_Pressed[message.from] |= reader.get<u16>();
    } else if (step == STEP_LEAVE && GetRoom().isHost()) {
        show.left |= 1u << (message.from + 1);
    }
}

tools::Task s_Task([] {
    static const bool s_IsListening = (Listen(MESSAGE_SHOW, Take), true);
    static_cast<void>(s_IsListening);
    if (!GetRoom().isInRoom()) {
        for (Show& show : s_Shows) {
            show.state.clear();
            show.left = 0;
        }
        std::fill(std::begin(s_Pressed), std::end(s_Pressed), static_cast<u16>(0));
    }
});

// Started like any mode by the host; the guests' games begin theirs once the state of a show comes.
const RoomMode s_Quiz("quiz_party", nullptr, nullptr);
const RoomMode s_Cards("tattle_cards", nullptr, nullptr);

bool IsGame(int game) { return game > 0 && game < GAMES; }

}  // namespace
}  // namespace online
}  // namespace pce

using namespace pce::online;

extern "C" {

void portStateSyncPartyState(int game, const void* state, size_t size) {
    if (portStateSyncPartyRole() == 1 && IsGame(game) && size <= STATE_SIZE) {
        Writer writer;
        writer.put(STEP_STATE).put<u8>(static_cast<u8>(game));
        const u8* const bytes = static_cast<const u8*>(state);
        writer.bytes.insert(writer.bytes.end(), bytes, bytes + size);
        GetRoom().send(MESSAGE_SHOW, writer.bytes, EVERYONE, true);
    }
}

int portStateSyncPartyStateGet(int game, void* out, size_t size, unsigned* version) {
    if (!IsGame(game) || s_Shows[game].state.empty() || s_Shows[game].state.size() > size) {
        return -1;
    }
    const Show& show = s_Shows[game];
    memcpy(out, show.state.data(), show.state.size());
    *version = show.version;
    return static_cast<int>(show.state.size());
}

void portStateSyncPartyPress(int game, unsigned short buttons) {
    if (portStateSyncPartyRole() == 2 && IsGame(game) && buttons != 0) {
        GetRoom().send(MESSAGE_SHOW, Writer().put(STEP_PRESS).put<u8>(static_cast<u8>(game)).put<u16>(buttons).bytes, 0, true);
    }
}

unsigned short portStateSyncPartyPressed(int player) {
    if (player < 1 || player > MAX_PLAYERS) {
        return 0;
    }
    const u16 pressed = s_Pressed[player - 1];
    s_Pressed[player - 1] = 0;
    return pressed;
}

void portStateSyncPartyLeave(int game) {
    if (portStateSyncPartyRole() == 2 && IsGame(game)) {
        GetRoom().send(MESSAGE_SHOW, Writer().put(STEP_LEAVE).put<u8>(static_cast<u8>(game)).bytes, 0, true);
    }
}

unsigned portStateSyncPartyLeft(int game) {
    const unsigned left = IsGame(game) ? s_Shows[game].left : 0;
    if (IsGame(game)) {
        s_Shows[game].left = 0;
    }
    return left;
}

int portStateSyncPlayerInRoom(int player) {
    return portStateSyncLinked() && player >= 1 && player <= MAX_PLAYERS && GetRoom().getPlayer(player - 1).isHere ? 1 : 0;
}

int portStateSyncPlayerHere(int player) {
    return portStateSyncPlayerInRoom(player) != 0 && (player - 1 == GetRoom().getSeat() || GetRoom().getPlayer(player - 1).isConnected) ? 1 : 0;
}

/** This game and every other one that can be heard now. */
int portStateSyncPlayersNow(void) {
    int count = 0;
    for (int player = 1; player <= MAX_PLAYERS; player++) {
        count += portStateSyncPlayerHere(player);
    }
    return count > 1 ? count : 1;
}

}  // extern "C"
