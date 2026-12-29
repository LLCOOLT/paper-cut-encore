#pragma once
// An Archipelago client (archipelago.gg's network protocol): connects a slot to a multiworld server, receives its items
// and sends its checked locations. Items and locations are numbers here; their names come from the server.
// The connection has a thread of its own; everything a game sees happens in Poll, on the game's thread, and every other
// function is for that thread too.

#include <stdint.h>

#include <chrono>
#include <functional>
#include <map>
#include <memory>
#include <set>
#include <string>
#include <vector>

#include "pcc/archipelago_socket.h"
#include "pcc/json.h"

namespace pcc {
namespace archipelago {

enum ItemFlag {
    ITEM_PROGRESSION = 1,
    ITEM_USEFUL = 2,
    ITEM_TRAP = 4,
};

struct NetworkItem {
    int64_t item = 0;
    int64_t location = 0;
    int player = 0;
    int flags = 0;  // ItemFlag
};

/** How long things take, in milliseconds. */
struct Times {
    int connect = 60000;  // from Start until the slot is let in; then the try has failed
    int quiet = 15000;    // a room quiet this long is sent a small packet that it answers
    int dead = 45000;     // nothing at all from the server for this long: the link is closed
    std::vector<int> reconnect = {5000, 10000, 20000, 60000};  // before each new try; the last one for all after it
};

struct Settings {
    std::string server;  // host:port, ws://... or wss://...
    std::string slot;    // the player's name in the multiworld
    std::string password;
    std::string game;  // the game's name as its apworld has it
    /** The games to try next, in order, when the server says that the slot plays another (InvalidGame). */
    std::vector<std::string> otherGames;
    int itemsHandling = 7;  // which items the server sends: 1 other worlds', 2 this one's own, 4 the starting ones
    std::vector<std::string> tags;
    std::string uuid;  // this player's, the same every time; empty: a new one for each connection
    /** Connects again by itself when a connection that had let the slot in is lost. One that never did stays failed,
     * with its reason: tried again every few seconds, it read "connecting" for good, the reason up only between tries.
     */
    bool reconnects = true;
    Times times;
    SocketOptions socket;
    /** Called first on the connection's thread, for a game that prepares its threads (crash reports). */
    void (*startThread)() = nullptr;
};

enum Status { STATUS_OFF, STATUS_CONNECTING, STATUS_CONNECTED, STATUS_FAILED };

/** The addresses to try for what the player typed, in order: as typed when it has ws:// or wss://; otherwise wss://
 * then ws:// (a room on the internet), or ws:// first for this computer or the home network (a local server is plain
 * unless given certificates). Spaces around it and a text client's "/connect " before it are dropped; none for an empty
 * address. `isSecure`: whether wss:// works here. */
std::vector<std::string> GetUrls(const std::string& typed, bool isSecure);

/** What Poll calls; each may be left out. They may use the client, but not destroy it. */
struct Callbacks {
    /** The slot is let in, after a reconnect too: its data, and the locations the server has as checked. */
    std::function<void(const json::Json& slotData, const std::set<int64_t>& checked)> connected;
    /** Every item the slot has, from `index` on; what the game holds from there on is replaced. A reconnect starts at
     * 0. */
    std::function<void(int index, const std::vector<NetworkItem>& items)> items;
    /** A line for the player: another's find, chat, the server's. */
    std::function<void(const std::string& text)> print;
    std::function<void(const std::string& source, const std::string& cause)> deathLink;
    /** What Scout asked for: each location's item, its player the one who receives it. */
    std::function<void(const std::vector<NetworkItem>& items)> locationInfo;
    /** A hint: the item, its player the one who finds it; the slot that receives it; the server's line, which `print`
     *  gets too. */
    std::function<void(const NetworkItem& item, int receiving, bool isFound, const std::string& text)> hint;
};

class Client {
public:
    explicit Client(Callbacks callbacks);
    ~Client();
    Client(const Client&) = delete;
    Client& operator=(const Client&) = delete;

    /** Starts over: what the last connection knew and had still to send is forgotten. */
    void Start(const Settings& settings);
    /** Never waits: the connection's thread ends by itself, perhaps after the client. */
    void Stop();
    /** Once a frame: what came since, as callbacks, and the connection kept or made again. */
    void Poll();
    /** Before the game runs (a launcher), in place of Poll: only the joining's own packets, no callbacks; the slot's
     *  "Connected" and all after it wait for Poll. */
    void PollJoin();

    Status GetStatus() const;
    /** Why it failed, or where it is. English. */
    std::string GetStatusText() const;
    /** The server said no (a wrong password or slot): trying again won't help. */
    bool IsRefused() const { return mIsRefused; }

