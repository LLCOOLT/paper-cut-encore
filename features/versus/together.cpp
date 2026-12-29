#include "together.h"

#include <stdio.h>

#include <algorithm>
#include <deque>
#include <string>
#include <vector>

#include "framework/kit.h"
#include "framework/mode.h"
#include "framework/package.h"
#include "math/random.h"
#include "online/mode_battle.h"
#include "online/online.h"
#include "port/statesync.h"
#include "port/tr.h"
#include "port/versus.h"
#include "port/versus_rules.h"
#include "sides.h"
#include "tool_kit/tools.h"

namespace pce {
namespace versus {
namespace together {
namespace {

using online::Bytes;
using online::GetRoom;
using online::MAX_PLAYERS;
using online::Reader;
using online::Writer;

enum Step : u8 {
    STEP_START = 1,  // the host: a fight by this set-up
    STEP_HERE,       // a guest's mode has begun
    STEP_BOUT,       // the host: the next one
    STEP_STOP,       // the host's is over, or a guest has none
};

const double HERE_SECONDS = 30.0;    // the host waits for the others' modes: each saves his own file first
const double BOUT_SECONDS = 120.0;   // and they for his word: he may still read the last bout's result
const size_t SETUP_SIZE = 4096;

struct Bout {
    paper_cut::VersusBout bout = {};
    online::ModeBattle battle;
};

struct Match {
    bool isAsked = false, isOn = false, isHost = false, isStopped = false;
    u32 here = 0;       // a bit for each seat
    double since = 0.0;
    u32 number = 0;     // the host's, for the battles' ids
    std::vector<int> players;  // seats, in the order in which they come to the sides
    std::deque<Bout> bouts;    // told and not yet fought
    int seats[2] = {0, 1};
    std::string kept;          // this player's own set-up
};
Match s_Match;

double GetSeconds() { return online::GetTime(); }

void Say(const Bytes& bytes) { GetRoom().send(online::MESSAGE_VERSUS, bytes, online::EVERYONE, true); }
void Say(Step step) { Say(Writer().put(step).bytes); }

std::string PackSetup() {
    char text[SETUP_SIZE];
    portVersusSetupText(text, sizeof(text));
    return text;
}

/** For this fight only: neither player's own set-up changes. */
void UseSetup(const std::string& text) { portVersusSetupForSession(text.c_str(), static_cast<unsigned>(text.size()), 1); }

void GiveSetupBack() {
    if (!s_Match.kept.empty()) {
        portVersusSetupForSession(s_Match.kept.c_str(), static_cast<unsigned>(s_Match.kept.size()), 0);
    }
}

std::vector<int> GetPlayers() {
    std::vector<int> players;
    for (int seat = 0; seat < MAX_PLAYERS; seat++) {
        if (GetRoom().getPlayer(seat).isHere) {
            players.push_back(seat);
        }
    }
    return players;
}

/** An entrant's name as the rules keep it: the letters that the name page has. */
void SetName(char (&to)[PORT_VERSUS_NAME], const std::string& name) {
    size_t length = 0;
    for (const char letter : name) {
        if (letter >= ' ' && letter <= '~' && length + 1 < sizeof(to)) {
            to[length++] = letter;
        }
    }
    to[length] = '\0';
}

void Take(const online::Room::Message& message) {
    Reader reader(message.bytes);
    const Step step = reader.get<Step>();
    const bool isFromHost = message.from == 0;
    switch (step) {
    case STEP_START: {
        const bool isShowdown = reader.get<u8>() != 0;
        const Bytes text = reader.block();
        if (!reader.isGood || !isFromHost || GetRoom().isHost()) {
            return;
        }
        if (s_Match.isAsked || s_Match.isOn || !paper_cut::RequestVersus(isShowdown)) {
            Say(STEP_STOP);  // he is in a fight, or a mode of his own
            return;
        }
        s_Match = Match();
        s_Match.isAsked = true;
        s_Match.kept = PackSetup();
        UseSetup(std::string(text.begin(), text.end()));
        tools::Notify(features::ToWide(portTr("The host starts party modes: you go straight in.")));
        break;
    }
    case STEP_HERE: s_Match.here |= 1u << message.from; break;
    case STEP_BOUT: {
        Bout next;
        next.bout.number = reader.get<s32>();
        for (int& seat : next.bout.seats) {
            seat = reader.get<s8>();
        }
        next.bout.card = reader.get<u8>();
        next.bout.underdog = reader.get<s8>();
        next.bout.stage = reader.get<u8>();
        next.battle.id = reader.get<u32>();
        next.battle.seed = reader.get<u32>();
        bool isGood = true;
        for (int& seat : next.battle.seats) {
            seat = reader.get<u8>();
            isGood = isGood && seat >= 0 && seat < MAX_PLAYERS;
        }
        for (const int seat : next.bout.seats) {
            isGood = isGood && seat >= -1 && seat < PORT_VERSUS_ENTRANTS;
        }
        if (isFromHost && reader.isGood && isGood && next.bout.card < PORT_VERSUS_CARDS && next.bout.stage < PORT_VERSUS_STAGES &&
            next.bout.underdog >= -1 && next.bout.underdog <= 1 && s_Match.bouts.size() < 8) {
            s_Match.bouts.push_back(next);
        }
        break;
    }
    case STEP_STOP:
        if (isFromHost) {
            s_Match.isStopped = true;
        } else {
            s_Match.players.erase(std::remove(s_Match.players.begin(), s_Match.players.end(), message.from), s_Match.players.end());
        }
        break;
    default: break;
    }
}

tools::Task s_Task([] {
    static const bool s_IsListening = (online::Listen(online::MESSAGE_VERSUS, Take), true);
    static_cast<void>(s_IsListening);
    // (between the mode's start and its script's word lie some frames: the player's own file is kept first)
    if (s_Match.isAsked && !s_Match.isOn && !paper_cut::IsVersusOn() && !features::IsModeOn()) {
        End();  // the mode never began
    }
});

/** Who of the players that began is still in the room. */
void CheckPlayers() {
    const auto isGone = [](int seat) { return !online::IsTogether() || !GetRoom().getPlayer(seat).isHere; };
    s_Match.players.erase(std::remove_if(s_Match.players.begin(), s_Match.players.end(), isGone), s_Match.players.end());
}

}  // namespace

bool IsRoom() { return portStateSyncOn() != 0 && online::IsTogether(); }

const char* GetHindrance() {
    return GetRoom().isHost() ? nullptr : "The host starts party modes: you go straight in.";
}

void Ask(bool isShowdown) {
    s_Match = Match();
    s_Match.isAsked = s_Match.isHost = true;
    s_Match.kept = PackSetup();
    s_Match.players = GetPlayers();
    PortVersusSetup& setup = *portVersusSetup();
    // Everybody's player is somebody of the room.
    setup.side[SIDE_LUIGI].controller = PORT_VERSUS_LOCAL;
    setup.rules.entrants = std::clamp<int>(static_cast<int>(s_Match.players.size()), 2, PORT_VERSUS_ENTRANTS);
    for (size_t i = 0; i < s_Match.players.size() && i < PORT_VERSUS_ENTRANTS; i++) {
        SetName(setup.rules.names[i], GetRoom().getPlayer(s_Match.players[i]).name);
    }
    const std::string text = PackSetup();
    UseSetup(text);
    Say(Writer().put(STEP_START).put<u8>(isShowdown ? 1 : 0).block(Bytes(text.begin(), text.end())).bytes);
}

bool Begin() {
    if (!s_Match.isAsked) {
        return false;
    }
    s_Match.isAsked = false;
    s_Match.isOn = true;
    s_Match.since = GetSeconds();
    if (!s_Match.isHost) {
        Say(STEP_HERE);
    }
    return true;
}

bool IsOn() { return s_Match.isOn; }

bool IsBoutKnown() {
    if (!s_Match.isOn || s_Match.isStopped || !online::IsTogether()) {
        return true;
    }
    const double time = GetSeconds() - s_Match.since;
    if (!s_Match.isHost) {
        return !s_Match.bouts.empty() || time > BOUT_SECONDS;
    }
    CheckPlayers();
    const bool isEverybody = std::all_of(s_Match.players.begin(), s_Match.players.end(), [](int seat) { return seat == 0 || (s_Match.here & (1u << seat)) != 0; });
    return isEverybody || time > HERE_SECONDS;
}

bool TakeBout(paper_cut::VersusBout* bout) {
    if (s_Match.isStopped || !online::IsTogether()) {
        return false;
    }
    Bout next;
    if (s_Match.isHost) {
        CheckPlayers();
        next.bout = *bout;
        for (int side = 0; side < 2; side++) {
            const size_t at = static_cast<size_t>(bout->seats[side] >= 0 ? bout->seats[side] : side);
            if (at >= s_Match.players.size() || (s_Match.players[at] != 0 && (s_Match.here & (1u << s_Match.players[at])) == 0)) {
                fprintf(stderr, "[versus] the room has nobody for side %d\n", side + 1);
                return false;
            }
            next.battle.seats[side] = s_Match.players[at];
        }
        s_Match.number = s_Match.number == 0 ? math::g_RandomDevice() | 1 : s_Match.number + 1;
        next.battle.id = s_Match.number;
        next.battle.seed = math::g_RandomDevice();
        Writer writer;
        writer.put(STEP_BOUT).put<s32>(next.bout.number).put<s8>(static_cast<s8>(next.bout.seats[0])).put<s8>(static_cast<s8>(next.bout.seats[1]));
        writer.put<u8>(static_cast<u8>(next.bout.card)).put<s8>(static_cast<s8>(next.bout.underdog)).put<u8>(static_cast<u8>(next.bout.stage));
        writer.put<u32>(next.battle.id).put<u32>(next.battle.seed);
        writer.put<u8>(static_cast<u8>(next.battle.seats[0])).put<u8>(static_cast<u8>(next.battle.seats[1]));
        Say(writer.bytes);
    } else {
        if (s_Match.bouts.empty()) {
            return false;
        }
        next = s_Match.bouts.front();
        s_Match.bouts.pop_front();
        *bout = next.bout;
    }
    s_Match.since = GetSeconds();
    std::copy(std::begin(next.battle.seats), std::end(next.battle.seats), std::begin(s_Match.seats));
    online::PrepareModeBattle(next.battle);
    fprintf(stderr, "[versus] bout %d of the room: players %d and %d\n", next.bout.number, next.battle.seats[0] + 1, next.battle.seats[1] + 1);
    return true;
}

int GetSeat(int side) { return s_Match.seats[side]; }

void End() {
    if (!s_Match.isOn && !s_Match.isAsked) {
        return;
    }
    if (online::IsTogether()) {
        Say(STEP_STOP);
    }
    online::DropModeBattle();
    GiveSetupBack();
    s_Match = Match();
}

}  // namespace together
}  // namespace versus
}  // namespace pce
