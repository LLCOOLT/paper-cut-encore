#pragma once
// A room of up to four games. The way between them is Paper Cut's own (ssNet* of port/statesync.h): the relay, the keys made
// from the room's code, direct connections, what is sent again after a lost line, and the friends' proofs. Here is who sits
// where, and the messages of this game on top of it: the host passes on what guests send each other.
//
// A place in the room is a player's number of Paper Cut's less 1, so the host has 0. The two games never meet: each says
// which game it is before anything else, and one of another kind is turned away.
//
// The game calls update() in every frame and gets its messages there, all on its own thread.

#include <deque>
#include <functional>
#include <map>
#include <string>
#include <utility>

#include "bytes.h"

namespace pce {
namespace online {

const int MAX_PLAYERS = 4;
const int EVERYONE = 0xff;

/** The code in what a player typed or pasted: any case, with or without the dash, or a whole invite link. "" when it is none. */
std::string ReadCode(const std::string& text);
/** A name as others may see it: no control characters or marks of the game's texts, at most 16 characters. */
std::string CleanName(const std::string& name);
/** `text` for an address: all but letters, digits and "-._~" as %XX. */
std::string EncodeUrl(const std::string& text);
std::string DecodeUrl(const std::string& text);

struct Player {
    bool isHere = false;       // has a place in the room
    bool isConnected = false;  // and is reached at the moment
    std::string name;
    std::string title;  // of the Playbill, its id; "": he wears none
    uint32_t id = 0;  // of this visit, to tell two with the same name apart
    bool isAway = false;  // said that his app goes to the background: he comes back
    int ping = 0;     // the way to them and back in ms, where this game measures it (a guest: the host's)
};

class Room {
public:
    enum Phase {
        PHASE_NONE,
        PHASE_CONNECTING,
        PHASE_OPEN,
        PHASE_RECONNECTING,
        PHASE_FAILED,  // over, and getNote() says why, until it is left or tried again
    };

    struct Message {
        uint8_t type;
        int from;
        Bytes bytes;
    };

    struct Settings {
        std::string name;
        std::string build;  // games of different builds don't play together: a name, a dash and a number that grows
        std::string title;  // of the Playbill, its id
        std::string mods;   // and neither do those with other mods (mod_check.h)
    };

    /** `code`: "" for a new one. */
    void host(const Settings& settings, const std::string& code);
    void join(const Settings& settings, const std::string& code);
    /** Without the relay, over the players' own network: waits at `port`, or goes to "address:port". Nothing of it is sealed. */
    void hostAt(const Settings& settings, int port);
    void joinAt(const Settings& settings, const std::string& address);
    /** Once more after a failure: the same room again where that can be. */
    void retry();
    void leave();
    /** Once a frame, and at its end. */
    void update();
    void finishFrame();

    Phase getPhase() const { return m_Phase; }
    /** Why the room can't go on, in Paper Cut's English words (portOnlineNoteTr has the shown ones). */
    const std::string& getNote() const { return m_Note; }
    bool isHost() const { return m_IsHost; }
    bool isInRoom() const { return m_Phase == PHASE_OPEN || m_Phase == PHASE_RECONNECTING; }
    std::string getCode() const;
    /** This game's place, 0 to 3; -1 before the host has said it. */
    int getSeat() const { return m_Seat; }
    const Player& getPlayer(int seat) const { return m_Players[seat]; }
    int getPlayerCount() const;
    /** Changes when a player came, left or changed his name. */
    int getRosterVersion() const { return m_RosterVersion; }
    /** How often the player of a place was another one, for what belongs to him alone. */
    unsigned getVisit(int seat) const { return m_Visits[seat]; }

    /**
     * Sends to one place or EVERYONE. A reliable message arrives once and in order, also over a lost connection; any other
     * is dropped when there is none. Types from 32 on are the game's.
     */
    void send(uint8_t type, const Bytes& bytes, int to, bool isReliable);
    /** Called in update() for each message of another player. */
    std::function<void(const Message&)> m_Take;

    // For the host.
    /** Out, and turned away if he comes back. */
    void remove(int seat);
    /** Hands the room to another player; this game stays in it as a guest. */
    void passTo(int seat);
    /** Who goes on with the room when this host leaves it: a place, 0 for the first there is, -1 for nobody: the room ends. */
    void setNext(int seat) { m_Next = seat; }

    /** The host: why somebody could not come in, once; "": nobody. */
    std::string takeTurnedAway() { return std::exchange(m_TurnedAway, std::string()); }

    /** This game's app goes to the background of a phone, or is back in front. The others keep its place meanwhile. */
    void setAway(bool isAway);
    bool isAway() const { return m_IsAway; }

    int getReconnectCount() const { return m_ReconnectCount; }

    // What the way between the games tells (features/paper_cut/online_transport.cpp).
    void takeSession(int player, bool isFresh);
    void takeEnvelope(int player, const uint8_t* data, size_t size, bool isReliable);

private:
    void begin(const Settings& settings, const std::string& code, bool isHost, bool isByAddress = false, int port = 0);
    void fail(const std::string& why);
    void reset(bool isHost);
    void takeControl(int seat, uint8_t type, const Bytes& bytes);
    void sendControl(int seat, uint8_t type, const Bytes& bytes);
    void sendRoster();
    void readRoster(const Bytes& bytes);
    void updateHost(double now);
    void updateGuest(double now);
    void forget(int seat);
    void takeOver();
    void returnAsGuest();

    Settings m_Settings;
    bool m_IsAway = false;
    bool m_IsByAddress = false;
    int m_Port = 0;  // of a host by address
    std::string m_AskedCode, m_Note, m_TurnedAway;
    Phase m_Phase = PHASE_NONE;
    bool m_IsHost = false;
    int m_Seat = -1;
    uint32_t m_Id = 0;
    Player m_Players[MAX_PLAYERS];
    unsigned m_Visits[MAX_PLAYERS] = {};
    double m_LostAt[MAX_PLAYERS] = {};  // 0: reached
    int m_RosterVersion = 0;
    int m_ReconnectCount = 0;
    double m_BeganAt = 0.0, m_SuccessorAt = 0.0;
    int m_Successors[MAX_PLAYERS] = {};  // places in the order in which they would go on with the room, 0: none
    int m_PassingTo = 0;                 // the host: who was asked to take the room
    double m_PassedAt = 0.0;
    int m_Next = 0;
    bool m_IsToTake = false;  // a guest: the host left the room to this game
    std::map<std::pair<int, int>, Bytes> m_Parts;  // long messages that are still coming, by place and type
};

/** Seconds since the start of the program. */
double GetTime();

}  // namespace online
}  // namespace pce
