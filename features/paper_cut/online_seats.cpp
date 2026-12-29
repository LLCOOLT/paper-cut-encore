// The seats of a room: a guest can play somebody of the host's game instead of a Mario of his own, as in Paper Cut: the partner (Luigi
// in Brothers mode) or one of the two companions. He is then what players 2 to 4 of one computer are (features/coop): his buttons go
// to the host's game, which does with them what it does with another controller, and tells everybody how it looks. His own Mario is out
// of the picture meanwhile, and his camera is the host's. In a battle he fights in his own game as ever (online/battle.cpp).
//
// A talk, a list or a page of the host's game is worked by whoever began it, else by who plays Mario (GetChooserSeat,
// coop/players.cpp).
//
// What Paper Cut has beyond that: there the guest's game walks the character at once and the host corrects it. Here a step is seen
// after the way to the host and back.
#include "online_seats.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

#include <algorithm>

#include "coop/coop.h"
#include "coop/join.h"
#include "framework/kit.h"
#include "framework/package.h"
#include "online/net/bytes.h"
#include "framework/mode.h"
#include "online/online.h"
#include "online_rows.h"
#include "online_scene.h"
#include "pce/pads.h"
#include "port/achievements.h"
#include "port/settings.h"
#include "port/tr.h"
#include "shared/shared.h"
#include "tool_kit/tools.h"
#include "tool_kit/world.h"