    /** Tells the server, now or once connected, and again after a reconnect if it had not heard; but not another room
     *  that a reconnect finds at the address (GetSeedName is another in Callbacks::connected). */
    void CheckLocations(const std::vector<int64_t>& locations);
    /** The slot's goal is reached. Told as the locations are. */
    void SendGoal();
    // (the rest goes out only while connected; otherwise it is lost)
    /** A line of chat, or a command to the server ("!hint ITEM"). */
    void Say(const std::string& text);
    /** Asks for the items at these locations, for Callbacks::locationInfo; makes no hints. */
    void Scout(const std::vector<int64_t>& locations);
    void SendDeathLink(const std::string& cause);
    /** Sets a value in the server's data storage. */
    void SetValue(const std::string& key, json::Json value);
    /** The connection's tags from now on, reconnects included ("DeathLink" on or off). */
    void SetTags(const std::vector<std::string>& tags);

    /** The slot's locations not checked yet, and checked, as the server last told. */
    const std::set<int64_t>& GetMissing() const { return mMissing; }
    const std::set<int64_t>& GetChecked() const { return mChecked; }
    const std::string& GetSeedName() const { return mSeedName; }
    /** The game this connection plays: Settings::game, or the one of otherGames that the slot took. */
    const std::string& GetGame() const { return mGame; }
    int GetSlot() const { return mSlot; }
    int GetTeam() const { return mTeam; }
    std::string GetPlayerName(int slot) const;
    /** The names in the game that `slot` plays: a number means something else in every game. */
    std::string GetItemName(int64_t id, int slot) const;
    std::string GetLocationName(int64_t id, int slot) const;
    std::string GetSlotGame(int slot) const;  // empty: unknown
    int GetHintPoints() const { return mHintPoints; }
    int GetHintCost() const { return mHintCost; }  // in percent of the slot's locations
    /** The room's "release", "collect" or "remaining": 0 disabled, 1 enabled, 2 goal, 6 auto, 7 auto-enabled
     *  (Archipelago's Permission); -1 not told. */
    int GetPermission(const std::string& name) const;

private:
    using Clock = std::chrono::steady_clock;
    using Names = std::map<std::string, std::map<int64_t, std::string>>;  // by game
    struct Link;

    static void Run(std::shared_ptr<Link> link, Settings settings);
    static void SetStatusOf(Link* link, Status status, const std::string& message);
    void SetStatus(Status status, const std::string& message);
    void Open();
    void Close();
    void Expire();
    void KeepAlive();
    void Reconnect();
    bool Send(const json::Json& packet);
    void SendConnect();
    void SendLocations(const std::set<int64_t>& locations);
    void Handle(const json::Json& packet);
    void HandleRoomInfo(const json::Json& packet);
    void HandleRefused(const json::Json& packet);
    void HandleConnected(const json::Json& packet);
    void HandleItems(const json::Json& packet);
    void HandleNames(const json::Json& packet);
    void HandlePrint(const json::Json& packet);
    void HandleBounced(const json::Json& packet);
    std::string GetName(const Names& names, const char* kind, int64_t id, int slot) const;

    Callbacks mCallbacks;
    std::shared_ptr<Link> mLink;
    Settings mSettings;
    std::string mGame;
    size_t mOtherGame = 0;  // the otherGames tried so far
    int mSlot = 0, mTeam = 0;
    int mItemsHeld = 0;  // the slot's items had so far: the next batch's index
    bool mIsRefused = false;
    bool mIsJoinHeld = false;        // PollJoin saw the slot's "Connected": Poll takes it from there
    bool mWasConnected = false;      // since Start
    int mTries = 0;                  // to reconnect, since the last connection
    Clock::time_point mStartedAt{};  // the connection's; none: closed
    Clock::time_point mPingAt{};     // the last packet of KeepAlive
    Clock::time_point mAskedAt{}, mAskingSince{};  // KeepAlive's last call, and the first of those without a break
    Clock::time_point mReconnectAt{};
    std::string mSeedName;
    std::set<int64_t> mMissing, mChecked;
    std::string mRoom;                   // the last one that let the slot in since Start, and the slot
    std::vector<std::string> mToldTags;  // the tags the server was last told
    std::set<int64_t> mReported;         // every location given to CheckLocations in this room since Start
    bool mHasGoal = false;
    int mHintPoints = 0, mHintCost = 0;
    std::map<std::string, int> mPermissions;
    std::map<int, std::string> mPlayers, mSlotGames;  // by slot
    Names mItemNames, mLocationNames;
};

}  // namespace archipelago
}  // namespace pcc
