// Paper Cut's way between the games (ssNet*, extern/paper_cut/src/common/statesync_net_pc.c) and what it tells a game: here
// it is told to this game's room (features/online/net/room.h) and to Paper Cut's friends, letters and races. What its
// status page says of the connection is here, too: how far a join is, and how good each player's line is.
#include <algorithm>
#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <deque>
#include <vector>

#include "framework/kit.h"
#include "linked_members.h"
#include "online/net/room.h"
#include "online/online.h"
#include "encore/features.h"
#include "framework/package.h"
#include "tool_kit/tools.h"
#include "pm64_guests/pm64_guests.h"
#include "port/hub.h"
#include "port/friends.h"
#include "port/friends_core.h"
#include "port/lan_find.h"
#include "port/letters.h"
#include "port/online.h"
#include "port/online_direct.h"
#include "port/online_social.h"
#include "port/online_status.h"
#include "port/race_room.h"
#include "port/statesync.h"
#include "port/tr.h"

namespace {

using pce::online::GetRoom;
using pce::online::MAX_PLAYERS;

const int LOOSE = 50, NUMBERED = 100;  // as in room.cpp

/** Paper Cut's relay, which its build names (PORT_ONLINE_RELAY_URL) and this game's doesn't. Nobody asks for it before main. */
const bool s_HasRelay = [] {
    if (getenv("TTYD_ONLINE_RELAY") == nullptr) {
#ifdef _WIN32
        _putenv_s("TTYD_ONLINE_RELAY", "wss://papercut-relay.llcoolt.workers.dev");
#else
        setenv("TTYD_ONLINE_RELAY", "wss://papercut-relay.llcoolt.workers.dev", 0);
#endif
    }
    return true;
}();

// --- The join ---

struct Join {
    bool isOn = false;
    int step = PORT_JOIN_NONE;
    unsigned long long since = 0;
};
Join s_Join;

/** How long each step may take before the player is told what to do. */
const unsigned STEP_MS = 15000;

// --- The lines' quality ---

// Judged by the slowest tenth of the last ten seconds: a single slow answer says nothing.
const int GOOD_MS = 100, FAIR_MS = 250;
const unsigned long long TRIPS_MS = 10000, NOTHING_MS = 2500, HOLD_MS = 2000;

struct Trip {
    unsigned long long at;
    int ms;
};
struct Line {
    std::deque<Trip> trips;
    int level = PORT_LINK_NONE, next = PORT_LINK_NONE;
    unsigned long long since = 0;
};
Line s_Lines[MAX_PLAYERS];

int Judge(int player) {
    if (player == ssNetMe() || !GetRoom().getPlayer(player - 1).isHere || (!ssNetIsHost() && player != 1)) {
        return PORT_LINK_NONE;  // not measured here
    }
    if (!ssNetLinked(player)) {
        return PORT_LINK_DOWN;
    }
    const int ms = portOnlineLinkRttP90(player);
    return ssNetQuietMs(player) > static_cast<long long>(NOTHING_MS) || ms >= FAIR_MS ? PORT_LINK_POOR
           : ms >= GOOD_MS                                                            ? PORT_LINK_FAIR
                                                                                      : PORT_LINK_GOOD;
}

void UpdateLines() {
    const unsigned long long now = ssNetMs();
    for (int seat = 0; seat < MAX_PLAYERS; seat++) {
        Line& line = s_Lines[seat];
        while (!line.trips.empty() && now - line.trips.front().at > TRIPS_MS) {
            line.trips.pop_front();
        }
        const int level = Judge(seat + 1);
        if (level != line.next) {
            line.next = level;
            line.since = now;
        }
        // A change shows once it has lasted, but for the line's end and its beginning.
        if (level == PORT_LINK_DOWN || level == PORT_LINK_NONE || line.level == PORT_LINK_NONE || now - line.since >= HOLD_MS) {
            line.level = level;
        }
    }
}

pce::features::EachFrame s_Frame([] {
    if (portStateSyncOn()) {
        portFriendsLinkFrame();
    }
    UpdateLines();
    portHubFrame();  // (the hub lobbies; friends' proofs and questions and the letters with them)
    portDirectFrame();
    portLanFindFrame();
    portRaceFrame();
});

/** A letters address, as a friend may have it (port/letters.h). */
void HearMail(const pce::online::Room::Message& message) {
    const std::string address(message.bytes.begin(), message.bytes.end());
    if (address.size() == PORT_ONLINE_CODE_LENGTH && portDirectStrangers() == 0) {
        portFriendsMailHeard(message.from + 1, address.c_str());
        portLettersHeard(message.from + 1, address.c_str());
    }
}

const bool s_IsListening = [] {
    pce::online::Listen(pce::online::MESSAGE_MAIL, HearMail);
    return true;
}();

}  // namespace