namespace pce {
namespace online {
namespace {

enum Step : u8 {
    STEP_ASK = 1,  // a guest: the character he wants, 0 for none
    STEP_SEATS,    // the host: who has whom
    STEP_BUTTONS,  // a guest's controller
};
const u8 ANY_CHARACTER = 0xff;  // the lowest that is free
const double SEND_SECONDS = 0.05;     // the buttons again, though nothing changed: a message may be lost
const double SETTLE_SECONDS = 2.0;    // on the host's map, before a guest takes his place there
const double QUIET_SECONDS = 1.3;     // no word for so long: his character stands
const double LOST_SECONDS = 10.0;     // and then his controller counts as gone, which keeps his place a while

int s_Characters[MAX_PLAYERS] = {};  // by the place in the room
int s_ToldVersion = -1;

// The host: what each guest's controller holds.
struct Remote {
    input::PlayerState state = {};
    u32 number = 0;
    double at = -100.0;
};
Remote s_Remotes[MAX_PLAYERS];
const double ASK_SECONDS = 10.0;  // between two questions of the same guest
double s_AskedAt[MAX_PLAYERS] = {-100.0, -100.0, -100.0, -100.0};

// The guest.
input::PlayerState s_Said = {};
double s_SaidAt = 0.0;
u32 s_Number = 0;

/** The controller that a guest is to the host's game: those that tests play on have no others. */
int GetPad(int seat) { return input::REAL_PAD_COUNT + seat - 1; }

/** Whom a controller plays in this game, the host's: 1 Mario to 4; 0: nobody. */
int FindCharacter(int pad) {
    if (input::GetStandIn() == pad) {
        return 1;
    }
    for (int player = 1; player < coop::PLAYER_COUNT; player++) {
        if (coop::GetPlayerController(player) == pad) {
            return player + 1;
        }
    }
    return 0;
}

/** Whom the host himself plays: 1, unless he has given Mario away. */
int GetHostCharacter() {
    if (input::GetStandIn() < 0) {
        return 1;
    }
    const int found = FindCharacter(input::GetHostPad());
    return found != 0 ? found : 1;
}

void TellSeats() {
    s_Characters[0] = GetHostCharacter() == 1 ? 0 : GetHostCharacter();  // (0: as it always is)
    Writer writer;
    writer.put(STEP_SEATS);
    for (const int character : s_Characters) {
        writer.put<u8>(static_cast<u8>(character));
    }
    GetRoom().send(MESSAGE_SEAT, writer.bytes, EVERYONE, true);
}

void Release(int seat) {
    if (s_Characters[seat] != 0) {
        if (s_Characters[seat] == 1 && input::GetStandIn() == GetPad(seat)) {
            // Mario is the host's again before the place is free.
            const int host = GetHostCharacter();
            if (host > 1 && coop::TradeControllers(0, host - 1)) {
                s_Characters[seat] = host;
            }
        }
        if (s_Characters[seat] != WATCHER) {
            coop::Leave(s_Characters[seat] - 1);
        }
        s_Characters[seat] = 0;
        input::SetPad(GetPad(seat), input::PlayerState());
    }
    s_Remotes[seat] = Remote();
}

/** The host: a guest wants a character; one that somebody has goes to the first who asked. */
void Give(int seat, int character) {
    if (character == WATCHER) {
        Release(seat);
        s_Characters[seat] = WATCHER;
        fprintf(stderr, "[online] seats: player %d watches\n", seat + 1);
        TellSeats();
        return;
    }
    if (character == ANY_CHARACTER) {
        character = s_Characters[seat];
        for (int one = coop::PLAYER_COUNT; one >= 2 && s_Characters[seat] == 0; one--) {
            const bool isTaken = std::find(std::begin(s_Characters), std::end(s_Characters), one) != std::end(s_Characters);
            character = !isTaken && !coop::IsPlaying(one - 1) ? one : character;
        }
    }
    const bool isFree = character == 0 || (std::find(std::begin(s_Characters), std::end(s_Characters), character) == std::end(s_Characters) &&
                                           !coop::IsPlaying(character - 1));
    if (isFree && character != s_Characters[seat]) {
        Release(seat);
        if (character != 0) {
            s_Characters[seat] = character;
            input::PlayerState state = {};
            state.connected = true;
            input::SetPad(GetPad(seat), state);
            coop::Join(character - 1, GetPad(seat));
        }
        fprintf(stderr, "[online] seats: player %d has character %d\n", seat + 1, character);
    }
    TellSeats();
}

/** The host: two places of the room change who they play. */
bool Trade(int seat, int other) {
    const auto find = [](int one) { return one == 0 ? GetHostCharacter() : s_Characters[one]; };
    const int first = find(seat), second = find(other);
    if (tools::IsInBattle() || first == 0 || second == 0 || first == WATCHER || second == WATCHER || first == second || !coop::TradeControllers(first - 1, second - 1)) {
        return false;
    }
    for (int one = 1; one < MAX_PLAYERS; one++) {
        s_Characters[one] = s_Characters[one] != 0 && s_Characters[one] != WATCHER ? FindCharacter(GetPad(one)) : s_Characters[one];
    }
    fprintf(stderr, "[online] seats: players %d and %d have traded\n", seat + 1, other + 1);
    TellSeats();
    return true;
}

/** The place in the room of who plays `character` in the host's game, -1: nobody of the room. */
int FindSeat(int character) {
    if (GetHostCharacter() == character) {
        return 0;
    }
    const auto it = std::find(s_Characters + 1, s_Characters + MAX_PLAYERS, character);
    return it != s_Characters + MAX_PLAYERS ? static_cast<int>(it - s_Characters) : -1;
}

/** A guest wants a place that somebody has: the host says yes or no, and may move anybody himself. */
void AskHost(int seat, int character) {
    const u32 id = GetRoom().getPlayer(seat).id;
    tools::WhenFree([seat, character, id] {
        tools::List list;
        list.text = [seat, character] {
            char text[96];
            snprintf(text, sizeof(text), portTr("Swap with %s?"), (std::to_string(character) + "P").c_str());
            return GetShownName(seat) + u": " + features::ToWide(text);
        };
        list.rows = [seat, character, id] {
            return std::vector<tools::List::Row>{{features::ToWide(portTr("Yes")),
                                                  [seat, character, id] {
                                                      const int other = FindSeat(character);
                                                      if (other >= 0 && GetRoom().getPlayer(seat).id == id) {
                                                          Trade(seat, other);
                                                      }
                                                      tools::CloseLists();
                                                  }},
                                                 {features::ToWide(portTr("No")), [] { tools::CloseLists(); }}};
        };
        tools::OpenList(list);
    });
}

void Take(const Room::Message& message) {
    Reader reader(message.bytes);
    const u8 step = reader.get<u8>();
    if (step == STEP_ASK && GetRoom().isHost() && message.from > 0) {
        const int character = reader.get<u8>();
        if (reader.isGood && (character == 0 || character == ANY_CHARACTER || (character >= 1 && character <= WATCHER)) && IsWorldShared() && !tools::IsInBattle()) {
            const int holder = character == 0 || character == WATCHER || character == ANY_CHARACTER ? -1 : FindSeat(character);
            if (holder < 0) {
                Give(message.from, character);
            } else if (holder != message.from && s_Characters[message.from] != 0 && GetTime() - s_AskedAt[message.from] > ASK_SECONDS) {
                s_AskedAt[message.from] = GetTime();
                AskHost(message.from, character);
            }
        }
    } else if (step == STEP_SEATS && !GetRoom().isHost() && message.from == 0) {
        int characters[MAX_PLAYERS];
        for (int& character : characters) {
            character = reader.get<u8>();
            reader.isGood = reader.isGood && character <= WATCHER;
        }
        if (reader.isGood) {
            const int own = GetRoom().getSeat();
            if (own > 0 && characters[own] != 0 && s_Characters[own] == 0) {
                tools::Notify(features::ToWide(portTr(characters[own] == WATCHER ? "You watch the host's game now." : "You play in the host's game now.")));
            }
            if (own > 0 && characters[own] > 0 && s_Characters[own] > 0 && characters[own] != s_Characters[own]) {
                portAchievementCounterAdd("seat_swaps", 1);
            }
            std::copy(characters, characters + MAX_PLAYERS, s_Characters);
        }
    } else if (step == STEP_BUTTONS && GetRoom().isHost() && s_Characters[message.from] != 0) {
        const u32 number = reader.get<u32>();
        input::PlayerState state = {};
        state.connected = true;
        state.buttons = reader.get<u32>();
        int* const sticks[] = {&state.leftX, &state.leftY, &state.rightX, &state.rightY};
        for (int* stick : sticks) {
            *stick = std::clamp<int>(reader.get<s16>(), -32767, 32767);
        }
        Remote& remote = s_Remotes[message.from];
        // The way out and the settings are not his: plus and minus together would only free his place without a word.
        state.buttons &= ~static_cast<u32>(input::Button_Minus);
        if (reader.isGood && static_cast<s32>(number - remote.number) > 0) {
            remote.state = state;
            remote.number = number;
            remote.at = GetTime();
        }
    }
}

void UpdateHost() {
    bool hasChanged = false;
    for (int seat = 1; seat < MAX_PLAYERS; seat++) {
        if (s_Characters[seat] == 0) {
            continue;
        }
        if (s_Characters[seat] == WATCHER) {
            if (!GetRoom().getPlayer(seat).isHere || !IsWorldShared()) {
                Release(seat);
                hasChanged = true;
            }
            continue;
        }
        // (he may have traded places by the players' cards, as on one computer)
        const int now = FindCharacter(GetPad(seat));
        if (now != 0 && now != s_Characters[seat]) {
            s_Characters[seat] = now;
            hasChanged = true;
        }
        if (!GetRoom().getPlayer(seat).isHere || !IsWorldShared() || now == 0) {
            Release(seat);
            hasChanged = true;
            continue;
        }
        const double quiet = GetTime() - s_Remotes[seat].at;
        input::PlayerState state = quiet < QUIET_SECONDS ? s_Remotes[seat].state : input::PlayerState();
        // In a battle he is in his own game, or not in it at all: whoever is there plays for him.
        state.connected = !tools::IsInBattle() && (quiet < LOST_SECONDS || s_Remotes[seat].number == 0);
        input::SetPad(GetPad(seat), state);
    }
    if (hasChanged || (IsTogether() && s_ToldVersion != GetRoom().getRosterVersion())) {
        s_ToldVersion = GetRoom().getRosterVersion();
        TellSeats();
    }
}

void SendButtons() {
    input::PlayerState state = input::GetHostState();
    if (paper_cut::IsPageOpen() || tools::IsInBattle() || !IsRiding()) {
        state.buttons = 0;
        state.leftX = state.leftY = state.rightX = state.rightY = 0;
    }
    const double now = GetTime();
    const auto isFar = [](int a, int b) { return abs(a - b) > 800; };
    const bool isSame = state.buttons == s_Said.buttons && !isFar(state.leftX, s_Said.leftX) && !isFar(state.leftY, s_Said.leftY) &&
                        !isFar(state.rightX, s_Said.rightX) && !isFar(state.rightY, s_Said.rightY);
    if (isSame && now - s_SaidAt < SEND_SECONDS) {
        return;
    }
    Writer writer;
    writer.put(STEP_BUTTONS).put<u32>(++s_Number).put<u32>(static_cast<u32>(state.buttons));
    for (const int stick : {state.leftX, state.leftY, state.rightX, state.rightY}) {
        writer.put<s16>(static_cast<s16>(stick));
    }
    // A press must not be lost; where the stick is will be said again at once.
    GetRoom().send(MESSAGE_SEAT, writer.bytes, 0, state.buttons != s_Said.buttons);
    s_Said = state;
    s_SaidAt = now;
}

/** As in Paper Cut whoever comes into the host's adventure gets the lowest free place in it, unless he wants his own Mario. */
void AskAtFirst() {
    static bool s_WasShared = false;
    static double s_SharedAt = 0.0;
    const bool isShared = IsWorldShared();
    if (isShared && !s_WasShared) {
        s_SharedAt = GetTime();
    }
    s_WasShared = isShared;
    if (isShared && s_SharedAt > 0.0 && GetTime() - s_SharedAt > SETTLE_SECONDS && tools::IsFieldFree() && GetFigureMap(0) == GetMapName()) {
        s_SharedAt = 0.0;
        if (!WantsOwnMario()) {
            AskCharacter(ANY_CHARACTER);
        }
    }
}

tools::Task s_Task([] {
    static const bool s_IsListening = [] {
        Listen(MESSAGE_SEAT, Take);
        return true;
    }();
    (void)s_IsListening;
    if (!GetRoom().isInRoom()) {
        for (int seat = 1; seat < MAX_PLAYERS; seat++) {
            // (a guest's list is only what he was told: nobody plays at his own computer)
            if (s_Characters[seat] != 0 && FindCharacter(GetPad(seat)) != 0) {
                Release(seat);
            }
            s_Characters[seat] = 0;
        }
        s_ToldVersion = -1;
        s_Number = 0;
        SetRiding(false);  // (the room is over: his own Mario is back, else he would stand still for good)
        return;
    }
    static bool s_WasHost = false;
    if (GetRoom().isHost() != s_WasHost) {
        s_WasHost = GetRoom().isHost();
        if (s_WasHost) {
            // The room was another player's until now: who sat where was in his game.
            std::fill(s_Characters, s_Characters + MAX_PLAYERS, 0);
        }
    }
    if (GetRoom().isHost()) {
        UpdateHost();
    } else {
        AskAtFirst();
    }
    if (!GetRoom().isHost() && GetRoom().getSeat() > 0 && s_Characters[GetRoom().getSeat()] != 0 && s_Characters[GetRoom().getSeat()] != WATCHER && !features::IsModeOn()) {
        SendButtons();
    }
    SetRiding(IsRiding() || IsWatchingAway());
});

}  // namespace

int GetCharacter(int seat) { return seat >= 0 && seat < MAX_PLAYERS ? s_Characters[seat] : 0; }

void AskCharacter(int character) {
    if (!GetRoom().isHost()) {
        Writer writer;
        writer.put(STEP_ASK).put<u8>(static_cast<u8>(character));
        GetRoom().send(MESSAGE_SEAT, writer.bytes, 0, true);
    }
}

bool TradeWith(int seat) {
    const bool isDone = GetRoom().isHost() && seat > 0 && seat < MAX_PLAYERS && Trade(0, seat);
    if (isDone) {
        portAchievementCounterAdd("seat_swaps", 1);
    }
    return isDone;
}

bool WantsOwnMario() { return GetMemory("own_mario") == "1"; }
void SetWantsOwnMario(bool isWanted) { SetMemory("own_mario", isWanted ? "1" : "0"); }

bool IsRiding() {
    const int own = GetRoom().getSeat();
    // (in a mode everybody plays for himself, on a file of his own; it can only begin once his own Mario is back)
    return GetRoom().isInRoom() && !features::IsModeOn() && !features::IsModeWanted() && !GetRoom().isHost() && own > 0 && s_Characters[own] != 0 && IsWorldShared() &&
           GetRoom().getPlayer(0).isHere && !GetMapName().empty() && GetFigureMap(0) == GetMapName();
}

int GetChooserSeat() { return HasRiders() ? std::max(FindSeat(coop::GetTalkPlayer() + 1), 0) : 0; }

bool HasRiders() { return GetRoom().isHost() && std::any_of(s_Characters + 1, s_Characters + MAX_PLAYERS, [](int one) { return one != 0; }); }

}  // namespace online
}  // namespace pce