extern "C" {

// --- What came ---

void ssOnSession(int player, int fresh) {
    GetRoom().takeSession(player, fresh != 0);
    portFriendsSession(player, fresh);
}

void ssOnMessage(int from, int type, const uint8_t* p, size_t n) {
    if (type == LOOSE) {
        GetRoom().takeEnvelope(from, p, n, false);
    }
}

void ssOnRel(int from, int type, const uint8_t* p, size_t n) {
    if (type == NUMBERED) {
        GetRoom().takeEnvelope(from, p, n, true);
    } else if (type == SS_R_FRIEND && (ssNetAbil(from) & SS_ABIL_FRIEND) != 0) {
        FriendMsg message;
        if (n >= sizeof(message)) {
            memcpy(&message, p, sizeof(message));
            if (message.step >= 1 && message.step < FRIEND_STEPS) {
                portFriendsRel(from, &message);
            }
        }
    }
}

// --- What it asks ---

const SsPeer* ssPeerOf(int player) {
    static SsPeer s_Peers[MAX_PLAYERS + 1];
    SsPeer& peer = s_Peers[player >= 1 && player <= MAX_PLAYERS ? player : 0];
    memset(&peer, 0, sizeof(peer));
    if (player >= 1 && player <= MAX_PLAYERS && player != ssNetMe()) {
        const pce::online::Player& other = GetRoom().getPlayer(player - 1);
        peer.valid = GetRoom().isInRoom() && other.isHere && other.isConnected;
        snprintf(peer.map, sizeof(peer.map), "%s", pce::online::GetFigureMap(player - 1).c_str());
    }
    return &peer;
}

unsigned ssPlayerEpoch(int player) {
    return player >= 1 && player <= MAX_PLAYERS ? GetRoom().getVisit(player - 1) : 0;
}

// Missing: joining a room only to watch it.
int ssWatchChosen(void) { return 0; }

// (a trace of the walked characters' looks, for tests of the GameCube game's messages)
void ssLookTrace(const char*, int, int, const void*, size_t) {}

// The other players' figures are drawn by features/online/figures.cpp, which keeps no such measure.
int portStateSyncPlayerSmooth(int, int* jitter) {
    *jitter = 0;
    return -1;
}

// The partners of other games. (The same word is in the list of mods that a room compares: features/online/mod_check.cpp.)
int portLuigiPartnersSetting(void) { return linked::HasLuigisPartners() ? 1 : 0; }
const char* portPm64OnlineToken(void) { return pce::pm64_guests::ArePartnersActive() ? "pm64" : ""; }

void portStateSyncMailSay(const char* address) {
    if (address != nullptr && strlen(address) == PORT_ONLINE_CODE_LENGTH && portDirectStrangers() == 0) {
        GetRoom().send(pce::online::MESSAGE_MAIL, pce::online::Bytes(address, address + PORT_ONLINE_CODE_LENGTH),
                       pce::online::EVERYONE, true);
    }
}

// --- The join, step by step ---

void portOnlineJoinBegin(int host, int, int) {
    s_Join = Join();
    s_Join.isOn = host == 0;
    s_Join.step = PORT_JOIN_CONNECT;
    s_Join.since = ssNetMs();
}

void portOnlineJoinStep(int step) {
    if (s_Join.isOn && step >= s_Join.step && step < PORT_JOIN_DONE) {
        // Each player has their own adventure here, so a join is done once the versions agree.
        s_Join.step = step >= PORT_JOIN_VERSION ? PORT_JOIN_DONE : step + 1;
        s_Join.since = ssNetMs();
    }
}

void portOnlineJoinEnd(void) { s_Join = Join(); }

int portOnlineJoinStepNow(void) { return s_Join.isOn ? s_Join.step : PORT_JOIN_NONE; }

int portOnlineJoinSlow(void) {
    return s_Join.isOn && s_Join.step < PORT_JOIN_DONE && ssNetMs() - s_Join.since > STEP_MS;
}

const char* portOnlineJoinStepName(int step) {
    return step == PORT_JOIN_CONNECT   ? "reaching the online service"
           : step == PORT_JOIN_KEY     ? "making a secure connection"
           : step == PORT_JOIN_VERSION ? "checking you have the same version"
                                       : "";
}

const char* portOnlineJoinAdvice(void) {
    if (!portOnlineJoinSlow()) {
        return nullptr;
    }
    return s_Join.step == PORT_JOIN_CONNECT ? "The online service hasn't let this game into the room. Check your internet connection "
                                              "and the code, or try again later."
           : s_Join.step == PORT_JOIN_KEY   ? "The host's game hasn't answered in the room. Check that your friend is still hosting, and the "
                                              "code's second half."
                                            : "The host's game hasn't said which version it plays. It may be busy or still loading: wait a "
                                              "little, or leave and join again.";
}

int portOnlineJoinLine(char* out, size_t cap) {
    if (cap == 0 || !s_Join.isOn || s_Join.step >= PORT_JOIN_DONE) {
        return 0;
    }
    snprintf(out, cap, portTr("Joining (%d/%d): %s..."), s_Join.step, PORT_JOIN_VERSION, portTr(portOnlineJoinStepName(s_Join.step)));
    return 1;
}

// --- The free relay's day ---

int portOnlineBusyLine(char* out, size_t cap) {
    int minutes = 0;
    if (cap == 0) {
        return 0;
    }
    if (ssNetDayEnds(&minutes)) {
        snprintf(out, cap, "%s", portTr("Online play stops in a moment, for today. Save now."));
        if (minutes >= 2) {
            snprintf(out, cap, portTr("Online play stops in about %d minutes, for today. Save now."), minutes);
        }
        return 1;
    }
    snprintf(out, cap, "%s", portStateSyncRelayBusy()[0] != '\0' ? portTr("The free relay is busy today: new rooms may be turned away. Yours plays on.") : "");
    return out[0] != '\0';
}

namespace {

/** Once as the relay says that its day is mostly used, and once more as it says that play ends. */
pce::features::EachFrame s_TellBusy([] {
    static int s_Told = 0;
    int minutes = 0;
    const int state = !portStateSyncOn() ? 0 : ssNetDayEnds(&minutes) ? 2 : ssNetIsHost() && portStateSyncRelayBusy()[0] != '\0' ? 1 : 0;
    char line[256];
    if (state > s_Told && portOnlineBusyLine(line, sizeof(line))) {
        pce::tools::Notify(pce::features::ToWide(line));
    }
    s_Told = state;
});

}  // namespace

int portOnlineRefusedNewer(void) {
    return portStateSyncPhase() == PORT_SYNC_FAILED && strstr(portStateSyncNote(), "has a newer Paper Cut") != nullptr;
}

// --- The lines ---

void portOnlineQualityRtt(int player, int ms) {
    if (player >= 1 && player <= MAX_PLAYERS) {
        s_Lines[player - 1].trips.push_back({ssNetMs(), ms});
    }
}

int portOnlineLinkRttP90(int player) {
    std::vector<int> trips;
    for (const Trip& trip : s_Lines[std::clamp(player, 1, MAX_PLAYERS) - 1].trips) {
        trips.push_back(trip.ms);
    }
    if (trips.empty()) {
        return -1;
    }
    std::sort(trips.begin(), trips.end());
    return trips[(trips.size() - 1) * 9 / 10];
}

int portOnlineLinkQuality(int player) { return s_Lines[std::clamp(player, 1, MAX_PLAYERS) - 1].level; }

const char* portOnlineWay(int player) {
    const int way = ssNetWay(player);
    return way == SS_WAY_DIRECT ? "Direct" : way == SS_WAY_HIDDEN ? "Relayed" : "Relayed (slow network)";
}

}  // extern "C"
